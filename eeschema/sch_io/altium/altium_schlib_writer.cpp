/*
 * This program source code file is part of KiCad, a free EDA CAD application.
 *
 * Copyright The KiCad Developers, see AUTHORS.txt for contributors.
 *
 * Portions derived from AltiumSharp, MIT License, Copyright (c) 2019-2026 Original Circuit Limited
 * (https://github.com/issus/AltiumSharp): the stream layout of a schematic library and the
 * binary pin record, re-implemented here from reading its SchLib writer.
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

#include "altium_schlib_writer.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <memory>
#include <cstring>
#include <map>
#include <set>
#include <stdexcept>
#include <string>
#include <tuple>

#include <fmt/format.h>

#include <wx/mstream.h>
#include <wx/wxcrt.h>
#include <wx/zstream.h>

#include <font/font.h>
#include <font/outline_font.h>
#include <io/altium/compound_file_writer.h>
#include <ki_exception.h>
#include <lib_symbol.h>
#include <pin_type.h>
#include <sch_field.h>
#include <sch_pin.h>
#include <sch_shape.h>
#include <sch_text.h>

#include "sch_io_altium.h"


namespace
{

/// Altium's coordinates are in units of 10 mil with a fraction of 1/100000 of a unit; KiCad's schematic unit is 100 nm.
constexpr int UNIT = 2540;
constexpr int FRACTION_DIVISOR = 100000;

constexpr int RECORD_COMPONENT = 1;
constexpr int RECORD_PIN = 2;
constexpr int RECORD_LABEL = 4;
constexpr int RECORD_BEZIER = 5;
constexpr int RECORD_POLYLINE = 6;
constexpr int RECORD_POLYGON = 7;
constexpr int RECORD_ELLIPSE = 8;
constexpr int RECORD_ARC = 12;
constexpr int RECORD_LINE = 13;
constexpr int RECORD_RECTANGLE = 14;
constexpr int RECORD_DESIGNATOR = 34;
constexpr int RECORD_PARAMETER = 41;
constexpr int RECORD_IMPLEMENTATION_LIST = 44;
constexpr int RECORD_IMPLEMENTATION = 45;

constexpr int DEFAULT_ALTIUM_COLOR = 0x000080; // Altium's dark red, the colour of a library body


struct SPLIT_COORDINATE
{
    int m_whole;
    int m_fraction;
};


SPLIT_COORDINATE splitCoordinate( int aInternalUnits )
{
    int whole = aInternalUnits / UNIT; // towards zero, as Altium's fraction carries the sign of the whole
    int remainder = aInternalUnits - whole * UNIT;
    int fraction = static_cast<int>( std::lround( remainder * static_cast<double>( FRACTION_DIVISOR ) / UNIT ) );

    return { whole, fraction };
}


int colorToAltium( const KIGFX::COLOR4D& aColor )
{
    if( aColor == KIGFX::COLOR4D::UNSPECIFIED )
        return DEFAULT_ALTIUM_COLOR;

    int red = static_cast<int>( std::lround( aColor.r * 255.0 ) );
    int green = static_cast<int>( std::lround( aColor.g * 255.0 ) );
    int blue = static_cast<int>( std::lround( aColor.b * 255.0 ) );

    return red | ( green << 8 ) | ( blue << 16 );
}


/// Altium's four line widths: smallest, small, medium, large
int lineWidthIndex( int aWidth )
{
    static const int widths[4] = { 254, 2540, 7620, 12700 };

    if( aWidth <= 0 )
        return 1;

    int best = 0;

    for( int i = 1; i < 4; i++ )
    {
        if( std::abs( widths[i] - aWidth ) < std::abs( widths[best] - aWidth ) )
            best = i;
    }

    return best;
}


int lineStyleIndex( LINE_STYLE aStyle )
{
    switch( aStyle )
    {
    case LINE_STYLE::DASH: return 1;
    case LINE_STYLE::DOT: return 2;
    case LINE_STYLE::DASHDOT:
    case LINE_STYLE::DASHDOTDOT: return 3;
    default: return 0;
    }
}


std::string toLatin1( const wxString& aText, bool& aIsLossless )
{
    std::string result;
    aIsLossless = true;

    for( wxUniChar ch : aText )
    {
        if( ch.GetValue() < 0x100 )
        {
            result.push_back( static_cast<char>( ch.GetValue() ) );
        }
        else
        {
            result.push_back( '?' );
            aIsLossless = false;
        }
    }

    return result;
}


void appendLittleEndian( std::vector<uint8_t>& aBytes, uint32_t aValue, int aCount )
{
    for( int i = 0; i < aCount; i++ )
        aBytes.push_back( ( aValue >> ( 8 * i ) ) & 0xFF );
}


/// One record of "|KEY=value|KEY=value" text, in a length-prefixed block
class TEXT_RECORD
{
public:
    explicit TEXT_RECORD( int aRecordId )
    {
        if( aRecordId > 0 )
            AddInt( "RECORD", aRecordId );
    }

    void AddRaw( const std::string& aKey, const std::string& aValue )
    {
        m_text += '|';
        m_text += aKey;
        m_text += '=';
        m_text += aValue;
    }

    void AddInt( const std::string& aKey, int aValue ) { AddRaw( aKey, std::to_string( aValue ) ); }

    void AddBool( const std::string& aKey, bool aValue )
    {
        if( aValue )
            AddRaw( aKey, "T" );
    }

    /// A string: Latin-1 as Altium's files have it, with the UTF-8 form beside it where Latin-1 cannot hold it
    void AddString( const std::string& aKey, const wxString& aValue )
    {
        bool        isLossless = true;
        std::string latin1 = toLatin1( aValue, isLossless );

        if( !isLossless )
            AddRaw( "%UTF8%" + aKey, std::string( aValue.utf8_str() ) );

        AddRaw( aKey, latin1 );
    }

    /// A length: the whole part, and the fraction when there is one
    void AddCoordinate( const std::string& aKey, int aInternalUnits )
    {
        SPLIT_COORDINATE split = splitCoordinate( aInternalUnits );

        AddInt( aKey, split.m_whole );

        if( split.m_fraction != 0 )
            AddInt( aKey + "_Frac", split.m_fraction );
    }

    /// A point of KiCad's, y down, as Altium's, y up
    void AddPoint( const std::string& aKeyX, const std::string& aKeyY, const VECTOR2I& aPoint )
    {
        AddCoordinate( aKeyX, aPoint.x );
        AddCoordinate( aKeyY, -aPoint.y );
    }

    void AddAngle( const std::string& aKey, double aDegrees )
    {
        // fmt is locale-independent: fixed notation, nine decimals, '.' as the separator, in every locale
        AddRaw( aKey, fmt::format( "{:.9f}", aDegrees ) );
    }

    std::vector<uint8_t> ToBlock() const
    {
        std::vector<uint8_t> block;
        appendLittleEndian( block, static_cast<uint32_t>( m_text.size() + 1 ), 4 );
        block.insert( block.end(), m_text.begin(), m_text.end() );
        block.push_back( 0 );
        return block;
    }

private:
    std::string m_text;
};


/// A binary block: three bytes of length and a flag byte of 1
std::vector<uint8_t> binaryBlock( const std::vector<uint8_t>& aPayload )
{
    std::vector<uint8_t> block;
    appendLittleEndian( block, static_cast<uint32_t>( aPayload.size() ) | 0x01000000, 4 );
    block.insert( block.end(), aPayload.begin(), aPayload.end() );
    return block;
}


void appendShortString( std::vector<uint8_t>& aBytes, const wxString& aText )
{
    bool        isLossless = true;
    std::string latin1 = toLatin1( aText, isLossless );

    if( latin1.size() > 255 )
        latin1.resize( 255 );

    aBytes.push_back( static_cast<uint8_t>( latin1.size() ) );
    aBytes.insert( aBytes.end(), latin1.begin(), latin1.end() );
}


/// KiCad's "~{OE}" is Altium's "O\E\": every character struck over is followed by a backslash
wxString overbarToAltium( const wxString& aName )
{
    wxString result;

    for( size_t i = 0; i < aName.length(); i++ )
    {
        if( aName[i] == '~' && i + 1 < aName.length() && aName[i + 1] == '{' )
        {
            size_t close = aName.find( '}', i + 2 );

            if( close != wxString::npos )
            {
                for( size_t k = i + 2; k < close; k++ )
                {
                    result += aName[k];
                    result += '\\';
                }

                i = close;
                continue;
            }
        }

        result += aName[i];
    }

    return result;
}


/// KiCad's stacked "[1,2,3]" is Altium's "1,2,3"
wxString pinNumberToAltium( const wxString& aNumber )
{
    if( aNumber.length() > 2 && aNumber.StartsWith( "[" ) && aNumber.EndsWith( "]" ) )
        return aNumber.Mid( 1, aNumber.length() - 2 );

    return aNumber;
}


int altiumElectricalType( ELECTRICAL_PINTYPE aType )
{
    switch( aType )
    {
    case ELECTRICAL_PINTYPE::PT_INPUT: return 0;
    case ELECTRICAL_PINTYPE::PT_BIDI: return 1;
    case ELECTRICAL_PINTYPE::PT_OUTPUT: return 2;
    case ELECTRICAL_PINTYPE::PT_OPENCOLLECTOR: return 3;
    case ELECTRICAL_PINTYPE::PT_TRISTATE: return 5;
    case ELECTRICAL_PINTYPE::PT_OPENEMITTER: return 6;
    case ELECTRICAL_PINTYPE::PT_POWER_IN:
    case ELECTRICAL_PINTYPE::PT_POWER_OUT: return 7;
    default: return 4; // passive, which is also the closest of Altium's to "free", "no connection" and "unspecified"
    }
}


/// What Altium needs to know of a text's font: its face, its cell and its style
struct ALTIUM_TEXT_STYLE
{
    wxString m_face;       ///< empty when the text is in none of Altium's faces
    int      m_cellHeight; ///< descender line to ascender line, a multiple of 10 internal units
    bool     m_isBold;
    bool     m_isItalic;

    bool operator<( const ALTIUM_TEXT_STYLE& aOther ) const
    {
        return std::tie( m_face, m_cellHeight, m_isBold, m_isItalic )
               < std::tie( aOther.m_face, aOther.m_cellHeight, aOther.m_isBold, aOther.m_isItalic );
    }
};


/**
 * The style that makes the importer draw \a aText as it is. A text in an outline font carries the face the importer
 * drew it in; the importer sizes a text from the font's cell, so the cell is the one that gives back the text's size.
 * Any other text takes \a aDefaultFace and a cell of twice its height.
 */
ALTIUM_TEXT_STYLE styleOf( const EDA_TEXT& aText, const wxString& aDefaultFace )
{
    int               height = std::max( 1, aText.GetTextSize().y );
    ALTIUM_TEXT_STYLE style = { aDefaultFace, height * 2, aText.IsBold(), aText.IsItalic() };

    KIFONT::FONT* font = aText.GetFont();

    if( font && font->IsOutline() )
    {
        const KIFONT::OUTLINE_FONT* outline = static_cast<const KIFONT::OUTLINE_FONT*>( font );

        style.m_face = font->GetName();

        double sizePerCell = outline->GetTextSizeForAscentPlusDescent( 1000000.0 ) / 1000000.0;
        int    estimate = static_cast<int>( std::lround( height / sizePerCell / 10.0 ) ) * 10;
        int    bestCell = estimate;
        int    bestError = std::numeric_limits<int>::max();

        // sizes come from cells in steps of 10 units, so the cell that gives the size is within a few steps
        for( int step = 0; step <= 6; step = ( step > 0 ? -step : -step + 1 ) )
        {
            int cell = estimate + step * 10;

            if( cell <= 0 )
                continue;

            int error = std::abs( static_cast<int>( std::lround( outline->GetTextSizeForAscentPlusDescent( cell ) ) )
                                  - height );

            if( error < bestError )
            {
                bestError = error;
                bestCell = cell;
            }

            if( error == 0 )
                break;
        }

        style.m_cellHeight = bestCell;
    }

    return style;
}


/// The fonts of a library: the header names them, the text records refer to them by number
class FONT_TABLE
{
public:
    explicit FONT_TABLE( const wxString& aDefaultFace ) :
            m_defaultFace( aDefaultFace )
    {
        // Font 1 is the sheet's system font, in which Altium draws pin names and numbers: 10 pt
        m_fonts.push_back( { aDefaultFace, 10 * UNIT, false, false } );
    }

    const wxString& DefaultFace() const { return m_defaultFace; }

    /// The 1-based number of the font a text is in, adding the font if the library has none like it
    int IdFor( const ALTIUM_TEXT_STYLE& aStyle )
    {
        for( size_t i = 0; i < m_fonts.size(); i++ )
        {
            if( !( m_fonts[i] < aStyle ) && !( aStyle < m_fonts[i] ) )
                return static_cast<int>( i ) + 1;
        }

        m_fonts.push_back( aStyle );
        return static_cast<int>( m_fonts.size() );
    }

    const std::vector<ALTIUM_TEXT_STYLE>& Fonts() const { return m_fonts; }

private:
    wxString                       m_defaultFace;
    std::vector<ALTIUM_TEXT_STYLE> m_fonts;
};


/// Altium's justification of a text's anchor, 0 bottom left to 8 top right, from KiCad's alignment
int altiumJustification( const EDA_TEXT& aText )
{
    int vertical = 0;

    switch( aText.GetVertJustify() )
    {
    case GR_TEXT_V_ALIGN_CENTER: vertical = 1; break;
    case GR_TEXT_V_ALIGN_TOP: vertical = 2; break;
    default: vertical = 0; break;
    }

    int horizontal = 0;

    switch( aText.GetHorizJustify() )
    {
    case GR_TEXT_H_ALIGN_CENTER: horizontal = 1; break;
    case GR_TEXT_H_ALIGN_RIGHT: horizontal = 2; break;
    default: horizontal = 0; break;
    }

    return vertical * 3 + horizontal;
}


/// Text turned a quarter reads upwards; KiCad draws no text upside down, so there is no 180 or 270
int altiumOrientation( const EDA_TEXT& aText )
{
    return aText.GetTextAngle().IsVertical() ? 1 : 0;
}


std::string uniqueIdFor( const std::string& aSeed )
{
    uint32_t hash = 2166136261u;

    for( char ch : aSeed )
        hash = ( hash ^ static_cast<uint8_t>( ch ) ) * 16777619u;

    std::string id;

    for( int i = 0; i < 8; i++ )
    {
        id.push_back( 'A' + hash % 26 );
        hash = hash / 26 + ( hash << 5 ) * 7 + i;
    }

    return id;
}


std::vector<uint8_t> zlibCompress( const std::vector<uint8_t>& aData )
{
    wxMemoryOutputStream memory;

    {
        wxZlibOutputStream zlib( memory, -1, wxZLIB_ZLIB );
        zlib.Write( aData.data(), aData.size() );
    }

    std::vector<uint8_t> result( memory.GetSize() );
    memory.CopyTo( result.data(), result.size() );
    return result;
}


/// One symbol's storage: the records and the pins' fractions
class SYMBOL_WRITER
{
public:
    SYMBOL_WRITER( const LIB_SYMBOL& aSymbol, FONT_TABLE& aFonts, const wxString& aName ) :
            m_symbol( aSymbol ),
            m_fonts( aFonts ),
            m_name( aName )
    {
    }

    void Build()
    {
        addComponent();
        addPins();
        addShapes();
        addTexts();
        addFields();
    }

    const std::vector<uint8_t>& Data() const { return m_data; }
    size_t                      RecordCount() const { return m_recordCount; }

    /// The pins' fractional coordinates stream, empty when no pin has a fraction
    std::vector<uint8_t> PinFractionStream() const
    {
        if( m_pinFractions.empty() )
            return {};

        TEXT_RECORD header( 0 );
        header.AddRaw( "HEADER", "PinFrac" );
        header.AddInt( "Weight", static_cast<int>( m_pinFractions.size() ) );
        std::vector<uint8_t> stream = header.ToBlock();

        for( const auto& [index, fractions] : m_pinFractions )
        {
            std::vector<uint8_t> raw;

            for( int fraction : fractions )
                appendLittleEndian( raw, static_cast<uint32_t>( fraction ), 4 );

            std::vector<uint8_t> compressed = zlibCompress( raw );
            std::string          indexName = std::to_string( index );

            std::vector<uint8_t> payload;
            payload.push_back( 0xD0 );
            payload.push_back( static_cast<uint8_t>( indexName.size() ) );
            payload.insert( payload.end(), indexName.begin(), indexName.end() );
            appendLittleEndian( payload, static_cast<uint32_t>( compressed.size() ), 4 );
            payload.insert( payload.end(), compressed.begin(), compressed.end() );

            std::vector<uint8_t> block = binaryBlock( payload );
            stream.insert( stream.end(), block.begin(), block.end() );
        }

        return stream;
    }

private:
    void addRecord( const TEXT_RECORD& aRecord )
    {
        std::vector<uint8_t> block = aRecord.ToBlock();
        m_data.insert( m_data.end(), block.begin(), block.end() );
        m_recordCount++;
    }

    static int ownerPart( int aUnit ) { return aUnit > 0 ? aUnit : -1; }

    /// The display modes (body styles, from 0) an item is drawn in
    std::vector<int> modesOf( const SCH_ITEM& aItem ) const
    {
        int bodyStyleCount = m_symbol.GetBodyStyleCount();

        if( aItem.GetBodyStyle() > 0 )
            return { aItem.GetBodyStyle() - 1 };

        std::vector<int> modes;

        for( int mode = 0; mode < std::max( 1, bodyStyleCount ); mode++ )
            modes.push_back( mode );

        return modes;
    }

    void addOwner( TEXT_RECORD& aRecord, const SCH_ITEM& aItem, int aMode ) const
    {
        aRecord.AddInt( "OwnerPartId", ownerPart( aItem.GetUnit() ) );

        if( aMode != 0 )
            aRecord.AddInt( "OwnerPartDisplayMode", aMode );
    }

    void addComponent()
    {
        int unitCount = std::max( 1, m_symbol.GetUnitCount() );

        TEXT_RECORD record( RECORD_COMPONENT );
        record.AddString( "LibReference", m_name );

        if( !m_symbol.GetDescription().IsEmpty() )
            record.AddString( "ComponentDescription", m_symbol.GetDescription() );

        record.AddInt( "PartCount", unitCount + 1 );
        record.AddInt( "DisplayModeCount", std::max( 1, m_symbol.GetBodyStyleCount() ) );
        record.AddInt( "IndexInSheet", -1 );
        record.AddInt( "OwnerPartId", -1 );
        record.AddInt( "CurrentPartId", 1 );
        record.AddRaw( "LibraryPath", "*" );
        record.AddRaw( "SourceLibraryName", "*" );
        record.AddRaw( "SheetPartFileName", "*" );
        record.AddRaw( "TargetFileName", "*" );
        record.AddRaw( "UniqueID", uniqueIdFor( std::string( m_name.utf8_str() ) ) );
        record.AddInt( "AreaColor", 11599871 );
        record.AddInt( "Color", DEFAULT_ALTIUM_COLOR );
        record.AddBool( "PartIDLocked", true );
        record.AddInt( "AllPinCount", static_cast<int>( m_symbol.GetDrawItems().size( SCH_PIN_T ) ) );
        addRecord( record );
    }

    void addPins()
    {
        for( const SCH_ITEM& item : m_symbol.GetDrawItems()[SCH_PIN_T] )
        {
            const SCH_PIN& pin = static_cast<const SCH_PIN&>( item );

            for( int mode : modesOf( pin ) )
                addPin( pin, mode );
        }
    }

    void addPin( const SCH_PIN& aPin, int aMode )
    {
        // Altium's location is the end of the pin at the body; KiCad's the end that connects
        int      length = aPin.GetLength();
        int      orientation = 0;
        VECTOR2I connection( aPin.GetPosition().x, -aPin.GetPosition().y ); // in Altium's y up
        VECTOR2I body = connection;

        switch( aPin.GetOrientation() )
        {
        case PIN_ORIENTATION::PIN_LEFT:
            orientation = 0;
            body.x -= length;
            break;
        case PIN_ORIENTATION::PIN_DOWN:
            orientation = 1;
            body.y -= length;
            break;
        case PIN_ORIENTATION::PIN_RIGHT:
            orientation = 2;
            body.x += length;
            break;
        case PIN_ORIENTATION::PIN_UP:
            orientation = 3;
            body.y += length;
            break;
        default: break;
        }

        SPLIT_COORDINATE x = splitCoordinate( body.x );
        SPLIT_COORDINATE y = splitCoordinate( body.y );
        SPLIT_COORDINATE l = splitCoordinate( length );

        for( int whole : { x.m_whole, y.m_whole, l.m_whole } )
        {
            if( whole < -32768 || whole > 32767 )
                THROW_IO_ERROR( wxString::Format( wxS( "Pin %s is outside what Altium's pin record can place" ),
                                                  aPin.GetNumber() ) );
        }

        int innerEdge = 0;
        int outerEdge = 0;

        switch( aPin.GetShape() )
        {
        case GRAPHIC_PINSHAPE::INVERTED: outerEdge = 1; break;
        case GRAPHIC_PINSHAPE::CLOCK: innerEdge = 3; break;
        case GRAPHIC_PINSHAPE::INVERTED_CLOCK:
            outerEdge = 1;
            innerEdge = 3;
            break;
        case GRAPHIC_PINSHAPE::INPUT_LOW: outerEdge = 4; break;
        case GRAPHIC_PINSHAPE::CLOCK_LOW:
            outerEdge = 4;
            innerEdge = 3;
            break;
        case GRAPHIC_PINSHAPE::OUTPUT_LOW: outerEdge = 17; break;
        default: break;
        }

        int conglomerate = orientation;

        if( !aPin.IsVisible() )
            conglomerate |= 0x04;

        if( aPin.GetNameTextSize() > 0 )
            conglomerate |= 0x08;

        if( aPin.GetNumberTextSize() > 0 )
            conglomerate |= 0x10;

        std::vector<uint8_t> payload;
        appendLittleEndian( payload, RECORD_PIN, 4 );
        payload.push_back( 0 );
        appendLittleEndian( payload, static_cast<uint32_t>( ownerPart( aPin.GetUnit() ) ) & 0xFFFF, 2 );
        payload.push_back( static_cast<uint8_t>( aMode ) );
        payload.push_back( static_cast<uint8_t>( innerEdge ) );
        payload.push_back( static_cast<uint8_t>( outerEdge ) );
        payload.push_back( 0 );                      // the symbol inside
        payload.push_back( 0 );                      // the symbol outside
        appendShortString( payload, wxEmptyString ); // description
        payload.push_back( 1 );                      // formal type
        payload.push_back( static_cast<uint8_t>( altiumElectricalType( aPin.GetType() ) ) );
        payload.push_back( static_cast<uint8_t>( conglomerate ) );
        appendLittleEndian( payload, static_cast<uint32_t>( l.m_whole ) & 0xFFFF, 2 );
        appendLittleEndian( payload, static_cast<uint32_t>( x.m_whole ) & 0xFFFF, 2 );
        appendLittleEndian( payload, static_cast<uint32_t>( y.m_whole ) & 0xFFFF, 2 );
        appendLittleEndian( payload, DEFAULT_ALTIUM_COLOR, 4 );
        appendShortString( payload, overbarToAltium( aPin.GetName() ) );
        appendShortString( payload, pinNumberToAltium( aPin.GetNumber() ) );
        appendShortString( payload, wxEmptyString ); // swap id group
        appendShortString( payload, wxS( "|&|" ) );  // part and sequence

        std::vector<uint8_t> block = binaryBlock( payload );
        m_data.insert( m_data.end(), block.begin(), block.end() );
        m_recordCount++;

        if( x.m_fraction || y.m_fraction || l.m_fraction )
            m_pinFractions[m_pinCount] = { x.m_fraction, y.m_fraction, l.m_fraction };

        m_pinCount++;
    }

    void addStrokeAndFill( TEXT_RECORD& aRecord, const SCH_SHAPE& aShape, bool aIsFillable )
    {
        STROKE_PARAMS stroke = aShape.GetStroke();

        aRecord.AddInt( "LineWidth", lineWidthIndex( stroke.GetWidth() ) );
        aRecord.AddInt( "Color", colorToAltium( stroke.GetColor() ) );

        if( aIsFillable && aShape.IsSolidFill() )
        {
            KIGFX::COLOR4D fill = aShape.GetFillColor();

            if( aShape.GetFillMode() == FILL_T::FILLED_SHAPE )
                fill = stroke.GetColor();

            aRecord.AddInt( "AreaColor", colorToAltium( fill ) );
            aRecord.AddBool( "IsSolid", true );
        }
    }

    void addShapes()
    {
        for( const SCH_ITEM& item : m_symbol.GetDrawItems()[SCH_SHAPE_T] )
        {
            const SCH_SHAPE& shape = static_cast<const SCH_SHAPE&>( item );

            for( int mode : modesOf( shape ) )
                addShape( shape, mode );
        }
    }

    void addShape( const SCH_SHAPE& aShape, int aMode )
    {
        switch( aShape.GetShape() )
        {
        case SHAPE_T::RECTANGLE:
        {
            TEXT_RECORD record( RECORD_RECTANGLE );
            addOwner( record, aShape, aMode );
            // the importer reads a rectangle's position as Altium's corner and its end as the location
            record.AddPoint( "Location.X", "Location.Y", aShape.GetEnd() );
            record.AddPoint( "Corner.X", "Corner.Y", aShape.GetPosition() );
            addStrokeAndFill( record, aShape, true );
            addRecord( record );
            break;
        }

        case SHAPE_T::CIRCLE:
        {
            TEXT_RECORD record( RECORD_ELLIPSE );
            addOwner( record, aShape, aMode );
            record.AddPoint( "Location.X", "Location.Y", aShape.GetCenter() );
            record.AddCoordinate( "Radius", aShape.GetRadius() );
            record.AddCoordinate( "SecondaryRadius", aShape.GetRadius() );
            addStrokeAndFill( record, aShape, true );
            addRecord( record );
            break;
        }

        case SHAPE_T::ARC:
        {
            VECTOR2I center = aShape.GetCenter();

            // the importer takes Altium's end angle for the arc's start
            auto angleOf = [&]( const VECTOR2I& aPoint )
            {
                double degrees = std::atan2( -static_cast<double>( aPoint.y - center.y ),
                                             static_cast<double>( aPoint.x - center.x ) )
                                 * 180.0 / M_PI;

                if( degrees < 0 )
                    degrees += 360.0;

                return degrees;
            };

            TEXT_RECORD record( RECORD_ARC );
            addOwner( record, aShape, aMode );
            record.AddPoint( "Location.X", "Location.Y", center );
            record.AddCoordinate( "Radius", aShape.GetRadius() );
            record.AddAngle( "StartAngle", angleOf( aShape.GetEnd() ) );
            record.AddAngle( "EndAngle", angleOf( aShape.GetStart() ) );
            addStrokeAndFill( record, aShape, false );
            addRecord( record );
            break;
        }

        case SHAPE_T::POLY:
        {
            std::vector<VECTOR2I> points;

            if( aShape.GetPolyShape().OutlineCount() > 0 )
            {
                const SHAPE_LINE_CHAIN& outline = aShape.GetPolyShape().COutline( 0 );

                for( int i = 0; i < outline.PointCount(); i++ )
                    points.push_back( outline.CPoint( i ) );
            }

            if( points.size() < 2 )
                break;

            bool isClosed = points.size() > 2 && points.front() == points.back();

            if( isClosed || aShape.IsSolidFill() )
            {
                if( points.size() > 1 && points.front() == points.back() )
                    points.pop_back();

                TEXT_RECORD record( RECORD_POLYGON );
                addOwner( record, aShape, aMode );
                addStrokeAndFill( record, aShape, true );
                addVertices( record, points );
                addRecord( record );
            }
            else if( points.size() == 2 )
            {
                TEXT_RECORD record( RECORD_LINE );
                addOwner( record, aShape, aMode );
                record.AddPoint( "Location.X", "Location.Y", points[0] );
                record.AddPoint( "Corner.X", "Corner.Y", points[1] );
                addStrokeAndFill( record, aShape, false );
                addLineStyle( record, aShape );
                addRecord( record );
            }
            else
            {
                TEXT_RECORD record( RECORD_POLYLINE );
                addOwner( record, aShape, aMode );
                addStrokeAndFill( record, aShape, false );
                addLineStyle( record, aShape );
                addVertices( record, points );
                addRecord( record );
            }

            break;
        }

        case SHAPE_T::BEZIER:
        {
            TEXT_RECORD record( RECORD_BEZIER );
            addOwner( record, aShape, aMode );
            addStrokeAndFill( record, aShape, false );
            addVertices( record, { aShape.GetStart(), aShape.GetBezierC1(), aShape.GetBezierC2(), aShape.GetEnd() } );
            addRecord( record );
            break;
        }

        default:
            // Anything else has no record written
            break;
        }
    }

    void addLineStyle( TEXT_RECORD& aRecord, const SCH_SHAPE& aShape ) const
    {
        int style = lineStyleIndex( aShape.GetStroke().GetLineStyle() );

        if( style )
        {
            aRecord.AddInt( "LineStyle", style );
            aRecord.AddInt( "LineStyleExt", style );
        }
    }

    void addVertices( TEXT_RECORD& aRecord, const std::vector<VECTOR2I>& aPoints ) const
    {
        aRecord.AddInt( "LocationCount", static_cast<int>( aPoints.size() ) );

        for( size_t i = 0; i < aPoints.size(); i++ )
        {
            std::string number = std::to_string( i + 1 );
            aRecord.AddPoint( "X" + number, "Y" + number, aPoints[i] );
        }
    }

    void addTexts()
    {
        for( const SCH_ITEM& item : m_symbol.GetDrawItems()[SCH_TEXT_T] )
        {
            const SCH_TEXT& text = static_cast<const SCH_TEXT&>( item );

            for( int mode : modesOf( text ) )
            {
                ALTIUM_TEXT_STYLE style = styleOf( text, m_fonts.DefaultFace() );

                TEXT_RECORD record( RECORD_LABEL );
                addOwner( record, text, mode );
                record.AddPoint( "Location.X", "Location.Y",
                                 anchorFor( SCH_IO_ALTIUM::TEXT_KIND::FREE_TEXT, text, style ) );

                if( altiumOrientation( text ) )
                    record.AddInt( "Orientation", altiumOrientation( text ) );

                if( altiumJustification( text ) )
                    record.AddInt( "Justification", altiumJustification( text ) );

                record.AddInt( "Color", colorToAltium( text.GetTextColor() ) );
                record.AddInt( "FontID", m_fonts.IdFor( style ) );
                record.AddString( "Text", text.GetText() );
                addRecord( record );
            }
        }
    }

    /**
     * The anchor to write so that the importer, which moves a text's anchor by the metrics of its face to where
     * Altium draws the glyphs, puts the text at its own position.
     */
    VECTOR2I anchorFor( SCH_IO_ALTIUM::TEXT_KIND aKind, const EDA_TEXT& aText, const ALTIUM_TEXT_STYLE& aStyle ) const
    {
        VECTOR2I offset;

        if( !aStyle.m_face.IsEmpty()
            && SCH_IO_ALTIUM::AltiumTextPosition(
                    aKind, VECTOR2I( 0, 0 ), aStyle.m_face, aStyle.m_cellHeight, aStyle.m_isBold, aStyle.m_isItalic,
                    static_cast<ASCH_LABEL_JUSTIFICATION>( altiumJustification( aText ) ),
                    static_cast<ASCH_RECORD_ORIENTATION>( altiumOrientation( aText ) ), offset ) )
        {
            return aText.GetTextPos() - offset;
        }

        return aText.GetTextPos();
    }

    void addFieldPlacement( TEXT_RECORD& aRecord, const SCH_FIELD& aField )
    {
        ALTIUM_TEXT_STYLE style = styleOf( aField, m_fonts.DefaultFace() );

        aRecord.AddInt( "IndexInSheet", -1 );
        aRecord.AddInt( "OwnerPartId", -1 );
        aRecord.AddPoint( "Location.X", "Location.Y",
                          anchorFor( SCH_IO_ALTIUM::TEXT_KIND::SYMBOL_FIELD, aField, style ) );
        aRecord.AddInt( "Color", colorToAltium( aField.GetTextColor() ) );
        aRecord.AddInt( "FontID", m_fonts.IdFor( style ) );
    }

    void addFieldStyle( TEXT_RECORD& aRecord, const SCH_FIELD& aField ) const
    {
        if( altiumOrientation( aField ) )
            aRecord.AddInt( "Orientation", altiumOrientation( aField ) );

        if( altiumJustification( aField ) )
            aRecord.AddInt( "Justification", altiumJustification( aField ) );
    }

    void addParameter( const wxString& aName, const SCH_FIELD& aField )
    {
        TEXT_RECORD record( RECORD_PARAMETER );
        addFieldPlacement( record, aField );
        record.AddBool( "IsHidden", !aField.IsVisible() );
        record.AddString( "Text", aField.GetText() );
        record.AddString( "Name", aName );
        addFieldStyle( record, aField );
        addRecord( record );
    }

    void addFields()
    {
        const SCH_FIELD& reference = m_symbol.GetReferenceField();

        TEXT_RECORD designator( RECORD_DESIGNATOR );
        addFieldPlacement( designator, reference );
        designator.AddString( "Text", reference.GetText() + wxS( "?" ) );
        designator.AddRaw( "Name", "Designator" );
        designator.AddRaw( "ReadOnlyState", "1" );
        addFieldStyle( designator, reference );
        addRecord( designator );

        addParameter( wxS( "Comment" ), m_symbol.GetValueField() );

        std::vector<SCH_FIELD*> fields;
        m_symbol.GetFields( fields );

        for( const SCH_FIELD* field : fields )
        {
            if( field->GetId() == FIELD_T::USER )
                addParameter( field->GetName(), *field );
            else if( field->GetId() == FIELD_T::DATASHEET && !field->GetText().IsEmpty() )
                addParameter( wxS( "Datasheet" ), *field );
        }

        wxString footprint = m_symbol.GetFootprintField().GetText();

        if( !footprint.IsEmpty() )
        {
            // Altium keeps a footprint as an implementation list owning an implementation of type PCBLIB
            int listIndex = static_cast<int>( m_recordCount );

            TEXT_RECORD list( RECORD_IMPLEMENTATION_LIST );
            addRecord( list );

            wxString libraryName;
            wxString modelName = footprint;

            if( int colon = footprint.Find( ':' ); colon != wxNOT_FOUND )
            {
                libraryName = footprint.Left( colon ) + wxS( ".PcbLib" );
                modelName = footprint.Mid( colon + 1 );
            }

            TEXT_RECORD implementation( RECORD_IMPLEMENTATION );
            implementation.AddInt( "OwnerIndex", listIndex );
            implementation.AddRaw( "Description", "" );
            implementation.AddBool( "UseComponentLibrary", true );
            implementation.AddString( "ModelName", modelName );
            implementation.AddRaw( "ModelType", "PCBLIB" );
            implementation.AddInt( "DatafileCount", 1 );
            implementation.AddString( "ModelDatafileEntity0", modelName );
            implementation.AddRaw( "ModelDatafileKind0", "PCBLIB" );
            implementation.AddString( "ModelDataFile0", libraryName );
            implementation.AddBool( "IsCurrent", true );
            addRecord( implementation );
        }
    }

    const LIB_SYMBOL& m_symbol;
    FONT_TABLE&       m_fonts;
    wxString          m_name;

    std::vector<uint8_t>              m_data;
    size_t                            m_recordCount = 0;
    int                               m_pinCount = 0;
    std::map<int, std::array<int, 3>> m_pinFractions;
};


/// The length of a name in the UTF-16 units a storage's name is limited in
size_t utf16Length( const wxString& aText )
{
    size_t units = 0;

    for( wxUniChar ch : aText )
        units += ch.GetValue() > 0xFFFF ? 2 : 1;

    return units;
}


/// The name Altium keys a symbol's storage by: 31 UTF-16 units at most and no slash
std::string sectionKeyOf( const wxString& aName )
{
    wxString key = aName;
    key.Replace( wxS( "/" ), wxS( "_" ) );

    while( utf16Length( key ) > 31 )
        key.RemoveLast();

    return key.empty() ? "_" : std::string( key.utf8_str() );
}

} // namespace


std::vector<uint8_t> ALTIUM_SCHLIB_WRITER::Serialize( const std::vector<const LIB_SYMBOL*>& aSymbols ) const
{
    FONT_TABLE fonts( m_options.m_fontFace );

    std::vector<std::unique_ptr<SYMBOL_WRITER>> writers;

    for( const LIB_SYMBOL* symbol : aSymbols )
    {
        writers.push_back( std::make_unique<SYMBOL_WRITER>( *symbol, fonts, symbol->GetName() ) );
        writers.back()->Build();
    }

    // Storage keys: the name where it fits, and a SectionKeys stream where it does not
    std::vector<std::string> keys;
    std::set<std::string>    usedKeys;
    bool                     needsSectionKeys = false;

    for( const LIB_SYMBOL* symbol : aSymbols )
    {
        std::string key = sectionKeyOf( symbol->GetName() );
        std::string base = key;

        for( int suffix = 2; usedKeys.count( wxString::FromUTF8( key.c_str() ).Upper().ToStdString() ); suffix++ )
        {
            std::string tail = "_" + std::to_string( suffix );
            wxString    head = wxString::FromUTF8( base.c_str() );

            while( utf16Length( head ) + tail.length() > 31 )
                head.RemoveLast();

            key = std::string( head.utf8_str() ) + tail;
        }

        usedKeys.insert( wxString::FromUTF8( key.c_str() ).Upper().ToStdString() );

        if( wxString::FromUTF8( key.c_str() ) != symbol->GetName() )
            needsSectionKeys = true;

        keys.push_back( key );
    }

    // The header: a font table and the components
    size_t recordTotal = 0;

    for( const std::unique_ptr<SYMBOL_WRITER>& writer : writers )
        recordTotal += writer->RecordCount();

    TEXT_RECORD header( 0 );
    header.AddRaw( "HEADER", "Protel for Windows - Schematic Library Editor Binary File Version 5.0" );
    header.AddInt( "Weight", static_cast<int>( recordTotal ) );
    header.AddInt( "MinorVersion", 9 );
    header.AddRaw( "UniqueID", uniqueIdFor( "library" + std::to_string( aSymbols.size() ) ) );
    header.AddInt( "FontIdCount", static_cast<int>( fonts.Fonts().size() ) );

    for( size_t i = 0; i < fonts.Fonts().size(); i++ )
    {
        std::string              number = std::to_string( i + 1 );
        const ALTIUM_TEXT_STYLE& font = fonts.Fonts()[i];

        header.AddCoordinate( "Size" + number, font.m_cellHeight );

        if( !font.m_face.IsEmpty() )
            header.AddString( "FontName" + number, font.m_face );

        header.AddBool( "Italic" + number, font.m_isItalic );
        header.AddBool( "Bold" + number, font.m_isBold );
    }

    header.AddRaw( "UseMBCS", "T" );
    header.AddRaw( "IsBOC", "T" );
    header.AddRaw( "SheetStyle", "9" );
    header.AddRaw( "BorderOn", "T" );
    header.AddRaw( "SheetNumberSpaceSize", "12" );
    header.AddRaw( "AreaColor", "16317695" );
    header.AddRaw( "SnapGridOn", "T" );
    header.AddRaw( "SnapGridSize", "10" );
    header.AddRaw( "VisibleGridOn", "T" );
    header.AddRaw( "VisibleGridSize", "10" );
    header.AddRaw( "CustomX", "18000" );
    header.AddRaw( "CustomY", "18000" );
    header.AddRaw( "UseCustomSheet", "T" );
    header.AddRaw( "ReferenceZonesOn", "T" );
    header.AddRaw( "Display_Unit", "0" );
    header.AddInt( "CompCount", static_cast<int>( aSymbols.size() ) );

    for( size_t i = 0; i < aSymbols.size(); i++ )
    {
        std::string number = std::to_string( i );

        header.AddString( "LibRef" + number, aSymbols[i]->GetName() );

        if( !aSymbols[i]->GetDescription().IsEmpty() )
            header.AddString( "CompDescr" + number, aSymbols[i]->GetDescription() );

        header.AddInt( "PartCount" + number, std::max( 1, aSymbols[i]->GetUnitCount() ) + 1 );
    }

    COMPOUND_FILE_WRITER file;

    try
    {
        file.AddStream( "FileHeader", header.ToBlock() );

        if( needsSectionKeys )
        {
            TEXT_RECORD sectionKeys( 0 );
            sectionKeys.AddInt( "KeyCount", static_cast<int>( aSymbols.size() ) );

            for( size_t i = 0; i < aSymbols.size(); i++ )
            {
                sectionKeys.AddString( "LibRef" + std::to_string( i ), aSymbols[i]->GetName() );
                sectionKeys.AddString( "SectionKey" + std::to_string( i ), wxString::FromUTF8( keys[i].c_str() ) );
            }

            file.AddStream( "SectionKeys", sectionKeys.ToBlock() );
        }

        for( size_t i = 0; i < aSymbols.size(); i++ )
        {
            file.AddStorage( keys[i] );
            file.AddStream( keys[i] + "/Data", writers[i]->Data() );

            std::vector<uint8_t> pinFractions = writers[i]->PinFractionStream();

            if( !pinFractions.empty() )
                file.AddStream( keys[i] + "/PinFrac", pinFractions );
        }

        TEXT_RECORD storage( 0 );
        storage.AddRaw( "HEADER", "Icon storage" );
        file.AddStream( "Storage", storage.ToBlock() );

        return file.ToBuffer();
    }
    catch( const std::invalid_argument& error )
    {
        THROW_IO_ERROR( error.what() );
    }

    return {};
}


void ALTIUM_SCHLIB_WRITER::Write( const wxString& aFilePath, const std::vector<const LIB_SYMBOL*>& aSymbols ) const
{
    std::vector<uint8_t> buffer = Serialize( aSymbols );

    FILE* output = wxFopen( aFilePath, wxS( "wb" ) );

    if( !output )
        THROW_IO_ERROR( wxString::Format( wxS( "Cannot write %s" ), aFilePath ) );

    size_t written = fwrite( buffer.data(), 1, buffer.size(), output );

    if( fclose( output ) != 0 || written != buffer.size() )
        THROW_IO_ERROR( wxString::Format( wxS( "Cannot write %s" ), aFilePath ) );
}
