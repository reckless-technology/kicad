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
    // Altium's shipped Layer Drawing Order (Preferences > PCB Editor > Display, Altium 21.7.2, read 2026-11-28), nearest
    // first: Multi Layer, Top Overlay, Bottom Overlay, Connect Layer, Current Layer, Signal Layers, Top Paste, Bottom
    // Paste, Top Solder Mask, Bottom Solder Mask, Internal Plane Layers, Drill Guide, Keep Out Layer, Mechanical Layers,
    // Drill Drawing, Visible Grids. KiCad's always-on-top layers cover Multi Layer and Connect Layer.
    const PCB_LAYER_ID viewSilk = aIsFlipped ? B_SilkS : F_SilkS;
    const PCB_LAYER_ID otherSilk = aIsFlipped ? F_SilkS : B_SilkS;

    std::vector<PCB_LAYER_ID> copper;

    for( PCB_LAYER_ID layer : LSET::AllCuMask( std::max( aCopperLayerCount, 2 ) ).CuStack() )
        copper.push_back( layer );

    if( aIsFlipped )
        std::reverse( copper.begin(), copper.end() );

    std::vector<PCB_LAYER_ID> rest = { aIsFlipped ? B_Paste : F_Paste,
                                       aIsFlipped ? F_Paste : B_Paste,
                                       aIsFlipped ? B_Mask : F_Mask,
                                       aIsFlipped ? F_Mask : B_Mask,
                                       aIsFlipped ? B_Fab : F_Fab,
                                       aIsFlipped ? B_CrtYd : F_CrtYd,
                                       aIsFlipped ? B_Adhes : F_Adhes,
                                       aIsFlipped ? F_Fab : B_Fab,
                                       aIsFlipped ? F_CrtYd : B_CrtYd,
                                       aIsFlipped ? F_Adhes : B_Adhes,
                                       Edge_Cuts,
                                       Margin,
                                       Dwgs_User,
                                       Cmts_User,
                                       Eco1_User,
                                       Eco2_User };

    for( int i = 0; i < 45; ++i )
        rest.push_back( static_cast<PCB_LAYER_ID>( User_1 + 2 * i ) );

    std::vector<PCB_LAYER_ID> stack = { viewSilk, otherSilk };

    // The current layer goes above the signal layers, whatever it is, except that the overlays stay above it
    const bool isActiveInStack = aActiveLayer != viewSilk && aActiveLayer != otherSilk
                                 && ( std::find( copper.begin(), copper.end(), aActiveLayer ) != copper.end()
                                      || std::find( rest.begin(), rest.end(), aActiveLayer ) != rest.end() );

    if( isActiveInStack )
        stack.push_back( aActiveLayer );

    for( PCB_LAYER_ID layer : copper )
    {
        if( layer != aActiveLayer )
            stack.push_back( layer );
    }

    for( PCB_LAYER_ID layer : rest )
    {
        if( layer != aActiveLayer )
            stack.push_back( layer );
    }

    return stack;
}


std::vector<int> StackLayerGroup( PCB_LAYER_ID aLayer )
{
    if( !IsCopperLayer( aLayer ) )
    {
        // The user layers, Edge.Cuts and the margin carry a point sub-layer as well
        const bool isUserLayer = aLayer == Edge_Cuts || aLayer == Margin || aLayer == Dwgs_User || aLayer == Cmts_User
                                 || aLayer == Eco1_User || aLayer == Eco2_User || aLayer >= User_1;

        if( isUserLayer )
            return { aLayer, ZONE_LAYER_FOR( aLayer ), POINT_LAYER_FOR( aLayer ) };

        return { aLayer, ZONE_LAYER_FOR( aLayer ) };
    }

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
