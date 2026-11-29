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

#include "pcb_stack_draw_order.h"

#include <algorithm>

#include <lseq.h>
#include <lset.h>


bool IsStackDrawOrderOn( int aSetting, INTERACTION_PROFILE_ID aProfile )
{
    if( aSetting == STACK_DRAW_ORDER_OFF )
        return false;

    if( aSetting == STACK_DRAW_ORDER_ON )
        return true;

    return aProfile == INTERACTION_PROFILE_ID::ALTIUM;
}


std::vector<PCB_LAYER_ID> StackLayersNearestFirst( int aCopperLayerCount, PCB_LAYER_ID aActiveLayer, bool aIsFlipped )
{
    // Altium, observed 2026-11-28: the overlays draw over everything, then the solder mask (with the paste), then the
    // current copper layer, then the other copper layers in stack order from the viewing side. What is left (fabrication,
    // courtyard, adhesive) goes below the copper, the viewing side's first.
    const bool isFlippedView = aIsFlipped;

    const PCB_LAYER_ID viewSilk = isFlippedView ? B_SilkS : F_SilkS;
    const PCB_LAYER_ID otherSilk = isFlippedView ? F_SilkS : B_SilkS;
    const PCB_LAYER_ID viewMask = isFlippedView ? B_Mask : F_Mask;
    const PCB_LAYER_ID otherMask = isFlippedView ? F_Mask : B_Mask;
    const PCB_LAYER_ID viewPaste = isFlippedView ? B_Paste : F_Paste;
    const PCB_LAYER_ID otherPaste = isFlippedView ? F_Paste : B_Paste;

    std::vector<PCB_LAYER_ID> stack = { viewSilk, otherSilk, viewMask, otherMask, viewPaste, otherPaste };

    std::vector<PCB_LAYER_ID> copper;

    for( PCB_LAYER_ID layer : LSET::AllCuMask( std::max( aCopperLayerCount, 2 ) ).CuStack() )
        copper.push_back( layer );

    if( aIsFlipped )
        std::reverse( copper.begin(), copper.end() );

    if( IsCopperLayer( aActiveLayer ) && std::find( copper.begin(), copper.end(), aActiveLayer ) != copper.end() )
        stack.push_back( aActiveLayer );

    for( PCB_LAYER_ID layer : copper )
    {
        if( layer != aActiveLayer )
            stack.push_back( layer );
    }

    const PCB_LAYER_ID viewLayers[] = { isFlippedView ? B_Fab : F_Fab, isFlippedView ? B_CrtYd : F_CrtYd,
                                        isFlippedView ? B_Adhes : F_Adhes };
    const PCB_LAYER_ID otherLayers[] = { isFlippedView ? F_Fab : B_Fab, isFlippedView ? F_CrtYd : B_CrtYd,
                                         isFlippedView ? F_Adhes : B_Adhes };

    stack.insert( stack.end(), std::begin( viewLayers ), std::end( viewLayers ) );
    stack.insert( stack.end(), std::begin( otherLayers ), std::end( otherLayers ) );

    return stack;
}


std::vector<int> StackLayerGroup( PCB_LAYER_ID aLayer )
{
    if( !IsCopperLayer( aLayer ) )
        return { aLayer, ZONE_LAYER_FOR( aLayer ) };

    std::vector<int> group;

    // The outer layers' pad net names draw just above them
    if( aLayer == F_Cu )
        group.push_back( LAYER_PAD_FR_NETNAMES );
    else if( aLayer == B_Cu )
        group.push_back( LAYER_PAD_BK_NETNAMES );

    group.push_back( NETNAMES_LAYER_INDEX( aLayer ) );
    group.push_back( PAD_COPPER_LAYER_FOR( aLayer ) );
    group.push_back( VIA_COPPER_LAYER_FOR( aLayer ) );
    group.push_back( CLEARANCE_LAYER_FOR( aLayer ) );

    // The front copper's point layer is drawn with the overlays, where KiCad keeps it
    if( aLayer != F_Cu )
        group.push_back( POINT_LAYER_FOR( aLayer ) );

    group.push_back( aLayer );
    group.push_back( ZONE_LAYER_FOR( aLayer ) );
    return group;
}


std::vector<int> StackDrawOrder( int aCopperLayerCount, PCB_LAYER_ID aActiveLayer, bool aIsFlipped, int aSetting,
                                 INTERACTION_PROFILE_ID aProfile )
{
    if( !IsStackDrawOrderOn( aSetting, aProfile ) )
        return {};

    std::vector<int> order;

    for( PCB_LAYER_ID layer : StackLayersNearestFirst( aCopperLayerCount, aActiveLayer, aIsFlipped ) )
    {
        for( int viewLayer : StackLayerGroup( layer ) )
            order.push_back( viewLayer );
    }

    return order;
}
