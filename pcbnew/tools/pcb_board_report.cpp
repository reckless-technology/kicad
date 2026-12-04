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

#include "pcb_board_report.h"

#include <algorithm>
#include <map>
#include <optional>
#include <tuple>

#include <wx/intl.h>

#include <board.h>
#include <board_design_settings.h>
#include <footprint.h>
#include <geometry/shape_poly_set.h>
#include <layer_ids.h>
#include <pad.h>
#include <pcb_track.h>
#include <zone.h>

#include "pcb_measure_model.h"


const std::vector<BOARD_REPORT_ITEM>& AllBoardReportItems()
{
    static const std::vector<BOARD_REPORT_ITEM> items = { BOARD_REPORT_ITEM::BOARD_SPECIFICATIONS,
                                                          BOARD_REPORT_ITEM::LAYER_INFORMATION,
                                                          BOARD_REPORT_ITEM::LAYER_PAIRS,
                                                          BOARD_REPORT_ITEM::COPPER_AREA,
                                                          BOARD_REPORT_ITEM::HOLE_AND_SLOT_SIZES,
                                                          BOARD_REPORT_ITEM::ANNULAR_RINGS,
                                                          BOARD_REPORT_ITEM::MASK_AND_PASTE_EXPANSIONS };

    return items;
}


wxString BoardReportItemName( BOARD_REPORT_ITEM aItem )
{
    switch( aItem )
    {
    case BOARD_REPORT_ITEM::BOARD_SPECIFICATIONS: return _( "Board Specifications" );
    case BOARD_REPORT_ITEM::LAYER_INFORMATION: return _( "Layer Information" );
    case BOARD_REPORT_ITEM::LAYER_PAIRS: return _( "Layer Pair" );
    case BOARD_REPORT_ITEM::COPPER_AREA: return _( "Copper Area" );
    case BOARD_REPORT_ITEM::HOLE_AND_SLOT_SIZES: return _( "Hole and Slot Sizes" );
    case BOARD_REPORT_ITEM::ANNULAR_RINGS: return _( "Annular Rings" );
    case BOARD_REPORT_ITEM::MASK_AND_PASTE_EXPANSIONS: return _( "Pad Mask and Paste Expansions" );
    }

    return wxEmptyString;
}


namespace
{
/// The items the report is about: the whole board's, or the selection's
struct REPORT_ITEMS
{
    std::vector<const FOOTPRINT*> footprints;
    std::vector<const PAD*>       pads;
    std::vector<const PCB_VIA*>   vias;
    std::vector<const PCB_TRACK*> tracks; ///< straight and arc tracks, vias not included
    std::vector<const ZONE*>      zones;
};


REPORT_ITEMS gatherItems( const BOARD& aBoard, const BOARD_REPORT_OPTIONS& aOptions )
{
    REPORT_ITEMS items;

    auto isIncluded = [&]( const BOARD_ITEM* aItem )
    {
        if( !aOptions.isSelectedOnly )
            return true;

        if( aOptions.selection.count( aItem ) )
            return true;

        const BOARD_ITEM* parent = aItem->GetParentFootprint();

        return parent && aOptions.selection.count( parent );
    };

    for( const FOOTPRINT* footprint : aBoard.Footprints() )
    {
        if( isIncluded( footprint ) )
            items.footprints.push_back( footprint );

        for( const PAD* pad : footprint->Pads() )
        {
            if( isIncluded( pad ) )
                items.pads.push_back( pad );
        }
    }

    for( const PCB_TRACK* track : aBoard.Tracks() )
    {
        if( !isIncluded( track ) )
            continue;

        if( track->Type() == PCB_VIA_T )
            items.vias.push_back( static_cast<const PCB_VIA*>( track ) );
        else
            items.tracks.push_back( track );
    }

    for( const ZONE* zone : aBoard.Zones() )
    {
        if( isIncluded( zone ) )
            items.zones.push_back( zone );
    }

    return items;
}


wxString length( double aValue, EDA_UNITS aUnits )
{
    return FormatMeasureValue( aValue, aUnits );
}


wxString squareMillimeters( double aSquareIu )
{
    return wxString::FromCDouble( aSquareIu / ( pcbIUScale.IU_PER_MM * pcbIUScale.IU_PER_MM ), 3 ) + wxS( " mm2" );
}


void addSection( wxString& aReport, BOARD_REPORT_ITEM aItem, const std::vector<wxString>& aLines )
{
    if( !aReport.IsEmpty() )
        aReport += wxS( "\n" );

    aReport += BoardReportItemName( aItem ) + wxS( "\n" )
               + wxString( wxS( '-' ), BoardReportItemName( aItem ).length() ) + wxS( "\n" );

    for( const wxString& line : aLines )
        aReport += line + wxS( "\n" );
}


std::vector<wxString> specifications( const BOARD& aBoard, const BOARD_REPORT_OPTIONS& aOptions,
                                      const REPORT_ITEMS& aItems )
{
    std::vector<wxString> lines;

    BOX2I box;
    bool  isBoxStarted = false;

    auto extend = [&]( const BOX2I& aBox )
    {
        if( isBoxStarted )
            box.Merge( aBox );
        else
            box = aBox;

        isBoxStarted = true;
    };

    if( aOptions.isSelectedOnly )
    {
        for( const BOARD_ITEM* item : aOptions.selection )
            extend( item->GetBoundingBox() );
    }
    else
    {
        extend( aBoard.GetBoardEdgesBoundingBox() );
    }

    if( isBoxStarted )
    {
        lines.push_back( wxString::Format( _( "Size: %s x %s" ), length( box.GetWidth(), aOptions.units ),
                                           length( box.GetHeight(), aOptions.units ) ) );
    }

    if( !aOptions.isSelectedOnly )
    {
        lines.push_back( wxString::Format( _( "Thickness: %s" ),
                                           length( aBoard.GetDesignSettings().GetBoardThickness(), aOptions.units ) ) );
        lines.push_back( wxString::Format( _( "Copper layers: %d" ), aBoard.GetCopperLayerCount() ) );
        lines.push_back( wxString::Format( _( "Nets: %u" ), aBoard.GetNetCount() ) );
    }

    int topComponents = 0;

    for( const FOOTPRINT* footprint : aItems.footprints )
        topComponents += footprint->GetLayer() == F_Cu ? 1 : 0;

    lines.push_back( wxString::Format( _( "Components: %d (%d top, %d bottom)" ),
                                       static_cast<int>( aItems.footprints.size() ), topComponents,
                                       static_cast<int>( aItems.footprints.size() ) - topComponents ) );
    lines.push_back( wxString::Format( _( "Pads: %d" ), static_cast<int>( aItems.pads.size() ) ) );
    lines.push_back( wxString::Format( _( "Vias: %d" ), static_cast<int>( aItems.vias.size() ) ) );
    lines.push_back( wxString::Format( _( "Tracks: %d" ), static_cast<int>( aItems.tracks.size() ) ) );
    lines.push_back( wxString::Format( _( "Zones: %d" ), static_cast<int>( aItems.zones.size() ) ) );

    return lines;
}


std::vector<wxString> layerInformation( const BOARD& aBoard )
{
    std::vector<wxString> lines;

    for( PCB_LAYER_ID layer : aBoard.GetEnabledLayers().UIOrder() )
    {
        lines.push_back( wxString::Format( wxS( "%s (%s)" ), aBoard.GetLayerName( layer ),
                                           IsCopperLayer( layer ) ? _( "copper" ) : _( "technical" ) ) );
    }

    return lines;
}


std::vector<wxString> layerPairs( const BOARD& aBoard, const REPORT_ITEMS& aItems )
{
    std::map<std::pair<int, int>, int> spans;

    for( const PCB_VIA* via : aItems.vias )
        spans[{ static_cast<int>( via->TopLayer() ), static_cast<int>( via->BottomLayer() ) }]++;

    std::vector<wxString> lines;

    for( const auto& [span, count] : spans )
    {
        lines.push_back( wxString::Format( _( "%s - %s: %d vias" ),
                                           aBoard.GetLayerName( static_cast<PCB_LAYER_ID>( span.first ) ),
                                           aBoard.GetLayerName( static_cast<PCB_LAYER_ID>( span.second ) ), count ) );
    }

    if( lines.empty() )
        lines.push_back( _( "No vias" ) );

    return lines;
}


std::vector<wxString> copperArea( const BOARD& aBoard, const BOARD_REPORT_OPTIONS& aOptions,
                                  const REPORT_ITEMS& aItems )
{
    std::vector<wxString> lines;

    double outlineArea = 0.0;

    if( !aOptions.isSelectedOnly )
    {
        SHAPE_POLY_SET outline;

        if( const_cast<BOARD&>( aBoard ).GetBoardPolygonOutlines( outline, false ) )
            outlineArea = outline.Area();
    }

    constexpr int maximumError = 5000; // nm

    for( PCB_LAYER_ID layer : aBoard.GetEnabledLayers().CuStack() )
    {
        SHAPE_POLY_SET copper;

        for( const PAD* pad : aItems.pads )
        {
            if( pad->IsOnLayer( layer ) )
                pad->TransformShapeToPolygon( copper, layer, 0, maximumError, ERROR_INSIDE );
        }

        for( const PCB_VIA* via : aItems.vias )
        {
            if( via->IsOnLayer( layer ) )
                via->TransformShapeToPolygon( copper, layer, 0, maximumError, ERROR_INSIDE );
        }

        for( const PCB_TRACK* track : aItems.tracks )
        {
            if( track->IsOnLayer( layer ) )
                track->TransformShapeToPolygon( copper, layer, 0, maximumError, ERROR_INSIDE );
        }

        for( const ZONE* zone : aItems.zones )
        {
            if( zone->IsOnLayer( layer ) && zone->IsFilled() && !zone->GetIsRuleArea() )
                copper.Append( *zone->GetFilledPolysList( layer ) );
        }

        copper.Simplify();

        wxString line =
                wxString::Format( wxS( "%s: %s" ), aBoard.GetLayerName( layer ), squareMillimeters( copper.Area() ) );

        if( outlineArea > 0.0 )
            line += wxString::Format( wxS( " (%s%%)" ),
                                      wxString::FromCDouble( 100.0 * copper.Area() / outlineArea, 1 ) );

        lines.push_back( line );
    }

    return lines;
}


std::vector<wxString> holeSizes( const BOARD_REPORT_OPTIONS& aOptions, const REPORT_ITEMS& aItems )
{
    // kind, shape, width, height, in the order a person reads them
    std::map<std::tuple<wxString, wxString, int, int>, int> holes;

    for( const PAD* pad : aItems.pads )
    {
        if( !pad->HasHole() )
            continue;

        const VECTOR2I drill = pad->GetDrillSize();
        const bool     isSlot = drill.x != drill.y;
        const wxString kind = pad->GetAttribute() == PAD_ATTRIB::NPTH ? _( "Non-plated pad" ) : _( "Plated pad" );

        holes[{ kind, isSlot ? _( "slot" ) : _( "round" ), drill.x, drill.y }]++;
    }

    for( const PCB_VIA* via : aItems.vias )
        holes[{ _( "Via" ), _( "round" ), via->GetDrillValue(), via->GetDrillValue() }]++;

    std::vector<wxString> lines;

    for( const auto& [description, count] : holes )
    {
        const auto& [kind, shape, width, height] = description;

        wxString size = length( width, aOptions.units );

        if( width != height )
            size += wxS( " x " ) + length( height, aOptions.units );

        lines.push_back( wxString::Format( _( "%s, %s, %s: %d" ), kind, shape, size, count ) );
    }

    if( lines.empty() )
        lines.push_back( _( "No holes" ) );

    return lines;
}


std::vector<wxString> annularRings( const BOARD& aBoard, const BOARD_REPORT_OPTIONS& aOptions,
                                    const REPORT_ITEMS& aItems )
{
    std::vector<wxString> lines;

    auto summarize = [&]( const wxString& aKind, const std::vector<int>& aRings, std::optional<int> aMinimumAllowed )
    {
        if( aRings.empty() )
            return;

        const int smallest = *std::min_element( aRings.begin(), aRings.end() );
        const int largest = *std::max_element( aRings.begin(), aRings.end() );

        wxString line =
                wxString::Format( _( "%s: %d, smallest %s, largest %s" ), aKind, static_cast<int>( aRings.size() ),
                                  length( smallest, aOptions.units ), length( largest, aOptions.units ) );

        if( aMinimumAllowed )
        {
            const int tooSmall = static_cast<int>( std::count_if( aRings.begin(), aRings.end(),
                                                                  [&]( int aRing )
                                                                  {
                                                                      return aRing < *aMinimumAllowed;
                                                                  } ) );

            line += wxString::Format( _( ", %d below the %s minimum" ), tooSmall,
                                      length( *aMinimumAllowed, aOptions.units ) );
        }

        lines.push_back( line );
    };

    std::vector<int> viaRings;

    for( const PCB_VIA* via : aItems.vias )
        viaRings.push_back( ( via->GetWidth( via->TopLayer() ) - via->GetDrillValue() ) / 2 );

    summarize( _( "Vias" ), viaRings, aBoard.GetDesignSettings().m_ViasMinAnnularWidth );

    std::vector<int> padRings;

    for( const PAD* pad : aItems.pads )
    {
        if( !pad->HasHole() || pad->GetAttribute() != PAD_ATTRIB::PTH )
            continue;

        const VECTOR2I size = pad->GetSize( PADSTACK::ALL_LAYERS );
        const VECTOR2I drill = pad->GetDrillSize();

        padRings.push_back( std::min( size.x - drill.x, size.y - drill.y ) / 2 );
    }

    summarize( _( "Plated pads" ), padRings, std::nullopt );

    if( lines.empty() )
        lines.push_back( _( "No plated holes" ) );

    return lines;
}


std::vector<wxString> maskAndPasteExpansions( const BOARD& aBoard, const BOARD_REPORT_OPTIONS& aOptions,
                                              const REPORT_ITEMS& aItems )
{
    const BOARD_DESIGN_SETTINGS& settings = aBoard.GetDesignSettings();

    int maskOverrides = 0;
    int pasteOverrides = 0;
    int pasteRatioOverrides = 0;

    for( const PAD* pad : aItems.pads )
    {
        maskOverrides += pad->GetLocalSolderMaskMargin().has_value() ? 1 : 0;
        pasteOverrides += pad->GetLocalSolderPasteMargin().has_value() ? 1 : 0;
        pasteRatioOverrides += pad->GetLocalSolderPasteMarginRatio().has_value() ? 1 : 0;
    }

    return { wxString::Format( _( "Solder mask expansion (design rule): %s" ),
                               length( settings.m_SolderMaskExpansion, aOptions.units ) ),
             wxString::Format( _( "Solder paste expansion (design rule): %s" ),
                               length( settings.m_SolderPasteMargin, aOptions.units ) ),
             wxString::Format( _( "Solder paste ratio (design rule): %s%%" ),
                               wxString::FromCDouble( settings.m_SolderPasteMarginRatio * 100.0, 1 ) ),
             wxString::Format( _( "Pads with their own mask expansion: %d of %d" ), maskOverrides,
                               static_cast<int>( aItems.pads.size() ) ),
             wxString::Format( _( "Pads with their own paste expansion: %d" ), pasteOverrides ),
             wxString::Format( _( "Pads with their own paste ratio: %d" ), pasteRatioOverrides ) };
}
} // namespace


wxString BuildBoardReport( const BOARD& aBoard, const BOARD_REPORT_OPTIONS& aOptions )
{
    const REPORT_ITEMS items = gatherItems( aBoard, aOptions );

    wxString report = aOptions.isSelectedOnly ? _( "Board Report (selected objects only)\n" ) : _( "Board Report\n" );

    for( BOARD_REPORT_ITEM item : AllBoardReportItems() )
    {
        if( !aOptions.items.count( item ) )
            continue;

        switch( item )
        {
        case BOARD_REPORT_ITEM::BOARD_SPECIFICATIONS:
            addSection( report, item, specifications( aBoard, aOptions, items ) );
            break;
        case BOARD_REPORT_ITEM::LAYER_INFORMATION: addSection( report, item, layerInformation( aBoard ) ); break;
        case BOARD_REPORT_ITEM::LAYER_PAIRS: addSection( report, item, layerPairs( aBoard, items ) ); break;
        case BOARD_REPORT_ITEM::COPPER_AREA: addSection( report, item, copperArea( aBoard, aOptions, items ) ); break;
        case BOARD_REPORT_ITEM::HOLE_AND_SLOT_SIZES: addSection( report, item, holeSizes( aOptions, items ) ); break;
        case BOARD_REPORT_ITEM::ANNULAR_RINGS:
            addSection( report, item, annularRings( aBoard, aOptions, items ) );
            break;
        case BOARD_REPORT_ITEM::MASK_AND_PASTE_EXPANSIONS:
            addSection( report, item, maskAndPasteExpansions( aBoard, aOptions, items ) );
            break;
        }
    }

    return report;
}
