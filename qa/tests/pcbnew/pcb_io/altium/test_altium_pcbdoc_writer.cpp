/*
 * This program source code file is part of KiCad, a free EDA CAD application.
 *
 * Copyright The KiCad Developers, see AUTHORS.txt for contributors.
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

/**
 * @file test_altium_pcbdoc_writer.cpp
 *
 * Boards written with ALTIUM_PCBDOC_WRITER and read back with PCB_IO_ALTIUM_DESIGNER.
 *
 * Each board is read, written, and read again, and the two reads are compared: the nets, which pad is on which net
 * (the connectivity), where each footprint sits, the tracks, arcs and vias with their nets, the copper layers and the
 * outline. Nothing here opens the file in Altium Designer: that the importer reads back what the writer wrote shows
 * the writer and the reader agree, not that Altium agrees with either.
 *
 * KICTIUM_PCBDOC_ROUNDTRIP_DIR names a directory of boards to run the same over; what is printed for it is counts,
 * never the name or content of a board.
 */

#include <pcbnew_utils/board_test_utils.h>
#include <qa_utils/wx_utils/unit_test_utils.h>

#include <pcbnew/pcb_io/altium/altium_pcbdoc_writer.h>
#include <pcbnew/pcb_io/altium/pcb_io_altium_designer.h>

#include <board.h>
#include <board_design_settings.h>
#include <footprint.h>
#include <geometry/shape_arc.h>
#include <geometry/shape_poly_set.h>
#include <ki_exception.h>
#include <layer_ids.h>
#include <lseq.h>
#include <netinfo.h>
#include <pad.h>
#include <pcb_field.h>
#include <pcb_shape.h>
#include <pcb_text.h>
#include <pcb_track.h>

#include <wx/dir.h>
#include <wx/filename.h>

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <iostream>
#include <map>
#include <memory>
#include <set>
#include <sstream>


namespace
{

/// Everything is compared to this many nanometers: the file keeps a tenth of a micro-inch, and the reader rounds to 10 nm
constexpr int LENGTH_TOLERANCE = 20;


/// What a comparison of two boards found, by kind, so a run over many boards reports counts and never names
struct BOARD_COMPARISON
{
    int                        m_boards = 0;
    int                        m_nets = 0;
    int                        m_footprints = 0;
    int                        m_pads = 0;
    int                        m_padNetPairs = 0;
    int                        m_tracks = 0;
    int                        m_arcs = 0;
    int                        m_vias = 0;
    int                        m_boardsWithEqualConnectivity = 0;
    int                        m_boardsWithNoDifference = 0;
    std::map<std::string, int> m_differences;

    void Differ( const std::string& aKind, int aCount = 1 ) { m_differences[aKind] += aCount; }

    int DifferenceCount() const
    {
        int count = 0;

        for( const auto& [kind, number] : m_differences )
            count += number;

        return count;
    }

    void Add( const BOARD_COMPARISON& aOther )
    {
        m_boards += aOther.m_boards;
        m_nets += aOther.m_nets;
        m_footprints += aOther.m_footprints;
        m_pads += aOther.m_pads;
        m_padNetPairs += aOther.m_padNetPairs;
        m_tracks += aOther.m_tracks;
        m_arcs += aOther.m_arcs;
        m_vias += aOther.m_vias;
        m_boardsWithEqualConnectivity += aOther.m_boardsWithEqualConnectivity;
        m_boardsWithNoDifference += aOther.m_boardsWithNoDifference;

        for( const auto& [kind, number] : aOther.m_differences )
            m_differences[kind] += number;
    }
};


/// A thing with a place in a bucket and numbers that must agree to within a tolerance
struct MEASURED
{
    std::string         m_bucket;
    std::vector<double> m_values;
};


/// How many of \a aBefore have no partner in \a aAfter, and how many of \a aAfter have none in \a aBefore
std::pair<int, int> unmatched( const std::vector<MEASURED>& aBefore, const std::vector<MEASURED>& aAfter,
                               double aTolerance )
{
    std::map<std::string, std::vector<const MEASURED*>> pool;

    for( const MEASURED& item : aAfter )
        pool[item.m_bucket].push_back( &item );

    int missing = 0;

    for( const MEASURED& item : aBefore )
    {
        std::vector<const MEASURED*>& candidates = pool[item.m_bucket];
        bool                          isFound = false;

        for( size_t i = 0; i < candidates.size() && !isFound; i++ )
        {
            const MEASURED& other = *candidates[i];
            bool            isSame = other.m_values.size() == item.m_values.size();

            for( size_t k = 0; isSame && k < item.m_values.size(); k++ )
                isSame = std::abs( item.m_values[k] - other.m_values[k] ) <= aTolerance;

            if( isSame )
            {
                candidates.erase( candidates.begin() + i );
                isFound = true;
            }
        }

        if( !isFound )
        {
            missing++;

            if( std::getenv( "KICTIUM_PCBDOC_DEBUG" ) )
            {
                std::cout << "      no partner: " << item.m_bucket;

                for( double value : item.m_values )
                    std::cout << " " << value;

                std::cout << std::endl;
            }
        }
    }

    int extra = 0;

    for( const auto& [bucket, rest] : pool )
    {
        extra += static_cast<int>( rest.size() );

        if( std::getenv( "KICTIUM_PCBDOC_DEBUG" ) )
        {
            for( const MEASURED* item : rest )
            {
                std::cout << "      extra: " << item->m_bucket;

                for( double value : item->m_values )
                    std::cout << " " << value;

                std::cout << std::endl;
            }
        }
    }

    return { missing, extra };
}


double normalizedDegrees( double aDegrees )
{
    double degrees = std::fmod( aDegrees, 360.0 );

    if( degrees < 0 )
        degrees += 360.0;

    // 359.9999 and 0 are the same direction
    return degrees > 359.9995 ? 0.0 : degrees;
}


/// Measure what the writer is meant to keep of a board
struct BOARD_FACTS
{
    std::set<std::string>    m_nets;
    std::vector<MEASURED>    m_footprints;
    std::vector<MEASURED>    m_pads;
    std::vector<MEASURED>    m_padNets; ///< reference, pad number and net, with no number to compare
    std::vector<MEASURED>    m_tracks;
    std::vector<MEASURED>    m_arcs;
    std::vector<MEASURED>    m_vias;
    std::vector<std::string> m_copperNames;
    int                      m_copperCount = 0;
    double                   m_outlineArea = 0;
    int                      m_outlineCount = 0;
    int                      m_holeCount = 0;
    BOX2I                    m_edges;
};


std::string netName( const BOARD_CONNECTED_ITEM& aItem )
{
    return std::string( aItem.GetNetname().utf8_str() );
}


BOARD_FACTS measure( BOARD& aBoard )
{
    BOARD_FACTS facts;

    // The reader puts a board in the middle of its page by its outline; a board is measured from its own outline,
    // whose corner does not depend on how thick the edge lines are drawn
    SHAPE_POLY_SET outlines;
    const bool     hasOutline = aBoard.GetBoardPolygonOutlines( outlines, false );

    facts.m_edges =
            hasOutline && outlines.OutlineCount() > 0 ? BOX2I( outlines.BBox() ) : aBoard.GetBoardEdgesBoundingBox();
    const VECTOR2I origin = facts.m_edges.GetOrigin();

    auto position = [&]( const VECTOR2I& aPoint ) -> std::pair<double, double>
    {
        return { static_cast<double>( aPoint.x - origin.x ), static_cast<double>( aPoint.y - origin.y ) };
    };

    for( const NETINFO_ITEM* net : aBoard.GetNetInfo() )
    {
        if( net->GetNetCode() > 0 )
            facts.m_nets.insert( std::string( net->GetNetname().utf8_str() ) );
    }

    facts.m_copperCount = aBoard.GetCopperLayerCount();

    for( PCB_LAYER_ID layer : LSET::AllCuMask( aBoard.GetCopperLayerCount() ).Seq() )
        facts.m_copperNames.push_back( std::string( aBoard.GetLayerName( layer ).utf8_str() ) );

    for( const FOOTPRINT* footprint : aBoard.Footprints() )
    {
        const std::string reference = std::string( footprint->GetReference().utf8_str() );
        auto [x, y] = position( footprint->GetPosition() );

        facts.m_footprints.push_back(
                { reference + "|" + std::string( footprint->GetFPID().GetUniStringLibItemName().utf8_str() ) + "|"
                          + ( footprint->GetLayer() == B_Cu ? "B" : "F" ),
                  { x, y, normalizedDegrees( footprint->GetOrientationDegrees() ) } } );

        for( const PAD* pad : footprint->Pads() )
        {
            auto [padX, padY] = position( pad->GetPosition() );

            // A pad that is only a hole connects nothing, whatever net a file gives it
            if( pad->GetAttribute() != PAD_ATTRIB::NPTH )
            {
                facts.m_padNets.push_back(
                        { reference + "|" + std::string( pad->GetNumber().utf8_str() ) + "|" + netName( *pad ), {} } );
            }

            facts.m_pads.push_back( { reference + "|" + std::string( pad->GetNumber().utf8_str() ) + "|"
                                              + netName( *pad ) + "|"
                                              + std::to_string( static_cast<int>( pad->GetAttribute() ) ),
                                      { padX, padY, static_cast<double>( pad->GetDrillSize().x ),
                                        static_cast<double>( pad->GetDrillSize().y ) } } );
        }
    }

    for( const PCB_TRACK* track : aBoard.Tracks() )
    {
        const std::string net = netName( *track );

        if( track->Type() == PCB_VIA_T )
        {
            const PCB_VIA* via = static_cast<const PCB_VIA*>( track );
            PCB_LAYER_ID   top = F_Cu;
            PCB_LAYER_ID   bottom = B_Cu;
            via->LayerPair( &top, &bottom );
            auto [x, y] = position( via->GetPosition() );

            facts.m_vias.push_back( { net + "|" + std::to_string( static_cast<int>( via->GetViaType() ) ) + "|"
                                              + std::to_string( top ) + "|" + std::to_string( bottom ),
                                      { x, y, static_cast<double>( via->GetWidth( PADSTACK::ALL_LAYERS ) ),
                                        static_cast<double>( via->GetDrillValue() ) } } );
        }
        else if( track->Type() == PCB_ARC_T )
        {
            const PCB_ARC* arc = static_cast<const PCB_ARC*>( track );
            auto [startX, startY] = position( arc->GetStart() );
            auto [endX, endY] = position( arc->GetEnd() );
            auto [midX, midY] = position( arc->GetMid() );

            // An arc is the same arc from either end
            if( std::make_pair( startX, startY ) > std::make_pair( endX, endY ) )
            {
                std::swap( startX, endX );
                std::swap( startY, endY );
            }

            facts.m_arcs.push_back(
                    { net + "|" + std::to_string( arc->GetLayer() ),
                      { startX, startY, endX, endY, midX, midY, static_cast<double>( arc->GetWidth() ) } } );
        }
        else
        {
            // A track of no length is no copper, and the reader drops it
            if( track->GetStart() == track->GetEnd() )
                continue;

            auto [startX, startY] = position( track->GetStart() );
            auto [endX, endY] = position( track->GetEnd() );

            if( std::make_pair( startX, startY ) > std::make_pair( endX, endY ) )
            {
                std::swap( startX, endX );
                std::swap( startY, endY );
            }

            facts.m_tracks.push_back( { net + "|" + std::to_string( track->GetLayer() ),
                                        { startX, startY, endX, endY, static_cast<double>( track->GetWidth() ) } } );
        }
    }

    if( hasOutline )
    {
        facts.m_outlineCount = outlines.OutlineCount();

        for( int i = 0; i < outlines.OutlineCount(); i++ )
        {
            facts.m_holeCount += outlines.HoleCount( i );
            facts.m_outlineArea += outlines.COutline( i ).Area();

            for( int hole = 0; hole < outlines.HoleCount( i ); hole++ )
                facts.m_outlineArea -= std::abs( outlines.CHole( i, hole ).Area() );
        }
    }

    return facts;
}


/// Compare two boards by what the writer is meant to keep
BOARD_COMPARISON compareBoards( BOARD& aBefore, BOARD& aAfter )
{
    BOARD_COMPARISON result;
    result.m_boards = 1;

    BOARD_FACTS before = measure( aBefore );
    BOARD_FACTS after = measure( aAfter );

    result.m_nets = static_cast<int>( before.m_nets.size() );
    result.m_footprints = static_cast<int>( before.m_footprints.size() );
    result.m_pads = static_cast<int>( before.m_pads.size() );
    result.m_padNetPairs = static_cast<int>( before.m_padNets.size() );
    result.m_tracks = static_cast<int>( before.m_tracks.size() );
    result.m_arcs = static_cast<int>( before.m_arcs.size() );
    result.m_vias = static_cast<int>( before.m_vias.size() );

    if( before.m_nets != after.m_nets )
        result.Differ( "net names" );

    // The connectivity: which pad of which footprint is on which net
    {
        auto [missing, extra] = unmatched( before.m_padNets, after.m_padNets, 0 );

        // What a board connects must all be written: a pad of the board that the file lost, or put on another net.
        // A pad the second read has and the first did not is the reader finding what it dropped the first time.
        if( missing == 0 )
            result.m_boardsWithEqualConnectivity = 1;

        result.Differ( "pad-to-net connectivity (pad lost or on another net)", missing );
        result.Differ( "pad-to-net connectivity (pad only in the second read)", extra );
    }

    if( before.m_copperCount != after.m_copperCount )
        result.Differ( "copper layer count" );

    if( before.m_copperNames != after.m_copperNames )
        result.Differ( "copper layer names" );

    {
        auto [missing, extra] = unmatched( before.m_footprints, after.m_footprints, LENGTH_TOLERANCE );
        result.Differ( "footprint reference, name, side, position or rotation", missing + extra );
    }

    {
        auto [missing, extra] = unmatched( before.m_pads, after.m_pads, LENGTH_TOLERANCE );
        result.Differ( "pad position, hole or type", missing + extra );
    }

    {
        auto [missing, extra] = unmatched( before.m_tracks, after.m_tracks, LENGTH_TOLERANCE );
        result.Differ( "track geometry, layer or net", missing + extra );
    }

    {
        auto [missing, extra] = unmatched( before.m_arcs, after.m_arcs, LENGTH_TOLERANCE );
        result.Differ( "arc geometry, layer or net", missing + extra );
    }

    {
        auto [missing, extra] = unmatched( before.m_vias, after.m_vias, LENGTH_TOLERANCE );
        result.Differ( "via position, size, span, type or net", missing + extra );
    }

    if( before.m_outlineCount != after.m_outlineCount || before.m_holeCount != after.m_holeCount )
        result.Differ( "outline count or cutout count" );

    // Arcs come back as the arcs they were; the area is checked to a part in a thousand
    if( std::abs( before.m_outlineArea - after.m_outlineArea ) > std::max( 1e9, 0.001 * before.m_outlineArea ) )
        result.Differ( "outline area" );

    if( std::abs( before.m_edges.GetWidth() - after.m_edges.GetWidth() ) > 2 * LENGTH_TOLERANCE
        || std::abs( before.m_edges.GetHeight() - after.m_edges.GetHeight() ) > 2 * LENGTH_TOLERANCE )
    {
        result.Differ( "outline size" );
    }

    // A difference of zero is not an entry
    for( auto it = result.m_differences.begin(); it != result.m_differences.end(); )
        it = it->second == 0 ? result.m_differences.erase( it ) : std::next( it );

    if( result.m_differences.empty() )
        result.m_boardsWithNoDifference = 1;

    return result;
}


wxFileName tempBoard( const wxString& aStem )
{
    return wxFileName( wxFileName::GetTempDir(), aStem + wxS( ".PcbDoc" ) );
}


/// Write \a aBoard, read it back and compare. \a aLosses gets what the writer left out.
BOARD_COMPARISON roundTripBoard( BOARD& aBoard, const wxString& aStem, std::map<wxString, int>* aLosses = nullptr,
                                 std::unique_ptr<BOARD>* aReadBack = nullptr )
{
    const wxFileName path = tempBoard( aStem );

    ALTIUM_PCBDOC_WRITER writer;
    writer.Write( path.GetFullPath(), aBoard );

    if( aLosses )
    {
        for( const auto& [reason, count] : writer.GetLosses() )
            ( *aLosses )[reason] += count;
    }

    PCB_IO_ALTIUM_DESIGNER plugin;
    std::unique_ptr<BOARD> back;

    try
    {
        back = plugin.LoadBoard( path.GetFullPath(), nullptr );
    }
    catch( ... )
    {
        wxRemoveFile( path.GetFullPath() );
        throw;
    }

    if( !std::getenv( "KICTIUM_PCBDOC_ROUNDTRIP_KEEP" ) )
        wxRemoveFile( path.GetFullPath() );

    BOARD_COMPARISON result = compareBoards( aBoard, *back );

    if( aReadBack )
        *aReadBack = std::move( back );

    return result;
}


void report( const std::string& aLabel, const BOARD_COMPARISON& aResult )
{
    std::cout << aLabel << ": " << aResult.m_boards << " boards, " << aResult.m_nets << " nets, "
              << aResult.m_footprints << " footprints, " << aResult.m_pads << " pads, " << aResult.m_tracks
              << " tracks, " << aResult.m_arcs << " arcs, " << aResult.m_vias << " vias; connectivity equal in "
              << aResult.m_boardsWithEqualConnectivity << " boards, no difference at all in "
              << aResult.m_boardsWithNoDifference << " boards, " << aResult.DifferenceCount() << " differences"
              << std::endl;

    for( const auto& [kind, count] : aResult.m_differences )
        std::cout << "    differs: " << kind << ": " << count << std::endl;
}


constexpr int MM = 1000000;


NETINFO_ITEM* addNet( BOARD& aBoard, const wxString& aName )
{
    NETINFO_ITEM* net = new NETINFO_ITEM( &aBoard, aName );
    aBoard.Add( net );
    return net;
}


PAD* addPad( FOOTPRINT& aFootprint, const wxString& aNumber, const VECTOR2I& aPosition, PAD_ATTRIB aAttribute,
             PAD_SHAPE aShape, const VECTOR2I& aSize, NETINFO_ITEM* aNet )
{
    PAD* pad = new PAD( &aFootprint );
    pad->SetNumber( aNumber );
    pad->SetPosition( aPosition );
    pad->SetAttribute( aAttribute );
    pad->SetShape( PADSTACK::ALL_LAYERS, aShape );
    pad->SetSize( PADSTACK::ALL_LAYERS, aSize );

    if( aAttribute == PAD_ATTRIB::PTH )
    {
        pad->SetLayerSet( PAD::PTHMask() );
        pad->SetDrillShape( PAD_DRILL_SHAPE::CIRCLE );
        pad->SetDrillSize( VECTOR2I( 800000, 800000 ) );
    }
    else
    {
        pad->SetLayerSet( PAD::SMDMask() );
    }

    pad->SetNet( aNet );
    aFootprint.Add( pad );
    return pad;
}


FOOTPRINT* addFootprint( BOARD& aBoard, const wxString& aReference, const wxString& aName, const VECTOR2I& aPosition )
{
    FOOTPRINT* footprint = new FOOTPRINT( &aBoard );
    footprint->SetFPID( LIB_ID( wxS( "Library" ), aName ) );
    footprint->SetReference( aReference );
    footprint->SetValue( wxS( "value" ) );
    footprint->SetPosition( aPosition );
    footprint->Reference().SetLayer( F_SilkS );
    footprint->Reference().SetPosition( aPosition + VECTOR2I( 0, -2 * MM ) );
    footprint->Value().SetLayer( F_Fab );
    footprint->Value().SetPosition( aPosition + VECTOR2I( 0, 2 * MM ) );
    aBoard.Add( footprint );
    return footprint;
}


/// A four-layer board with an outline of straight edges and a round corner, three footprints on both sides, tracks, arcs,
/// every kind of via and some free text
std::unique_ptr<BOARD> syntheticBoard()
{
    std::unique_ptr<BOARD> board = std::make_unique<BOARD>();
    board->SetCopperLayerCount( 4 );
    board->SetLayerName( F_Cu, wxS( "Signal Top" ) );
    board->SetLayerName( In1_Cu, wxS( "Ground" ) );
    board->SetLayerName( In2_Cu, wxS( "Power" ) );
    board->SetLayerName( B_Cu, wxS( "Signal Bottom" ) );

    NETINFO_ITEM* vcc = addNet( *board, wxS( "VCC" ) );
    NETINFO_ITEM* gnd = addNet( *board, wxS( "GND" ) );
    NETINFO_ITEM* signal = addNet( *board, wxS( "/sheet/SIGNAL" ) );

    // The outline: 40 x 30 mm, the upper right corner rounded with a 5 mm radius
    auto edge = [&]( SHAPE_T aShape, const VECTOR2I& aStart, const VECTOR2I& aEnd )
    {
        PCB_SHAPE* shape = new PCB_SHAPE( board.get(), aShape );
        shape->SetLayer( Edge_Cuts );
        shape->SetStart( aStart );
        shape->SetEnd( aEnd );
        shape->SetWidth( 100000 );
        board->Add( shape );
        return shape;
    };

    edge( SHAPE_T::SEGMENT, VECTOR2I( 0, 0 ), VECTOR2I( 35 * MM, 0 ) );
    edge( SHAPE_T::SEGMENT, VECTOR2I( 40 * MM, 5 * MM ), VECTOR2I( 40 * MM, 30 * MM ) );
    edge( SHAPE_T::SEGMENT, VECTOR2I( 40 * MM, 30 * MM ), VECTOR2I( 0, 30 * MM ) );
    edge( SHAPE_T::SEGMENT, VECTOR2I( 0, 30 * MM ), VECTOR2I( 0, 0 ) );

    {
        PCB_SHAPE* arc = new PCB_SHAPE( board.get(), SHAPE_T::ARC );
        arc->SetLayer( Edge_Cuts );
        arc->SetArcGeometry( VECTOR2I( 35 * MM, 0 ), VECTOR2I( 35 * MM + 3535534, 5 * MM - 3535534 ),
                             VECTOR2I( 40 * MM, 5 * MM ) );
        arc->SetWidth( 100000 );
        board->Add( arc );
    }

    // A round cutout inside the board
    {
        PCB_SHAPE* circle = new PCB_SHAPE( board.get(), SHAPE_T::CIRCLE );
        circle->SetLayer( Edge_Cuts );
        circle->SetCenter( VECTOR2I( 30 * MM, 20 * MM ) );
        circle->SetEnd( VECTOR2I( 32 * MM, 20 * MM ) );
        circle->SetWidth( 100000 );
        board->Add( circle );
    }

    // Two small parts on top, one turned, and a connector's pins turned on the bottom
    FOOTPRINT* resistor = addFootprint( *board, wxS( "R1" ), wxS( "R_0603" ), VECTOR2I( 8 * MM, 8 * MM ) );
    addPad( *resistor, wxS( "1" ), VECTOR2I( 7 * MM, 8 * MM ), PAD_ATTRIB::SMD, PAD_SHAPE::ROUNDRECT,
            VECTOR2I( 900000, 1000000 ), vcc );
    addPad( *resistor, wxS( "2" ), VECTOR2I( 9 * MM, 8 * MM ), PAD_ATTRIB::SMD, PAD_SHAPE::ROUNDRECT,
            VECTOR2I( 900000, 1000000 ), signal );

    FOOTPRINT* capacitor = addFootprint( *board, wxS( "C7" ), wxS( "C_0402" ), VECTOR2I( 20 * MM, 12 * MM ) );
    addPad( *capacitor, wxS( "1" ), VECTOR2I( 19500000, 12 * MM ), PAD_ATTRIB::SMD, PAD_SHAPE::RECTANGLE,
            VECTOR2I( 600000, 700000 ), signal );
    addPad( *capacitor, wxS( "2" ), VECTOR2I( 20500000, 12 * MM ), PAD_ATTRIB::SMD, PAD_SHAPE::RECTANGLE,
            VECTOR2I( 600000, 700000 ), gnd );
    capacitor->SetOrientationDegrees( 90 );

    FOOTPRINT* header = addFootprint( *board, wxS( "J1" ), wxS( "PinHeader_1x03" ), VECTOR2I( 6 * MM, 22 * MM ) );
    addPad( *header, wxS( "1" ), VECTOR2I( 6 * MM, 22 * MM ), PAD_ATTRIB::PTH, PAD_SHAPE::RECTANGLE,
            VECTOR2I( 1600000, 1600000 ), vcc );
    addPad( *header, wxS( "2" ), VECTOR2I( 6 * MM, 24540000 ), PAD_ATTRIB::PTH, PAD_SHAPE::CIRCLE,
            VECTOR2I( 1600000, 1600000 ), signal );
    addPad( *header, wxS( "3" ), VECTOR2I( 6 * MM, 27080000 ), PAD_ATTRIB::PTH, PAD_SHAPE::OVAL,
            VECTOR2I( 1600000, 2000000 ), gnd );
    header->Flip( header->GetPosition(), FLIP_DIRECTION::TOP_BOTTOM );
    header->SetOrientationDegrees( 270 );

    // A line of silkscreen and some free text
    {
        PCB_SHAPE* line = new PCB_SHAPE( resistor, SHAPE_T::SEGMENT );
        line->SetLayer( F_SilkS );
        line->SetStart( VECTOR2I( 6 * MM, 7 * MM ) );
        line->SetEnd( VECTOR2I( 10 * MM, 7 * MM ) );
        line->SetWidth( 150000 );
        resistor->Add( line );

        PCB_TEXT* text = new PCB_TEXT( board.get() );
        text->SetLayer( F_SilkS );
        text->SetText( wxS( "REV A" ) );
        text->SetPosition( VECTOR2I( 25 * MM, 4 * MM ) );
        text->SetTextSize( VECTOR2I( 1 * MM, 1 * MM ) );
        board->Add( text );
    }

    // Tracks on three layers and an arc
    auto track = [&]( const VECTOR2I& aStart, const VECTOR2I& aEnd, PCB_LAYER_ID aLayer, NETINFO_ITEM* aNet )
    {
        PCB_TRACK* segment = new PCB_TRACK( board.get() );
        segment->SetStart( aStart );
        segment->SetEnd( aEnd );
        segment->SetWidth( 200000 );
        segment->SetLayer( aLayer );
        segment->SetNet( aNet );
        board->Add( segment );
    };

    track( VECTOR2I( 9 * MM, 8 * MM ), VECTOR2I( 15 * MM, 8 * MM ), F_Cu, signal );
    track( VECTOR2I( 15 * MM, 8 * MM ), VECTOR2I( 19500000, 12 * MM ), F_Cu, signal );
    track( VECTOR2I( 7 * MM, 8 * MM ), VECTOR2I( 7 * MM, 14 * MM ), In2_Cu, vcc );
    track( VECTOR2I( 20 * MM, 14 * MM ), VECTOR2I( 20 * MM, 25 * MM ), B_Cu, gnd );

    {
        PCB_ARC* arc = new PCB_ARC( board.get() );
        arc->SetStart( VECTOR2I( 20 * MM, 25 * MM ) );
        arc->SetMid( VECTOR2I( 22 * MM, 27 * MM ) );
        arc->SetEnd( VECTOR2I( 24 * MM, 25 * MM ) );
        arc->SetWidth( 200000 );
        arc->SetLayer( B_Cu );
        arc->SetNet( gnd );
        board->Add( arc );
    }

    // Through, blind and buried vias
    auto via =
            [&]( const VECTOR2I& aPosition, VIATYPE aType, PCB_LAYER_ID aTop, PCB_LAYER_ID aBottom, NETINFO_ITEM* aNet )
    {
        PCB_VIA* item = new PCB_VIA( board.get() );
        item->SetPosition( aPosition );
        item->SetViaType( aType );
        item->SetLayerPair( aTop, aBottom );
        item->SetWidth( PADSTACK::ALL_LAYERS, 600000 );
        item->SetDrill( 300000 );
        item->SetNet( aNet );
        board->Add( item );
    };

    via( VECTOR2I( 15 * MM, 15 * MM ), VIATYPE::THROUGH, F_Cu, B_Cu, gnd );
    via( VECTOR2I( 16 * MM, 15 * MM ), VIATYPE::BLIND, F_Cu, In1_Cu, signal );
    via( VECTOR2I( 17 * MM, 15 * MM ), VIATYPE::BURIED, In1_Cu, In2_Cu, vcc );
    via( VECTOR2I( 18 * MM, 15 * MM ), VIATYPE::BLIND, In2_Cu, B_Cu, gnd );

    return board;
}


/// Every .PcbDoc below \a aDirectory
std::vector<wxString> boardsIn( const wxString& aDirectory )
{
    wxArrayString files;
    wxDir::GetAllFiles( aDirectory, &files, wxS( "*.PcbDoc" ), wxDIR_FILES | wxDIR_DIRS );
    files.Sort();

    std::vector<wxString> result;

    for( const wxString& file : files )
    {
        // GetAllFiles matches in any case; the compound file formats of the other products end differently
        if( wxFileName( file ).GetExt().CmpNoCase( wxS( "PcbDoc" ) ) == 0 )
            result.push_back( file );
    }

    return result;
}


/// Read, write and read again each board; \a aVerbose says which kinds of difference each had
BOARD_COMPARISON roundTripBoards( const std::vector<wxString>& aFiles, std::map<wxString, int>& aLosses,
                                  int& aUnreadable, int& aUnwritable, bool aIsVerbose, bool aNameThem )
{
    BOARD_COMPARISON total;
    int              index = 0;

    for( const wxString& file : aFiles )
    {
        index++;
        PCB_IO_ALTIUM_DESIGNER plugin;
        std::unique_ptr<BOARD> board;

        try
        {
            board = plugin.LoadBoard( file, nullptr );
        }
        catch( ... )
        {
            aUnreadable++;
            continue;
        }

        try
        {
            BOARD_COMPARISON result = roundTripBoard( *board, wxS( "kictium_pcbdoc_data" ), &aLosses );

            if( aIsVerbose && result.DifferenceCount() > 0 )
            {
                std::cout << ( aNameThem ? std::string( wxFileName( file ).GetName().utf8_str() )
                                         : "board " + std::to_string( index ) )
                          << ": " << result.DifferenceCount() << " differences" << std::endl;

                for( const auto& [kind, count] : result.m_differences )
                    std::cout << "    " << kind << ": " << count << std::endl;
            }

            total.Add( result );
        }
        catch( ... )
        {
            aUnwritable++;
        }
    }

    return total;
}

} // namespace


BOOST_AUTO_TEST_SUITE( AltiumPcbDocWriter )


/// Every board of the test data: read, write, read again
BOOST_AUTO_TEST_CASE( BoardsInTheTestData )
{
    const wxString directory = wxString::FromUTF8( KI_TEST::GetPcbnewTestDataDir() + "plugins" );

    std::vector<wxString>   files = boardsIn( directory );
    std::map<wxString, int> losses;
    int                     unreadable = 0;
    int                     unwritable = 0;

    BOARD_COMPARISON total = roundTripBoards( files, losses, unreadable, unwritable, true, true );

    std::cout << files.size() << " boards found, " << unreadable << " not read, " << unwritable << " not written"
              << std::endl;
    report( "test data", total );

    for( const auto& [reason, count] : losses )
        std::cout << "    left out: " << reason << ": " << count << std::endl;

    BOOST_CHECK_GT( total.m_boards, 0 );
    BOOST_CHECK_EQUAL( unwritable, 0 );

    // What the board connects is the point of a board: every board keeps it
    BOOST_CHECK_EQUAL( total.m_boardsWithEqualConnectivity, total.m_boards );
    BOOST_CHECK_EQUAL( total.m_differences["net names"], 0 );
    BOOST_CHECK_EQUAL( total.m_differences["pad-to-net connectivity (pad lost or on another net)"], 0 );
    BOOST_CHECK_EQUAL( total.m_differences["copper layer count"], 0 );
}


/// A board made here: layers, an outline with an arc and a cutout, footprints on both sides, copper of every kind
BOOST_AUTO_TEST_CASE( SyntheticBoard )
{
    std::unique_ptr<BOARD>  board = syntheticBoard();
    std::map<wxString, int> losses;
    std::unique_ptr<BOARD>  back;

    BOARD_COMPARISON result = roundTripBoard( *board, wxS( "kictium_pcbdoc_synthetic" ), &losses, &back );
    report( "synthetic board", result );

    for( const auto& [reason, count] : losses )
        std::cout << "    left out: " << reason << ": " << count << std::endl;

    BOOST_CHECK_EQUAL( result.DifferenceCount(), 0 );
    BOOST_CHECK_EQUAL( back->GetCopperLayerCount(), 4 );
    BOOST_CHECK_EQUAL( back->Footprints().size(), 3u );
    BOOST_CHECK_EQUAL( result.m_vias, 4 );

    // The second pass is a fixed point: what the reader makes of a written board writes the same board again
    BOARD_COMPARISON again = roundTripBoard( *back, wxS( "kictium_pcbdoc_synthetic_again" ) );
    BOOST_CHECK_EQUAL( again.DifferenceCount(), 0 );
}


/// Boards in a directory named by KICTIUM_PCBDOC_ROUNDTRIP_DIR, reported as counts
BOOST_AUTO_TEST_CASE( BoardsInADirectory )
{
    const char* directory = std::getenv( "KICTIUM_PCBDOC_ROUNDTRIP_DIR" );

    if( !directory )
        return;

    std::vector<wxString>   files = boardsIn( wxString::FromUTF8( directory ) );
    std::map<wxString, int> losses;
    int                     unreadable = 0;
    int                     unwritable = 0;

    BOARD_COMPARISON total = roundTripBoards( files, losses, unreadable, unwritable,
                                              std::getenv( "KICTIUM_PCBDOC_VERBOSE" ) != nullptr, false );

    std::cout << "directory run: " << files.size() << " boards found, " << unreadable << " not read, " << unwritable
              << " not written" << std::endl;
    report( "total", total );

    for( const auto& [reason, count] : losses )
        std::cout << "    left out: " << reason << ": " << count << std::endl;

    BOOST_CHECK_EQUAL( unwritable, 0 );
}


BOOST_AUTO_TEST_SUITE_END()
