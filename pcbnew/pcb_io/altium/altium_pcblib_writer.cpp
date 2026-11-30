/*
 * This program source code file is part of KiCad, a free EDA CAD application.
 *
 * Copyright The KiCad Developers, see AUTHORS.txt for contributors.
 *
 * Portions derived from AltiumSharp, MIT License, Copyright (c) 2019-2026 Original Circuit Limited
 * (https://github.com/issus/AltiumSharp): the stream layout of a PCB library, the primitive record
 * layouts and the fixed tails of the pad and text records, re-implemented here from reading its
 * PcbLib writer.
 *
 * This program is free software; you can redistribute it and/or
 * modify it under the terms of the GNU General Public License
 * as published by the Free Software Foundation; either version 3
 * of the License, or (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program.  If not, see <https://www.gnu.org/licenses/>.
 */

#include "altium_pcblib_writer.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <ctime>
#include <limits>
#include <memory>
#include <set>
#include <stdexcept>
#include <string>

#include <convert_basic_shapes_to_polygon.h>
#include <font/font.h>
#include <footprint.h>
#include <io/altium/compound_file_writer.h>
#include <ki_exception.h>
#include <lseq.h>
#include <pad.h>
#include <pcb_field.h>
#include <pcb_shape.h>
#include <pcb_text.h>
#include <pcb_textbox.h>
#include <zone.h>
#include <geometry/shape_arc.h>
#include <geometry/shape_circle.h>
#include <geometry/shape_line_chain.h>
#include <geometry/shape_poly_set.h>
#include <geometry/shape_segment.h>
#include <trigo.h>


namespace
{

/// An Altium coordinate is a tenth of a micro-inch
constexpr double NANOMETERS_PER_ALTIUM_UNIT = 2.54;

constexpr int RECORD_ARC = 1;
constexpr int RECORD_PAD = 2;
constexpr int RECORD_TRACK = 4;
constexpr int RECORD_TEXT = 5;
constexpr int RECORD_FILL = 6;
constexpr int RECORD_REGION = 11;

constexpr int ALTIUM_TOP = 1;
constexpr int ALTIUM_BOTTOM = 32;
constexpr int ALTIUM_MULTI_LAYER = 74;
constexpr int ALTIUM_FIRST_MECHANICAL = 57;
constexpr int MECHANICAL_SLOTS = 16;

constexpr int PAD_SHAPE_CIRCLE = 1;
constexpr int PAD_SHAPE_RECT = 2;
constexpr int PAD_SHAPE_OCTAGON = 3;
constexpr int PAD_SHAPE_ROUND_RECT = 9;

constexpr int PAD_MODE_SIMPLE = 0;
constexpr int PAD_MODE_TOP_MIDDLE_BOTTOM = 1;
constexpr int PAD_MODE_FULL_STACK = 2;

constexpr int MODE_RULE = 1;
constexpr int MODE_MANUAL = 2;

constexpr uint16_t FLAGS_SAVED_UNLOCKED = 0x000C;
constexpr uint16_t FLAG_TENT_TOP = 0x0020;
constexpr uint16_t FLAG_TENT_BOTTOM = 0x0040;
constexpr uint16_t FLAG_KEEPOUT = 0x0200;

constexpr int MAX_STRING_LENGTH = 255;


int32_t toAltium( int aNanometers )
{
    return static_cast<int32_t>( std::lround( aNanometers / NANOMETERS_PER_ALTIUM_UNIT ) );
}


double toAltiumDouble( double aNanometers )
{
    return aNanometers / NANOMETERS_PER_ALTIUM_UNIT;
}


/// A growing little-endian byte buffer
class BYTES
{
public:
    BYTES& U8( uint32_t aValue )
    {
        m_bytes.push_back( static_cast<uint8_t>( aValue ) );
        return *this;
    }

    BYTES& U16( uint32_t aValue )
    {
        U8( aValue );
        U8( aValue >> 8 );
        return *this;
    }

    BYTES& U32( uint32_t aValue )
    {
        U16( aValue );
        U16( aValue >> 16 );
        return *this;
    }

    BYTES& I32( int32_t aValue ) { return U32( static_cast<uint32_t>( aValue ) ); }

    BYTES& F64( double aValue )
    {
        uint64_t bits;
        std::memcpy( &bits, &aValue, sizeof( bits ) );
        U32( static_cast<uint32_t>( bits ) );
        U32( static_cast<uint32_t>( bits >> 32 ) );
        return *this;
    }

    BYTES& Raw( const std::vector<uint8_t>& aBytes )
    {
        m_bytes.insert( m_bytes.end(), aBytes.begin(), aBytes.end() );
        return *this;
    }

    BYTES& Raw( const uint8_t* aBytes, size_t aCount )
    {
        m_bytes.insert( m_bytes.end(), aBytes, aBytes + aCount );
        return *this;
    }

    BYTES& Zeros( size_t aCount )
    {
        m_bytes.insert( m_bytes.end(), aCount, 0 );
        return *this;
    }

    /// A subrecord: its length, then its bytes
    BYTES& Block( const std::vector<uint8_t>& aPayload )
    {
        U32( static_cast<uint32_t>( aPayload.size() ) );
        return Raw( aPayload );
    }

    size_t Size() const { return m_bytes.size(); }

    const std::vector<uint8_t>& Data() const { return m_bytes; }

private:
    std::vector<uint8_t> m_bytes;
};


/// The bytes of a string as Altium's single-byte records hold them: Latin-1, anything else a question mark
std::string latin1( const wxString& aText )
{
    std::string text;

    for( wxUniChar character : aText )
    {
        unsigned long code = character.GetValue();
        text.push_back( code < 256 ? static_cast<char>( code ) : '?' );

        if( text.size() >= MAX_STRING_LENGTH )
            break;
    }

    return text;
}


bool isLatin1( const wxString& aText )
{
    for( wxUniChar character : aText )
    {
        if( character.GetValue() > 255 )
            return false;
    }

    return true;
}


/// A string block: the length of the block, a length byte and the characters
std::vector<uint8_t> stringBlock( const wxString& aText )
{
    std::string text = latin1( aText );
    BYTES       block;
    block.U32( static_cast<uint32_t>( text.size() + 1 ) );
    block.U8( static_cast<uint32_t>( text.size() ) );
    block.Raw( reinterpret_cast<const uint8_t*>( text.data() ), text.size() );
    return block.Data();
}


/// A property block: the length, then the text and a terminating zero
std::vector<uint8_t> propertyBlock( const std::string& aText )
{
    BYTES block;
    block.U32( static_cast<uint32_t>( aText.size() + 1 ) );
    block.Raw( reinterpret_cast<const uint8_t*>( aText.data() ), aText.size() );
    block.U8( 0 );
    return block.Data();
}


/// The name of an Altium layer in a region's V7_LAYER property
std::string altiumLayerName( int aLayer )
{
    if( aLayer == ALTIUM_TOP )
        return "TOP";

    if( aLayer > ALTIUM_TOP && aLayer < ALTIUM_BOTTOM )
        return "MID" + std::to_string( aLayer - 1 );

    switch( aLayer )
    {
    case 32: return "BOTTOM";
    case 33: return "TOPOVERLAY";
    case 34: return "BOTTOMOVERLAY";
    case 35: return "TOPPASTE";
    case 36: return "BOTTOMPASTE";
    case 37: return "TOPSOLDER";
    case 38: return "BOTTOMSOLDER";
    case 74: return "MULTILAYER";
    default: break;
    }

    if( aLayer >= ALTIUM_FIRST_MECHANICAL && aLayer < ALTIUM_FIRST_MECHANICAL + MECHANICAL_SLOTS )
        return "MECHANICAL" + std::to_string( aLayer - ALTIUM_FIRST_MECHANICAL + 1 );

    return "MULTILAYER";
}


/// The layer id every primitive tail repeats, in the numbering of Altium Designer 17 and later
uint32_t v7LayerId( int aLayer )
{
    if( aLayer == 32 )
        return 0x0100FFFFu;

    if( aLayer >= 1 && aLayer <= 31 )
        return 0x01000000u + static_cast<uint32_t>( aLayer );

    if( aLayer >= 39 && aLayer <= 54 )
        return 0x01010000u + static_cast<uint32_t>( aLayer - 38 );

    if( aLayer >= 57 && aLayer <= 72 )
        return 0x01020000u + static_cast<uint32_t>( aLayer - 56 );

    switch( aLayer )
    {
    case 33: return 0x01030006u;
    case 34: return 0x01030007u;
    case 35: return 0x01030008u;
    case 36: return 0x01030009u;
    case 37: return 0x0103000Au;
    case 38: return 0x0103000Bu;
    case 55: return 0x0103000Cu;
    case 56: return 0x0103000Du;
    case 73: return 0x0103000Eu;
    default: return 0x0103000Fu;
    }
}


constexpr PCB_LAYER_ID USER_LAYERS[MECHANICAL_SLOTS] = { User_1,  User_2,  User_3,  User_4,  User_5,  User_6,
                                                         User_7,  User_8,  User_9,  User_10, User_11, User_12,
                                                         User_13, User_14, User_15, User_16 };


/// The kind Altium gives a mechanical layer that stands for a KiCad technical layer; the reader's inverse
const char* mechanicalKind( PCB_LAYER_ID aLayer )
{
    switch( aLayer )
    {
    case F_Fab: return "AssemblyTop";
    case B_Fab: return "AssemblyBottom";
    case F_CrtYd: return "CourtyardTop";
    case B_CrtYd: return "CourtyardBottom";
    case F_Adhes: return "GluePointsTop";
    case B_Adhes: return "GluePointsBottom";
    case Cmts_User: return "AssemblyNotes";
    case Dwgs_User: return "Dimensions";
    case Edge_Cuts: return "Board";
    default: return nullptr;
    }
}


/**
 * Which Altium layer each KiCad layer is written on. The copper and technical layers have fixed numbers;
 * User_n is the nth mechanical layer, which is where the reader looks for it; the courtyard, assembly and
 * other layers with a kind take the mechanical layers that are left, and the layer table says which kind each is.
 */
class LAYER_PLAN
{
public:
    explicit LAYER_PLAN( const std::set<PCB_LAYER_ID>& aUsed )
    {
        std::set<int> taken;

        for( PCB_LAYER_ID layer : aUsed )
        {
            for( int slot = 1; slot <= MECHANICAL_SLOTS; slot++ )
            {
                if( USER_LAYERS[slot - 1] == layer )
                {
                    m_mechanical[layer] = slot;
                    taken.insert( slot );
                }
            }
        }

        int slot = 1;

        for( PCB_LAYER_ID layer : aUsed )
        {
            if( !mechanicalKind( layer ) )
                continue;

            while( slot <= MECHANICAL_SLOTS && taken.count( slot ) )
                slot++;

            if( slot > MECHANICAL_SLOTS )
                break;

            m_mechanical[layer] = slot;
            taken.insert( slot );
        }
    }

    /// The Altium layer for \a aLayer, or 0 if the library has no place for it
    int Altium( PCB_LAYER_ID aLayer ) const
    {
        if( aLayer == F_Cu )
            return ALTIUM_TOP;

        if( aLayer == B_Cu )
            return ALTIUM_BOTTOM;

        if( IsInnerCopperLayer( aLayer ) )
            return 1 + static_cast<int>( CopperLayerToOrdinal( aLayer ) );

        switch( aLayer )
        {
        case F_SilkS: return 33;
        case B_SilkS: return 34;
        case F_Paste: return 35;
        case B_Paste: return 36;
        case F_Mask: return 37;
        case B_Mask: return 38;
        default: break;
        }

        auto found = m_mechanical.find( aLayer );
        return found == m_mechanical.end() ? 0 : ALTIUM_FIRST_MECHANICAL + found->second - 1;
    }

    /// The layer table, one entry for each of the 72 layers Altium numbers
    std::string LayerTable() const
    {
        std::map<int, std::string> kinds;
        std::set<int>              enabled;

        for( const auto& [layer, slot] : m_mechanical )
        {
            enabled.insert( slot );

            if( const char* kind = mechanicalKind( layer ) )
                kinds[slot] = kind;
        }

        std::string text;

        for( int number = 1; number <= 72; number++ )
        {
            std::string prefix = "|LAYER" + std::to_string( number );
            std::string name;

            if( number == 1 )
                name = "Top Layer";
            else if( number < 32 )
                name = "Mid-Layer " + std::to_string( number - 1 );
            else if( number == 32 )
                name = "Bottom Layer";
            else if( number == 33 )
                name = "Top Overlay";
            else if( number == 34 )
                name = "Bottom Overlay";
            else if( number == 35 )
                name = "Top Paste";
            else if( number == 36 )
                name = "Bottom Paste";
            else if( number == 37 )
                name = "Top Solder";
            else if( number == 38 )
                name = "Bottom Solder";
            else if( number < 55 )
                name = "Internal Plane " + std::to_string( number - 38 );
            else if( number == 55 )
                name = "Drill Guide";
            else if( number == 56 )
                name = "Keep-Out Layer";
            else
                name = "Mechanical " + std::to_string( number - 56 );

            text += prefix + "NAME=" + name;
            text += prefix + "PREV=" + std::to_string( number == 1 ? 0 : number - 1 );
            text += prefix + "NEXT=" + std::to_string( number == 32 ? 0 : number + 1 );

            if( number >= ALTIUM_FIRST_MECHANICAL )
            {
                int slot = number - ALTIUM_FIRST_MECHANICAL + 1;

                text += prefix + "MECHENABLED=" + ( enabled.count( slot ) ? "TRUE" : "FALSE" );

                if( kinds.count( slot ) )
                    text += prefix + "MECHKIND=" + kinds[slot];
            }
            else
            {
                text += prefix + "MECHENABLED=FALSE";
            }

            text += prefix + "COPTHICK=1.4mil";
            text += prefix + "DIELTYPE=0";
            text += prefix + "DIELCONST=4.800";
            text += prefix + "DIELHEIGHT=12.6mil";
            text += prefix + "DIELMATERIAL=FR-4";
        }

        return text;
    }

private:
    std::map<PCB_LAYER_ID, int> m_mechanical;
};


/// The fixed part of a pad's fifth subrecord from offset 61 on, as Altium writes a pad of a library
const uint8_t PAD_TAIL_TEMPLATE[141] = {
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0xA0, 0x86, 0x01, 0x00, 0x04, 0x00, 0xA0, 0x86, 0x01, 0x00, 0x40,
    0x0D, 0x03, 0x00, 0x40, 0x0D, 0x03, 0x00, 0x00, 0x00, 0x00, 0x00, 0x40, 0x9C, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x01, 0x01, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x0F,
    0x00, 0x03, 0x01, 0x00, 0x00, 0x00, 0x40, 0x9C, 0x00, 0x00, 0x00, 0x64, 0x9A, 0x92, 0x26, 0x10, 0xC7, 0xE4,
    0x41, 0xA3, 0x2B, 0x29, 0x17, 0xA5, 0x35, 0x2E, 0x67, 0x7F, 0xAB, 0x21, 0x20, 0xC3, 0x0B, 0x32, 0x47, 0xAD,
    0xCE, 0x6C, 0xB7, 0xB8, 0xC9, 0x7E, 0x68, 0x00, 0x00, 0x00, 0x00, 0xFF, 0xFF, 0xFF, 0x7F, 0xFF, 0xFF, 0xFF,
    0x7F, 0x00, 0x01, 0x1A, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x01, 0x01, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00
};

constexpr int PAD_TAIL_START = 61;
constexpr int PAD_FIFTH_SUBRECORD_LENGTH = 202;

/// A text record's first subrecord, as Altium writes a stroke font string; the fields are written over it
const uint8_t TEXT_TEMPLATE[252] = {
    0x21, 0x0C, 0x00, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0x00, 0x00, 0x00, 0x00, 0x50,
    0x8E, 0xF4, 0xFF, 0x80, 0x1A, 0x06, 0x00, 0x01, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x80, 0x46, 0x40, 0x00,
    0x40, 0x9C, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x41, 0x00, 0x72, 0x00, 0x69, 0x00, 0x61, 0x00,
    0x6C, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0xCE, 0xE5,
    0x29, 0x00, 0x7F, 0x52, 0x07, 0x00, 0x03, 0x00, 0x00, 0x00, 0x00, 0xA0, 0x37, 0xA0, 0x00, 0x20, 0x0B, 0x20,
    0x00, 0x40, 0x0D, 0x03, 0x00, 0x40, 0x0D, 0x03, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x01, 0x01, 0x00, 0x41,
    0x00, 0x72, 0x00, 0x69, 0x00, 0x61, 0x00, 0x6C, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x01, 0x06, 0x00, 0x03, 0x01, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x80, 0x00, 0x00, 0x00, 0x80, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x50, 0x8E, 0xF4, 0xFF
};


void putI32( std::vector<uint8_t>& aBytes, size_t aOffset, int32_t aValue )
{
    std::memcpy( aBytes.data() + aOffset, &aValue, sizeof( aValue ) );
}


void putU16( std::vector<uint8_t>& aBytes, size_t aOffset, uint16_t aValue )
{
    std::memcpy( aBytes.data() + aOffset, &aValue, sizeof( aValue ) );
}


void putF64( std::vector<uint8_t>& aBytes, size_t aOffset, double aValue )
{
    std::memcpy( aBytes.data() + aOffset, &aValue, sizeof( aValue ) );
}


/// Where a pad is in its footprint
VECTOR2I padPosition( const PAD& aPad )
{
    const FOOTPRINT* parent = aPad.GetParentFootprint();

    if( !parent )
        return aPad.GetPosition();

    VECTOR2I relative = aPad.GetPosition() - parent->GetPosition();
    RotatePoint( relative, -parent->GetOrientation() );
    return relative;
}


/// The first thirteen bytes every primitive starts with
void commonHeader( BYTES& aBytes, int aLayer, uint16_t aFlags )
{
    aBytes.U8( static_cast<uint32_t>( aLayer ) );
    aBytes.U16( aFlags );
    aBytes.U16( 0xFFFF );      // net: none
    aBytes.U16( 0xFFFF );      // polygon: none
    aBytes.U16( 0xFFFF );      // component: none
    aBytes.U32( 0xFFFFFFFFu ); // reserved
}


VECTOR2I altiumPoint( const VECTOR2I& aPoint )
{
    return VECTOR2I( toAltium( aPoint.x ), -toAltium( aPoint.y ) );
}


void writePoint( BYTES& aBytes, const VECTOR2I& aPoint )
{
    VECTOR2I point = altiumPoint( aPoint );
    aBytes.I32( point.x ).I32( point.y );
}


/// A deterministic stand-in for the identity every pad carries
void fillIdentity( uint8_t* aBytes, size_t aCount, const std::string& aSeed )
{
    uint64_t state = 1469598103934665603ull;

    for( char character : aSeed )
    {
        state ^= static_cast<uint8_t>( character );
        state *= 1099511628211ull;
    }

    for( size_t i = 0; i < aCount; i++ )
    {
        state ^= state >> 13;
        state *= 0x9E3779B97F4A7C15ull;
        state ^= state >> 29;
        aBytes[i] = static_cast<uint8_t>( state >> 24 );
    }

    if( aCount >= 16 )
    {
        aBytes[6] = ( aBytes[6] & 0x0F ) | 0x40;
        aBytes[8] = ( aBytes[8] & 0x3F ) | 0x80;
    }
}


/// What a pad has on one copper layer, in the terms Altium writes it
struct PAD_LAYER
{
    VECTOR2I size;
    VECTOR2I offset;
    int      shape = PAD_SHAPE_CIRCLE; ///< the base shape
    int      alternateShape = PAD_SHAPE_CIRCLE;
    int      cornerRadius = 0; ///< percent, 100 = round
};


/// Whether a pad is custom of no anchor size, in copper alone, whatever pads it is beside
bool isCopperExtensionShape( const PAD& aPad )
{
    return aPad.GetAttribute() == PAD_ATTRIB::SMD && aPad.GetShape( PADSTACK::ALL_LAYERS ) == PAD_SHAPE::CUSTOM
           && aPad.GetSize( PADSTACK::ALL_LAYERS ).x <= 2 && aPad.GetSize( PADSTACK::ALL_LAYERS ).y <= 2
           && aPad.GetLayerSet().count() == 1;
}


class WRITER
{
public:
    WRITER( std::map<wxString, int>& aLosses, const LAYER_PLAN& aPlan ) :
            m_losses( aLosses ),
            m_plan( aPlan )
    {
    }

    /// The footprint's Data stream and how many primitives it holds
    std::vector<uint8_t> FootprintData( const FOOTPRINT& aFootprint, int& aPrimitiveCount,
                                        std::vector<wxString>& aWideStrings );

private:
    void loss( const wxString& aReason, int aCount = 1 ) { m_losses[aReason] += aCount; }

    void writePad( const PAD& aPad );

    /// A pad of copper alone, of no size, that carries the number of another pad: what the reader makes of copper
    /// drawn over a pad
    bool isCopperExtension( const PAD& aPad ) const;

    /// Its copper as tracks, arcs and regions, which the reader folds back into a pad of that number
    void writeCopperExtension( const PAD& aPad );
    void writeShape( const PCB_SHAPE& aShape );
    void writeText( const BOARD_ITEM& aItem, const EDA_TEXT& aText, int aLayer, bool aIsDesignator, bool aIsComment );
    void writeTrack( const VECTOR2I& aStart, const VECTOR2I& aEnd, int aWidth, int aLayer );
    void writeArc( const VECTOR2I& aCenter, int aRadius, double aStartAngle, double aEndAngle, int aWidth, int aLayer );
    void writeArcShape( const SHAPE_ARC& aArc, int aWidth, int aLayer );
    void writeFill( const VECTOR2I& aCorner1, const VECTOR2I& aCorner2, int aLayer );
    void writeRegion( const SHAPE_POLY_SET& aPolygons, int aLayer, const PAD* aAnchorPad = nullptr,
                      int aKeepoutRestrictions = -1 );
    void writeRuleArea( const ZONE& aZone );

    /// The vertex of \a aOutline the reader will pair \a aPad with: its nearest numbered pad inside the outline
    int startVertex( const SHAPE_LINE_CHAIN& aOutline, const PAD& aPad ) const;

    const FOOTPRINT* m_footprint = nullptr;

    PAD_LAYER padLayer( const PAD& aPad, PCB_LAYER_ID aLayer, bool& aIsOutline ) const;

    BYTES                    m_data;
    BYTES&                   m_out = m_data;
    int                      m_count = 0;
    std::vector<wxString>    m_wideStrings;
    std::string              m_footprintName;
    int                      m_padIndex = 0;
    std::map<wxString, int>& m_losses;
    const LAYER_PLAN&        m_plan;
};


PAD_LAYER WRITER::padLayer( const PAD& aPad, PCB_LAYER_ID aLayer, bool& aIsOutline ) const
{
    PAD_LAYER result;
    result.size = aPad.GetSize( aLayer );
    result.offset = aPad.GetOffset( aLayer );

    switch( aPad.GetShape( aLayer ) )
    {
    case PAD_SHAPE::RECTANGLE:
        result.shape = PAD_SHAPE_RECT;
        result.alternateShape = PAD_SHAPE_RECT;
        break;

    case PAD_SHAPE::CIRCLE:
    case PAD_SHAPE::OVAL:
        result.shape = PAD_SHAPE_CIRCLE;
        result.alternateShape = PAD_SHAPE_CIRCLE;
        result.cornerRadius = 100;
        break;

    case PAD_SHAPE::ROUNDRECT:
        result.shape = PAD_SHAPE_CIRCLE;
        result.alternateShape = PAD_SHAPE_ROUND_RECT;
        result.cornerRadius =
                std::clamp( static_cast<int>( std::lround( aPad.GetRoundRectRadiusRatio( aLayer ) * 200.0 ) ), 0, 100 );
        break;

    case PAD_SHAPE::CHAMFERED_RECT:
        if( aPad.GetChamferPositions( aLayer ) == RECT_CHAMFER_ALL
            && std::abs( aPad.GetChamferRectRatio( aLayer ) - 0.25 ) < 1e-3 )
        {
            result.shape = PAD_SHAPE_OCTAGON;
            result.alternateShape = PAD_SHAPE_OCTAGON;
        }
        else
        {
            aIsOutline = true;
        }

        break;

    default: aIsOutline = true; break;
    }

    return result;
}


void WRITER::writeTrack( const VECTOR2I& aStart, const VECTOR2I& aEnd, int aWidth, int aLayer )
{
    BYTES body;
    commonHeader( body, aLayer, FLAGS_SAVED_UNLOCKED );
    writePoint( body, aStart );
    writePoint( body, aEnd );
    body.I32( toAltium( aWidth ) );
    body.U16( 0 ); // sub-polygon
    body.I32( 0 ); // solder mask expansion
    body.U16( 0 ); // paste mask expansion
    body.U32( v7LayerId( aLayer ) );
    body.U8( 0 ); // keepout restrictions
    body.Zeros( 3 );

    m_out.U8( RECORD_TRACK ).Block( body.Data() );
    m_count++;
}


void WRITER::writeArc( const VECTOR2I& aCenter, int aRadius, double aStartAngle, double aEndAngle, int aWidth,
                       int aLayer )
{
    BYTES body;
    commonHeader( body, aLayer, FLAGS_SAVED_UNLOCKED );
    writePoint( body, aCenter );
    body.I32( toAltium( aRadius ) );
    body.F64( aStartAngle );
    body.F64( aEndAngle );
    body.I32( toAltium( aWidth ) );
    body.U16( 0 ); // sub-polygon
    body.I32( 0 ); // solder mask expansion
    body.U8( 0 );  // paste mask expansion
    body.U32( v7LayerId( aLayer ) );
    body.U8( 0 ); // keepout restrictions
    body.Zeros( 3 );

    m_out.U8( RECORD_ARC ).Block( body.Data() );
    m_count++;
}


void WRITER::writeArcShape( const SHAPE_ARC& aArc, int aWidth, int aLayer )
{
    VECTOR2I center = aArc.GetCenter();
    VECTOR2I start = aArc.GetP0();
    VECTOR2I end = aArc.GetP1();
    VECTOR2I mid = aArc.GetArcMid();

    // Altium measures angles counter-clockwise on a page whose y axis points up, and draws from the start angle to
    // the end angle that way
    auto angleOf = []( const VECTOR2I& aPoint, const VECTOR2I& aCenter )
    {
        double degrees = RAD2DEG( std::atan2( -static_cast<double>( aPoint.y - aCenter.y ),
                                              static_cast<double>( aPoint.x - aCenter.x ) ) );
        return degrees < 0 ? degrees + 360.0 : degrees;
    };

    double startAngle = angleOf( start, center );
    double endAngle = angleOf( end, center );
    double midAngle = angleOf( mid, center );

    // The mid point lies between the two ends on the way from the first to the second; if that way is
    // counter-clockwise the arc starts at the first end, otherwise at the second
    auto isBetween = []( double aFrom, double aTo, double aAngle )
    {
        double span = std::fmod( aTo - aFrom + 720.0, 360.0 );
        double reach = std::fmod( aAngle - aFrom + 720.0, 360.0 );
        return reach <= span;
    };

    if( !isBetween( startAngle, endAngle, midAngle ) )
        std::swap( startAngle, endAngle );

    writeArc( center, aArc.GetRadius(), startAngle, endAngle, aWidth, aLayer );
}


void WRITER::writeFill( const VECTOR2I& aCorner1, const VECTOR2I& aCorner2, int aLayer )
{
    BYTES body;
    commonHeader( body, aLayer, FLAGS_SAVED_UNLOCKED );
    writePoint( body, aCorner1 );
    writePoint( body, aCorner2 );
    body.F64( 0.0 );
    body.I32( 0 ); // solder mask expansion
    body.U8( 0 );  // paste mask expansion
    body.U32( v7LayerId( aLayer ) );
    body.U8( 0 ); // keepout restrictions
    body.Zeros( 3 );

    m_out.U8( RECORD_FILL ).Block( body.Data() );
    m_count++;
}


int WRITER::startVertex( const SHAPE_LINE_CHAIN& aOutline, const PAD& aPad ) const
{
    if( !m_footprint )
        return 0;

    // The reader gives a region to the numbered pad closest to the region's first vertex among those whose centre is
    // inside it, so the region starts at the vertex that makes this pad the one
    SHAPE_POLY_SET outlinePolygon;
    outlinePolygon.AddOutline( aOutline );

    std::vector<VECTOR2I> rivals;

    for( const PAD* other : m_footprint->Pads() )
    {
        if( other != &aPad && !other->GetNumber().IsEmpty() && outlinePolygon.Contains( other->GetPosition(), -1, 0 ) )
            rivals.push_back( other->GetPosition() );
    }

    auto distanceSquared = []( const VECTOR2I& aLeft, const VECTOR2I& aRight )
    {
        double dx = aLeft.x - aRight.x;
        double dy = aLeft.y - aRight.y;
        return dx * dx + dy * dy;
    };

    int    best = -1;
    double bestDistance = std::numeric_limits<double>::max();
    int    nearest = 0;
    double nearestDistance = std::numeric_limits<double>::max();

    for( int i = 0; i < aOutline.PointCount(); i++ )
    {
        double own = distanceSquared( aOutline.CPoint( i ), aPad.GetPosition() );
        bool   isOwn = true;

        for( const VECTOR2I& rival : rivals )
            isOwn = isOwn && own < distanceSquared( aOutline.CPoint( i ), rival );

        if( own < nearestDistance )
        {
            nearestDistance = own;
            nearest = i;
        }

        if( isOwn && own < bestDistance )
        {
            bestDistance = own;
            best = i;
        }
    }

    if( best < 0 )
    {
        const_cast<WRITER*>( this )->loss( wxS( "custom pad outline no vertex of which is nearest to the pad" ) );
        return nearest;
    }

    return best;
}


void WRITER::writeRegion( const SHAPE_POLY_SET& aPolygons, int aLayer, const PAD* aAnchorPad, int aKeepoutRestrictions )
{
    for( int outlineIndex = 0; outlineIndex < aPolygons.OutlineCount(); outlineIndex++ )
    {
        const SHAPE_LINE_CHAIN& outline = aPolygons.COutline( outlineIndex );

        if( outline.PointCount() < 3 )
            continue;

        const int first = aAnchorPad ? startVertex( outline, *aAnchorPad ) : 0;

        BYTES body;
        commonHeader( body, aLayer,
                      aKeepoutRestrictions >= 0 ? FLAGS_SAVED_UNLOCKED | FLAG_KEEPOUT : FLAGS_SAVED_UNLOCKED );
        body.U8( 0 );
        body.U16( static_cast<uint32_t>( aPolygons.HoleCount( outlineIndex ) ) );
        body.U8( 0 ).U8( 0 );

        std::string properties = "V7_LAYER=" + altiumLayerName( aLayer )
                                 + "|NAME= |KIND=0|SUBPOLYINDEX=65535"
                                   "|UNIONINDEX=0|ARCRESOLUTION=0.5mil|ISSHAPEBASED=FALSE|CAVITYHEIGHT=0mil";

        if( aKeepoutRestrictions >= 0 )
            properties += "|KEEPOUTRESTRICTIONS=" + std::to_string( aKeepoutRestrictions );

        body.Raw( propertyBlock( properties ) );

        auto writeVertices = [&]( const SHAPE_LINE_CHAIN& aChain )
        {
            body.U32( static_cast<uint32_t>( aChain.PointCount() ) );

            for( int i = 0; i < aChain.PointCount(); i++ )
            {
                VECTOR2I point = aChain.CPoint( ( i + ( &aChain == &outline ? first : 0 ) ) % aChain.PointCount() );
                body.F64( toAltiumDouble( point.x ) );
                body.F64( -toAltiumDouble( point.y ) );
            }
        };

        writeVertices( outline );

        for( int holeIndex = 0; holeIndex < aPolygons.HoleCount( outlineIndex ); holeIndex++ )
            writeVertices( aPolygons.CHole( outlineIndex, holeIndex ) );

        m_out.U8( RECORD_REGION ).Block( body.Data() );
        m_count++;
    }
}


bool WRITER::isCopperExtension( const PAD& aPad ) const
{
    if( aPad.GetAttribute() != PAD_ATTRIB::SMD || aPad.GetShape( PADSTACK::ALL_LAYERS ) != PAD_SHAPE::CUSTOM
        || aPad.GetNumber().IsEmpty() || aPad.GetSize( PADSTACK::ALL_LAYERS ).x > 2
        || aPad.GetSize( PADSTACK::ALL_LAYERS ).y > 2 || ( aPad.GetLayerSet() & ~LSET::AllCuMask() ).any()
        || aPad.GetLayerSet().count() != 1 )
    {
        return false;
    }

    if( !m_footprint )
        return false;

    for( const PAD* other : m_footprint->Pads() )
    {
        if( other != &aPad && other->GetNumber() == aPad.GetNumber() && !isCopperExtensionShape( *other ) )
            return true;
    }

    return false;
}


void WRITER::writeCopperExtension( const PAD& aPad )
{
    const PCB_LAYER_ID layer = aPad.GetLayerSet().Seq().front();
    SHAPE_POLY_SET     filled;

    for( const std::shared_ptr<PCB_SHAPE>& primitive : aPad.GetPrimitives( PADSTACK::ALL_LAYERS ) )
    {
        std::unique_ptr<PCB_SHAPE> moved( static_cast<PCB_SHAPE*>( primitive->Clone() ) );
        moved->Rotate( VECTOR2I( 0, 0 ), aPad.GetFPRelativeOrientation() );
        moved->Move( padPosition( aPad ) );
        moved->SetLayer( layer );

        if( moved->IsAnyFill() || moved->GetShape() == SHAPE_T::POLY )
            moved->TransformShapeToPolygon( filled, layer, 0, 1000, ERROR_INSIDE );
        else
            writeShape( *moved );
    }

    filled.Simplify();
    writeRegion( filled, m_plan.Altium( layer ) );
}


void WRITER::writeRuleArea( const ZONE& aZone )
{
    const LSET copper = aZone.GetLayerSet() & LSET::AllCuMask();

    if( copper.none() )
    {
        loss( wxS( "rule area on no copper layer" ) );
        return;
    }

    int restrictions = 0;

    if( aZone.GetDoNotAllowVias() )
        restrictions |= 0x01;

    if( aZone.GetDoNotAllowTracks() )
        restrictions |= 0x02;

    if( aZone.GetDoNotAllowZoneFills() )
        restrictions |= 0x04;

    if( aZone.GetDoNotAllowPads() )
        restrictions |= 0x18;

    if( aZone.GetDoNotAllowFootprints() )
        loss( wxS( "rule area that keeps footprints out" ) );

    if( restrictions == 0 )
    {
        loss( wxS( "rule area with no restriction Altium holds" ) );
        return;
    }

    // Every copper layer is the multi-layer, which is how the reader reads it back; any fewer is one region a layer
    if( copper == LSET::AllCuMask() )
    {
        writeRegion( *aZone.Outline(), ALTIUM_MULTI_LAYER, nullptr, restrictions );
        return;
    }

    for( PCB_LAYER_ID layer : copper )
        writeRegion( *aZone.Outline(), m_plan.Altium( layer ), nullptr, restrictions );
}


void WRITER::writePad( const PAD& aPad )
{
    const PADSTACK&  stack = aPad.Padstack();
    const PAD_ATTRIB attribute = aPad.GetAttribute();
    const bool       hasHole = aPad.HasHole();
    const int        padIndex = m_padIndex++;

    if( isCopperExtension( aPad ) )
    {
        writeCopperExtension( aPad );
        return;
    }

    const double direction = EDA_ANGLE( aPad.GetFPRelativeOrientation() ).Normalize().AsDegrees();

    int layer;

    if( hasHole || attribute == PAD_ATTRIB::PTH || attribute == PAD_ATTRIB::NPTH )
        layer = ALTIUM_MULTI_LAYER;
    else if( aPad.IsOnLayer( F_Cu ) && aPad.IsOnLayer( B_Cu ) )
        layer = ALTIUM_MULTI_LAYER; // a pad with no hole on every copper layer is a multi-layer pad of no hole
    else if( aPad.IsOnLayer( F_Cu ) )
        layer = ALTIUM_TOP;
    else if( aPad.IsOnLayer( B_Cu ) )
        layer = ALTIUM_BOTTOM;
    else
    {
        loss( wxS( "pad on no copper layer" ) );
        return;
    }

    const PCB_LAYER_ID referenceLayer = layer == ALTIUM_BOTTOM ? B_Cu : F_Cu;

    int mode = PAD_MODE_SIMPLE;

    if( stack.Mode() == PADSTACK::MODE::FRONT_INNER_BACK )
        mode = PAD_MODE_TOP_MIDDLE_BOTTOM;
    else if( stack.Mode() == PADSTACK::MODE::CUSTOM )
        mode = PAD_MODE_FULL_STACK;

    // The layer a slot of Altium's padstack stands for
    auto layerOfSlot = [&]( int aSlot ) -> PCB_LAYER_ID
    {
        if( aSlot == 0 )
            return F_Cu;

        if( aSlot == 31 )
            return B_Cu;

        return static_cast<PCB_LAYER_ID>( B_Cu + 2 * aSlot );
    };

    std::array<PAD_LAYER, 32> slots;
    bool                      isOutlinePad = false;

    for( int slot = 0; slot < 32; slot++ )
    {
        PCB_LAYER_ID source;

        if( mode == PAD_MODE_FULL_STACK )
            source = layerOfSlot( slot );
        else if( slot == 0 )
            source = F_Cu;
        else if( slot == 31 )
            source = B_Cu;
        else
            source = In1_Cu;

        bool isOutline = false;
        slots[slot] = padLayer( aPad, source, isOutline );

        // Only the layers the pad is drawn on count when deciding it is an outline
        if( isOutline && ( slot == 0 || slot == 31 ) )
            isOutlinePad = true;
        else if( isOutline )
            slots[slot].shape = slots[slot].alternateShape = PAD_SHAPE_RECT;
    }

    // A custom shape, a trapezoid or an odd chamfer is a numbered pad with a small anchor and a region that holds
    // the outline, which is how Altium holds a pad of any other shape
    SHAPE_POLY_SET                          outline;
    std::vector<std::unique_ptr<PCB_SHAPE>> strokes;
    VECTOR2I                                anchorSize = slots[layer == ALTIUM_BOTTOM ? 31 : 0].size;

    for( int slot : { 0, 31 } )
    {
        PCB_LAYER_ID outlineLayer = layerOfSlot( slot );

        if( aPad.GetShape( outlineLayer ) == PAD_SHAPE::CUSTOM )
            isOutlinePad = true;
    }

    if( isOutlinePad )
    {
        const int          maxError = 1000;
        const PCB_LAYER_ID outlineLayer = referenceLayer;

        if( aPad.GetShape( outlineLayer ) == PAD_SHAPE::CUSTOM )
        {
            // The primitives, turned and moved as the pad is
            for( const std::shared_ptr<PCB_SHAPE>& primitive : aPad.GetPrimitives( outlineLayer ) )
            {
                // A line is copper of its own on the pad, which the reader folds back into the pad it touches
                if( !primitive->IsAnyFill() && primitive->GetShape() != SHAPE_T::POLY )
                {
                    PCB_SHAPE* stroke = static_cast<PCB_SHAPE*>( primitive->Clone() );
                    stroke->Rotate( VECTOR2I( 0, 0 ), aPad.GetFPRelativeOrientation() );
                    stroke->Move( padPosition( aPad ) + aPad.GetOffset( outlineLayer ) );
                    stroke->SetLayer( outlineLayer );
                    strokes.emplace_back( stroke );
                    continue;
                }

                SHAPE_POLY_SET shapePolygon;
                primitive->TransformShapeToPolygon( shapePolygon, UNDEFINED_LAYER, 0, maxError, ERROR_INSIDE );
                shapePolygon.Rotate( aPad.GetFPRelativeOrientation() );
                shapePolygon.Move( padPosition( aPad ) + aPad.GetOffset( outlineLayer ) );
                outline.BooleanAdd( shapePolygon );
            }

            // the anchor stands in the place the pad is
            PAD_LAYER anchor;
            anchor.size = aPad.GetSize( outlineLayer );
            anchor.shape =
                    aPad.GetAnchorPadShape( outlineLayer ) == PAD_SHAPE::RECTANGLE ? PAD_SHAPE_RECT : PAD_SHAPE_CIRCLE;
            anchor.alternateShape = anchor.shape;
            anchor.cornerRadius = anchor.shape == PAD_SHAPE_CIRCLE ? 100 : 0;

            for( PAD_LAYER& slotLayer : slots )
            {
                slotLayer = anchor;
                slotLayer.offset = VECTOR2I( 0, 0 );
            }
        }
        else
        {
            aPad.TransformShapeToPolygon( outline, outlineLayer, 0, maxError, ERROR_INSIDE );

            int small = std::max( 1, std::min( anchorSize.x, anchorSize.y ) / 10 );

            for( PAD_LAYER& slotLayer : slots )
            {
                slotLayer.size = VECTOR2I( small, small );
                slotLayer.shape = slotLayer.alternateShape = PAD_SHAPE_CIRCLE;
                slotLayer.cornerRadius = 100;
                slotLayer.offset = VECTOR2I( 0, 0 );
            }

            loss( wxS( "pad outline written as a region" ) );
        }

        outline.Simplify();

        if( aPad.GetShape( outlineLayer ) == PAD_SHAPE::CUSTOM && ( layer == ALTIUM_MULTI_LAYER ) )
            loss( wxS( "through-hole custom pad outline written on one outer layer" ) );

        mode = PAD_MODE_SIMPLE;
    }

    // The hole
    int    hole = 0;
    int    holeShape = 0; // round
    int    slotLength = 0;
    double slotRotation = 0.0;

    if( hasHole )
    {
        VECTOR2I drill = aPad.GetDrillSize();

        switch( aPad.GetDrillShape() )
        {
        case PAD_DRILL_SHAPE::OBLONG:
            if( drill.x == drill.y )
            {
                hole = drill.x;
            }
            else
            {
                holeShape = 2;
                hole = std::min( drill.x, drill.y );
                slotLength = std::max( drill.x, drill.y );
                slotRotation = drill.x >= drill.y ? 0.0 : 90.0;
            }

            break;

        case PAD_DRILL_SHAPE::RECTANGLE:
            holeShape = 1;
            hole = std::max( drill.x, drill.y );

            if( drill.x != drill.y )
                loss( wxS( "rectangular hole written square" ) );

            break;

        default: hole = drill.x; break;
        }
    }

    uint16_t flags = FLAGS_SAVED_UNLOCKED;

    if( !aPad.IsOnLayer( F_Mask ) )
        flags |= FLAG_TENT_TOP;

    if( !aPad.IsOnLayer( B_Mask ) && layer != ALTIUM_TOP )
        flags |= FLAG_TENT_BOTTOM;

    // Subrecords one to four
    BYTES record;
    record.U8( RECORD_PAD );
    record.Raw( stringBlock( aPad.GetNumber() ) );
    record.Raw( stringBlock( wxEmptyString ) );
    record.Raw( stringBlock( wxS( "|&|0" ) ) );
    record.Block( std::vector<uint8_t>( 1, 0 ) );

    // Subrecord five
    std::vector<uint8_t> five( PAD_FIFTH_SUBRECORD_LENGTH, 0 );
    {
        BYTES head;
        commonHeader( head, layer, flags );
        writePoint( head, padPosition( aPad ) );

        VECTOR2I topSize = slots[0].size;
        VECTOR2I middleSize = slots[1].size;
        VECTOR2I bottomSize = slots[31].size;

        head.I32( toAltium( topSize.x ) ).I32( toAltium( topSize.y ) );
        head.I32( toAltium( middleSize.x ) ).I32( toAltium( middleSize.y ) );
        head.I32( toAltium( bottomSize.x ) ).I32( toAltium( bottomSize.y ) );
        head.I32( toAltium( hole ) );
        head.U8( slots[0].shape ).U8( slots[1].shape ).U8( slots[31].shape );
        head.F64( direction );
        head.U8( attribute == PAD_ATTRIB::NPTH ? 0 : 1 );

        std::copy( head.Data().begin(), head.Data().end(), five.begin() );
        std::copy( std::begin( PAD_TAIL_TEMPLATE ), std::end( PAD_TAIL_TEMPLATE ), five.begin() + PAD_TAIL_START );
    }

    five[62] = static_cast<uint8_t>( mode );

    if( aPad.GetLocalSolderPasteMargin().has_value() )
    {
        putI32( five, 86, toAltium( *aPad.GetLocalSolderPasteMargin() ) );
        five[101] = MODE_MANUAL;
    }
    else
    {
        five[101] = MODE_RULE;
    }

    if( aPad.GetLocalSolderMaskMargin().has_value() )
    {
        putI32( five, 90, toAltium( *aPad.GetLocalSolderMaskMargin() ) );
        five[102] = MODE_MANUAL;
    }
    else
    {
        five[102] = MODE_RULE;
    }

    putF64( five, 106, holeShape == 2 ? slotRotation : 0.0 );
    putI32( five, 114, static_cast<int32_t>( v7LayerId( layer ) ) );

    std::string seed = m_footprintName + "/" + std::to_string( padIndex );
    fillIdentity( five.data() + 126, 32, seed );

    putI32( five, 158, toAltium( aPad.GetPadToDieLength() ) );

    if( aPad.GetPadToDieDelay() != 0 )
        putF64( five, 194, static_cast<double>( aPad.GetPadToDieDelay() ) / 1e18 );

    record.Block( five );

    // Subrecord six, the sizes and shapes of every layer and the shape of the hole
    BYTES six;

    for( int i = 0; i < 29; i++ )
    {
        VECTOR2I size = mode == PAD_MODE_FULL_STACK ? slots[i + 2].size : slots[1].size;
        six.I32( toAltium( size.x ) );
    }

    for( int i = 0; i < 29; i++ )
    {
        VECTOR2I size = mode == PAD_MODE_FULL_STACK ? slots[i + 2].size : slots[1].size;
        six.I32( toAltium( size.y ) );
    }

    for( int i = 0; i < 29; i++ )
        six.U8( mode == PAD_MODE_FULL_STACK ? slots[i + 2].shape : slots[1].shape );

    six.U8( 0 );
    six.U8( holeShape );
    six.I32( toAltium( slotLength ) );
    six.F64( holeShape == 2 || holeShape == 1 ? slotRotation : 0.0 );

    for( int slot = 0; slot < 32; slot++ )
        six.I32( hasHole ? toAltium( slots[slot].offset.x ) : 0 );

    for( int slot = 0; slot < 32; slot++ )
        six.I32( hasHole ? -toAltium( slots[slot].offset.y ) : 0 );

    bool hasRoundRect = false;

    for( const PAD_LAYER& slotLayer : slots )
        hasRoundRect |= slotLayer.alternateShape == PAD_SHAPE_ROUND_RECT;

    six.U8( hasRoundRect ? 1 : 0 );

    for( int slot = 0; slot < 32; slot++ )
        six.U8( mode == PAD_MODE_FULL_STACK || slot == 0 || slot == 31 ? slots[slot].alternateShape
                                                                       : slots[1].alternateShape );

    for( int slot = 0; slot < 32; slot++ )
        six.U8( mode == PAD_MODE_FULL_STACK || slot == 0 || slot == 31 ? slots[slot].cornerRadius
                                                                       : slots[1].cornerRadius );

    record.Block( six.Data() );

    m_out.Raw( record.Data() );
    m_count++;

    if( isOutlinePad )
    {
        writeRegion( outline, layer == ALTIUM_BOTTOM ? ALTIUM_BOTTOM : ALTIUM_TOP, &aPad );

        for( const std::unique_ptr<PCB_SHAPE>& stroke : strokes )
            writeShape( *stroke );
    }
}


void WRITER::writeShape( const PCB_SHAPE& aShape )
{
    int layer = m_plan.Altium( aShape.GetLayer() );

    if( layer == 0 )
    {
        loss( wxS( "graphic on a layer with no Altium counterpart" ) );
        return;
    }

    const int width = aShape.GetWidth();
    const int maxError = 1000;

    if( aShape.GetStroke().GetLineStyle() != LINE_STYLE::SOLID
        && aShape.GetStroke().GetLineStyle() != LINE_STYLE::DEFAULT )
        loss( wxS( "dashed line written solid" ) );

    switch( aShape.GetShape() )
    {
    case SHAPE_T::SEGMENT: writeTrack( aShape.GetStart(), aShape.GetEnd(), width, layer ); return;

    case SHAPE_T::ARC:
        writeArcShape( SHAPE_ARC( aShape.GetStart(), aShape.GetArcMid(), aShape.GetEnd(), 0 ), width, layer );
        return;

    case SHAPE_T::CIRCLE:
        if( !aShape.IsAnyFill() )
        {
            writeArc( aShape.GetCenter(), aShape.GetRadius(), 0.0, 360.0, width, layer );
            return;
        }

        break;

    case SHAPE_T::RECTANGLE:
        if( aShape.IsAnyFill() )
        {
            std::vector<VECTOR2I> corners = aShape.GetRectCorners();

            if( aShape.GetCornerRadius() == 0 && width == 0 && corners.size() == 4
                && ( ( corners[0].x == corners[1].x && corners[1].y == corners[2].y )
                     || ( corners[0].y == corners[1].y && corners[1].x == corners[2].x ) ) )
            {
                writeFill( corners[0], corners[2], layer );
                return;
            }
        }

        break;

    case SHAPE_T::POLY:
    case SHAPE_T::BEZIER: break;

    default: loss( wxS( "graphic shape Altium cannot hold" ) ); return;
    }

    if( aShape.IsAnyFill() )
    {
        SHAPE_POLY_SET polygons;
        aShape.TransformShapeToPolygon( polygons, aShape.GetLayer(), 0, maxError, ERROR_INSIDE );

        if( width > 0 && aShape.GetShape() != SHAPE_T::POLY )
            loss( wxS( "outline of a filled graphic merged into its fill" ), 0 );

        polygons.Simplify();
        writeRegion( polygons, layer );
        return;
    }

    // an outline: its edges as tracks and arcs
    for( SHAPE* effective : aShape.MakeEffectiveShapes( true ) )
    {
        if( effective->Type() == SH_SEGMENT )
        {
            SEG segment = static_cast<SHAPE_SEGMENT*>( effective )->GetSeg();
            writeTrack( segment.A, segment.B, width, layer );
        }
        else if( effective->Type() == SH_ARC )
        {
            writeArcShape( *static_cast<SHAPE_ARC*>( effective ), width, layer );
        }
        else if( effective->Type() == SH_LINE_CHAIN )
        {
            const SHAPE_LINE_CHAIN* chain = static_cast<SHAPE_LINE_CHAIN*>( effective );

            for( int i = 0; i < chain->SegmentCount(); i++ )
                writeTrack( chain->CSegment( i ).A, chain->CSegment( i ).B, width, layer );
        }
        else
        {
            loss( wxS( "graphic shape Altium cannot hold" ) );
        }

        delete effective;
    }
}


void WRITER::writeText( const BOARD_ITEM& aItem, const EDA_TEXT& aText, int aLayer, bool aIsDesignator,
                        bool aIsComment )
{
    wxString text = aText.GetText();

    if( aIsDesignator )
        text = wxS( ".Designator" );
    else if( aIsComment )
        text = wxS( ".Comment" );
    else if( text == wxS( "${VALUE}" ) )
        text = wxS( ".Comment" );
    else if( text == wxS( "${REFERENCE}" ) )
        text = wxS( ".Designator" );
    else if( text == wxS( "${LAYER}" ) )
        text = wxS( ".Layer_Name" );

    const bool      isMirrored = aText.IsMirrored();
    const VECTOR2I  size = aText.GetTextSize();
    const int       height = std::max( size.y, 1 );
    const EDA_ANGLE angle = aText.GetTextAngle();
    const bool      isMultiline = aText.GetText().Contains( wxS( "\n" ) );


    // KiCad draws the text on its own measure of the glyphs, which the reader copies; so the record is set to
    // land the reader's text where this text is
    std::unique_ptr<BOARD_ITEM> measuring( static_cast<BOARD_ITEM*>( aItem.Clone() ) );
    EDA_TEXT*                   measure = dynamic_cast<EDA_TEXT*>( measuring.get() );

    if( !measure )
        return;

    const int strokeWidth = aText.GetTextThickness() > 0 ? aText.GetTextThickness() : aText.GetEffectiveTextPenWidth();

    measure->SetFont( nullptr );
    measure->SetTextThickness( strokeWidth );
    measure->SetBold( false );
    measure->SetBoldFlag( false );

    VECTOR2I position;
    double   rectWidth = 0;

    TEXT_ATTRIBUTES original = measure->GetAttributes();
    int justification = 8 + 1; // left bottom, Altium's 9 positions run from 1 (left top) to 9 (right bottom)

    // The reader falls back to justifying the text in a box when its glyph run has no width inside its pen
    bool isRun = !isMultiline;

    if( isRun )
    {
        measure->SetTextAngle( ANGLE_0 );
        measure->SetTextPos( VECTOR2I( 0, 0 ) );
        measure->SetMirrored( false );
        measure->SetHorizJustify( GR_TEXT_H_ALIGN_LEFT );
        measure->SetVertJustify( GR_TEXT_V_ALIGN_BOTTOM );
        measure->SetTextSize( VECTOR2I( height, height ) );

        if( measure->GetEffectiveTextShape()->BBox().GetWidth() - measure->GetEffectiveTextPenWidth() <= 0 )
            isRun = false;

        measure->SetAttributes( original );
    }

    if( isRun )
    {
        // The reader measures a square left-bottom run and scales it
        measure->SetTextAngle( ANGLE_0 );
        measure->SetTextPos( VECTOR2I( 0, 0 ) );
        measure->SetMirrored( isMirrored );

        // where this text's ink sits with the anchor at the origin
        measure->SetTextSize( size );
        BOX2I originalInk = measure->GetEffectiveTextShape()->BBox();

        measure->SetHorizJustify( GR_TEXT_H_ALIGN_LEFT );
        measure->SetVertJustify( GR_TEXT_V_ALIGN_BOTTOM );
        BOX2I leftBottomInk = measure->GetEffectiveTextShape()->BBox();

        VECTOR2I shift = originalInk.GetOrigin() - leftBottomInk.GetOrigin();

        VECTOR2I anchor = aText.GetTextPos() + [&]()
        {
            VECTOR2I rotated = shift;
            RotatePoint( rotated, angle );
            return rotated;
        }();

        // the reader's square run
        measure->SetMirrored( false );
        measure->SetTextSize( VECTOR2I( height, height ) );
        BOX2I  run = measure->GetEffectiveTextShape()->BBox();
        double pen = measure->GetEffectiveTextPenWidth();
        double centreWidth = run.GetWidth() - pen;

        double scale = std::clamp( static_cast<double>( size.x ) / height, 0.5, 1.35 );

        if( std::abs( scale - static_cast<double>( size.x ) / height ) > 1e-9 )
            loss( wxS( "text width factor outside Altium's range" ) );

        if( centreWidth <= 0 )
            scale = 1.0;

        rectWidth = scale * centreWidth + 2.0 * strokeWidth;

        double sign = isMirrored ? -1.0 : 1.0;
        double alongRun = -( run.GetLeft() + pen / 2.0 ) * scale;
        double down = 0.1302 * height;

        VECTOR2I offset( KiROUND( sign * alongRun ), KiROUND( down ) );
        RotatePoint( offset, angle );
        position = anchor - offset;


        measure->SetAttributes( original );
    }
    else
    {
        // The reader justifies a text of several lines inside the box of its square run
        measure->SetTextSize( VECTOR2I( height, height ) );
        measure->SetTextAngle( ANGLE_0 );
        measure->SetMirrored( isMirrored );

        int measured = measure->GetTextBox( nullptr ).GetWidth() - 3 * measure->GetEffectiveTextPenWidth();

        if( isMirrored )
            measured = -measured;

        VECTOR2I          offset( 0, 0 );
        GR_TEXT_H_ALIGN_T horizontal = aText.GetHorizJustify();
        GR_TEXT_V_ALIGN_T vertical = aText.GetVertJustify();

        if( horizontal == GR_TEXT_H_ALIGN_CENTER )
            offset.x += measured / 2;
        else if( horizontal == GR_TEXT_H_ALIGN_RIGHT )
            offset.x += measured;

        if( vertical == GR_TEXT_V_ALIGN_TOP )
            offset.y -= height;
        else if( vertical == GR_TEXT_V_ALIGN_CENTER )
            offset.y -= height / 2;

        if( vertical == GR_TEXT_V_ALIGN_TOP )
            offset.y -= static_cast<int>( height * 0.0407 );
        else if( vertical == GR_TEXT_V_ALIGN_CENTER )
            offset.y += static_cast<int>( height * 0.0355 );
        else
            offset.y += static_cast<int>( height * 0.1225 );

        RotatePoint( offset, angle );
        position = aText.GetTextPos() - offset;

        int row = vertical == GR_TEXT_V_ALIGN_TOP ? 0 : vertical == GR_TEXT_V_ALIGN_CENTER ? 1 : 2;
        int column = horizontal == GR_TEXT_H_ALIGN_LEFT ? 0 : horizontal == GR_TEXT_H_ALIGN_CENTER ? 1 : 2;
        justification = column * 3 + row + 1;

        if( size.x != size.y )
            loss( wxS( "text of several lines drawn with equal width and height" ) );
    }

    // The record
    std::vector<uint8_t> record( std::begin( TEXT_TEMPLATE ), std::end( TEXT_TEMPLATE ) );

    {
        BYTES head;
        commonHeader( head, aLayer, FLAGS_SAVED_UNLOCKED );
        std::copy( head.Data().begin(), head.Data().end(), record.begin() );
    }

    VECTOR2I altium = altiumPoint( position );
    putI32( record, 13, altium.x );
    putI32( record, 17, altium.y );
    putI32( record, 21, toAltium( height ) );
    putU16( record, 25, 1 );
    putF64( record, 27, EDA_ANGLE( angle ).Normalize().AsDegrees() );
    record[35] = isMirrored ? 1 : 0;
    putI32( record, 36, toAltium( strokeWidth ) );
    record[40] = aIsComment ? 1 : 0;
    record[41] = aIsDesignator ? 1 : 0;
    record[43] = 0;
    record[44] = aText.IsBold() ? 1 : 0;
    record[45] = aText.IsItalic() ? 1 : 0;
    putI32( record, 115, static_cast<int32_t>( m_wideStrings.size() ) );
    putI32( record, 124, toAltium( static_cast<int>( std::lround( rectWidth ) ) ) );
    putI32( record, 128, toAltium( height ) );
    record[132] = static_cast<uint8_t>( justification );
    record[160] = 0;
    putI32( record, 226, static_cast<int32_t>( v7LayerId( aLayer ) ) );
    record[230] = 0;
    record[231] = 0;
    record[240] = isRun ? 0 : 1;

    m_wideStrings.push_back( text );

    m_out.U8( RECORD_TEXT ).Block( record );
    m_out.Raw( stringBlock( text ) );
    m_count++;
}


std::vector<uint8_t> WRITER::FootprintData( const FOOTPRINT& aFootprint, int& aPrimitiveCount,
                                            std::vector<wxString>& aWideStrings )
{
    m_data = BYTES();
    m_count = 0;
    m_padIndex = 0;
    m_wideStrings.clear();
    m_footprint = &aFootprint;
    m_footprintName = aFootprint.GetFPID().GetLibItemName().wx_str().ToStdString();

    m_data.Raw( stringBlock( aFootprint.GetFPID().GetLibItemName().wx_str() ) );

    for( const PAD* pad : aFootprint.Pads() )
        writePad( *pad );

    for( const BOARD_ITEM* item : aFootprint.GraphicalItems() )
    {
        if( item->Type() == PCB_SHAPE_T )
        {
            writeShape( *static_cast<const PCB_SHAPE*>( item ) );
        }
        else if( item->Type() == PCB_TEXT_T )
        {
            const PCB_TEXT* text = static_cast<const PCB_TEXT*>( item );
            int             layer = m_plan.Altium( text->GetLayer() );

            if( !text->IsVisible() )
                loss( wxS( "hidden text" ) );
            else if( layer == 0 || text->GetText().IsEmpty() )
                loss( wxS( "text on a layer with no Altium counterpart" ) );
            else
                writeText( *text, *text, layer, false, false );
        }
        else
        {
            loss( wxS( "graphic item Altium cannot hold" ) );
        }
    }

    for( const PCB_FIELD* field : { &aFootprint.Reference(), &aFootprint.Value() } )
    {
        int layer = m_plan.Altium( field->GetLayer() );

        if( !field->IsVisible() || layer == 0 || field->GetText().IsEmpty() )
        {
            loss( wxS( "hidden reference or value" ) );
            continue;
        }

        writeText( *field, *field, layer, field == &aFootprint.Reference(), field == &aFootprint.Value() );
    }

    for( const ZONE* zone : aFootprint.Zones() )
    {
        if( zone->GetIsRuleArea() )
            writeRuleArea( *zone );
        else
            loss( wxS( "copper or other zone" ) );
    }

    if( !aFootprint.Models().empty() )
        loss( wxS( "3D model reference" ), static_cast<int>( aFootprint.Models().size() ) );

    aPrimitiveCount = m_count;
    aWideStrings = m_wideStrings;
    return m_data.Data();
}


/// The storage name of a footprint: 31 characters, no slash, one of a kind
std::string storageName( const wxString& aName, std::set<std::string>& aTaken )
{
    std::string base;

    for( wxUniChar character : aName )
    {
        unsigned long code = character.GetValue();

        if( code == '/' )
            base.push_back( '_' );
        else if( code < 128 && code >= 32 )
            base.push_back( static_cast<char>( code ) );
        else
            base.push_back( '_' );
    }

    base = base.substr( 0, 31 );

    std::string name = base;

    for( int suffix = 2; aTaken.count( name ); suffix++ )
    {
        std::string tail = "~" + std::to_string( suffix );
        name = base.substr( 0, 31 - tail.size() ) + tail;
    }

    aTaken.insert( name );
    return name;
}


void collectLayers( const FOOTPRINT& aFootprint, std::set<PCB_LAYER_ID>& aLayers )
{
    for( const BOARD_ITEM* item : aFootprint.GraphicalItems() )
        aLayers.insert( item->GetLayer() );

    aLayers.insert( aFootprint.Reference().GetLayer() );
    aLayers.insert( aFootprint.Value().GetLayer() );
}

} // namespace


std::vector<uint8_t> ALTIUM_PCBLIB_WRITER::Serialize( const std::vector<const FOOTPRINT*>& aFootprints ) const
{
    m_losses.clear();

    std::set<PCB_LAYER_ID> usedLayers;

    for( const FOOTPRINT* footprint : aFootprints )
        collectLayers( *footprint, usedLayers );

    LAYER_PLAN plan( usedLayers );
    WRITER     writer( m_losses, plan );

    COMPOUND_FILE_WRITER file;

    try
    {
        // FileHeader: the title, the format's version and the library's own identifier
        {
            BYTES header;
            header.U32( 27 ).U8( 27 );
            const std::string title = "PCB 6.0 Binary Library File";
            header.Raw( reinterpret_cast<const uint8_t*>( title.data() ), title.size() );
            header.F64( 5.01 );
            std::string identifier = "RKTCTNLB";
            header.U32( static_cast<uint32_t>( identifier.size() + 1 ) );
            header.U8( static_cast<uint32_t>( identifier.size() ) );
            header.Raw( reinterpret_cast<const uint8_t*>( identifier.data() ), identifier.size() );
            file.AddStream( "FileHeader", header.Data() );
        }

        std::set<std::string>    taken;
        std::vector<std::string> keys;

        for( const FOOTPRINT* footprint : aFootprints )
            keys.push_back( storageName( footprint->GetFPID().GetLibItemName().wx_str(), taken ) );

        // SectionKeys names the footprints whose storage name is not their own
        std::vector<size_t> renamed;

        for( size_t i = 0; i < aFootprints.size(); i++ )
        {
            if( wxString::FromUTF8( keys[i].c_str() ) != aFootprints[i]->GetFPID().GetLibItemName().wx_str() )
                renamed.push_back( i );
        }

        if( !renamed.empty() )
        {
            BYTES sectionKeys;
            sectionKeys.U32( static_cast<uint32_t>( renamed.size() ) );

            for( size_t i : renamed )
            {
                sectionKeys.Raw( stringBlock( aFootprints[i]->GetFPID().GetLibItemName().wx_str() ) );
                sectionKeys.Raw( stringBlock( wxString::FromUTF8( keys[i].c_str() ) ) );
            }

            file.AddStream( "SectionKeys", sectionKeys.Data() );
        }

        // Library
        file.AddStorage( "Library" );
        file.AddStream( "Library/Header", BYTES().U32( 1 ).Data() );

        {
            time_t    now = time( nullptr );
            struct tm parts;
            char      date[32];
            char      clock[32];

            gmtime_r( &now, &parts );
            snprintf( date, sizeof( date ), "%d/%d/%d", parts.tm_mday, parts.tm_mon + 1, parts.tm_year + 1900 );
            snprintf( clock, sizeof( clock ), "%02d:%02d:%02d", parts.tm_hour, parts.tm_min, parts.tm_sec );

            std::string properties =
                    "|HEADER=PCB 6.0 Binary Library File|KIND=Protel_Advanced_PCB_Library|VERSION=3.00";
            properties += std::string( "|DATE=" ) + date + "|TIME=" + clock;
            properties += "|V9_MASTERSTACK_STYLE=0|V9_MASTERSTACK_NAME=Master layer stack"
                          "|V9_MASTERSTACK_SHOWTOPDIELECTRIC=FALSE|V9_MASTERSTACK_SHOWBOTTOMDIELECTRIC=FALSE"
                          "|V9_MASTERSTACK_ISFLEX=FALSE";
            properties += plan.LayerTable();
            properties += "|LAYERSETSCOUNT=1|WEIGHT=" + std::to_string( aFootprints.size() );

            BYTES data;
            data.Raw( propertyBlock( properties ) );
            data.U32( static_cast<uint32_t>( aFootprints.size() ) );

            for( const FOOTPRINT* footprint : aFootprints )
                data.Raw( stringBlock( footprint->GetFPID().GetLibItemName().wx_str() ) );

            file.AddStream( "Library/Data", data.Data() );
        }

        {
            std::string table;

            for( const FOOTPRINT* footprint : aFootprints )
            {
                table += "Name=" + latin1( footprint->GetFPID().GetLibItemName().wx_str() )
                         + "|Pad Count=" + std::to_string( footprint->Pads().size() )
                         + "|Height=0|Description=" + latin1( footprint->GetLibDescription() ) + "\r\n";
            }

            file.AddStorage( "Library/ComponentParamsTOC" );
            file.AddStream( "Library/ComponentParamsTOC/Header", BYTES().U32( 1 ).Data() );
            file.AddStream( "Library/ComponentParamsTOC/Data", propertyBlock( table ) );
        }

        file.AddStorage( "Library/LayerKindMapping" );
        file.AddStream( "Library/LayerKindMapping/Header", BYTES().U32( 1 ).Data() );
        {
            BYTES             mapping;
            const std::string version = "1.0";
            mapping.U32( static_cast<uint32_t>( ( version.size() + 1 ) * 2 ) );

            for( char character : version )
                mapping.U16( static_cast<uint8_t>( character ) );

            mapping.U16( 0 );
            mapping.U32( 0 ).U32( 0 );
            file.AddStream( "Library/LayerKindMapping/Data", mapping.Data() );
        }

        file.AddStorage( "Library/PadViaLibrary" );
        file.AddStream( "Library/PadViaLibrary/Header", BYTES().U32( 0 ).Data() );
        file.AddStream( "Library/PadViaLibrary/Data",
                        propertyBlock( "|PADVIALIBRARY.LIBRARYID={00000000-0000-0000-0000-000000000000}"
                                       "|PADVIALIBRARY.LIBRARYNAME=|PADVIALIBRARY.DISPLAYUNITS=1" ) );

        file.AddStorage( "Library/Models" );
        file.AddStream( "Library/Models/Header", BYTES().U32( 0 ).Data() );
        file.AddStream( "Library/Models/Data", std::vector<uint8_t>() );

        // The footprints
        for( size_t i = 0; i < aFootprints.size(); i++ )
        {
            const FOOTPRINT& footprint = *aFootprints[i];
            const wxString   name = footprint.GetFPID().GetLibItemName().wx_str();

            int                   count = 0;
            std::vector<wxString> wideStrings;
            std::vector<uint8_t>  data = writer.FootprintData( footprint, count, wideStrings );

            file.AddStorage( keys[i] );
            file.AddStream( keys[i] + "/Header", BYTES().U32( static_cast<uint32_t>( count ) ).Data() );

            std::string parameters = "|PATTERN=" + latin1( name ) + "|HEIGHT=0mil";

            if( !isLatin1( name ) )
            {
                std::string codes;

                for( wxUniChar character : name )
                    codes += ( codes.empty() ? "" : "," ) + std::to_string( character.GetValue() );

                parameters += "|UNICODE=EXISTS|UNICODE__PATTERN=" + codes;
            }

            wxString description = footprint.GetLibDescription();
            parameters += isLatin1( description ) ? "|DESCRIPTION=" + latin1( description )
                                                  : "|%UTF8%DESCRIPTION=" + std::string( description.utf8_str() );
            parameters += "|ITEMGUID=|REVISIONGUID=";
            file.AddStream( keys[i] + "/Parameters", propertyBlock( parameters ) );

            std::string wide;

            for( size_t textIndex = 0; textIndex < wideStrings.size(); textIndex++ )
            {
                std::string codes;

                for( wxUniChar character : wideStrings[textIndex] )
                    codes += ( codes.empty() ? "" : "," ) + std::to_string( character.GetValue() );

                wide += "|ENCODEDTEXT" + std::to_string( textIndex ) + "=" + codes;
            }

            file.AddStream( keys[i] + "/WideStrings", propertyBlock( wide ) );
            file.AddStream( keys[i] + "/Data", data );
        }

        return file.ToBuffer();
    }
    catch( const std::invalid_argument& error )
    {
        THROW_IO_ERROR( error.what() );
    }

    return {};
}


void ALTIUM_PCBLIB_WRITER::Write( const wxString& aFilePath, const std::vector<const FOOTPRINT*>& aFootprints ) const
{
    std::vector<uint8_t> buffer = Serialize( aFootprints );

    FILE* output = wxFopen( aFilePath, wxS( "wb" ) );

    if( !output )
        THROW_IO_ERROR( wxString::Format( wxS( "Cannot write %s" ), aFilePath ) );

    size_t written = fwrite( buffer.data(), 1, buffer.size(), output );

    if( fclose( output ) != 0 || written != buffer.size() )
        THROW_IO_ERROR( wxString::Format( wxS( "Cannot write %s" ), aFilePath ) );
}
