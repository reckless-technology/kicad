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

#include <qa_utils/wx_utils/unit_test_utils.h>

#include <algorithm>
#include <vector>

#include <pcb_stack_draw_order.h>

namespace
{
const INTERACTION_PROFILE_ID altiumProfile = INTERACTION_PROFILE_ID::ALTIUM;
const INTERACTION_PROFILE_ID stockProfile = INTERACTION_PROFILE_ID::STOCK;

/// The position of a view layer in an order, or -1
int positionOf( const std::vector<int>& aOrder, int aViewLayer )
{
    const auto found = std::find( aOrder.begin(), aOrder.end(), aViewLayer );
    return found == aOrder.end() ? -1 : static_cast<int>( found - aOrder.begin() );
}
} // namespace


BOOST_AUTO_TEST_SUITE( PcbStackDrawOrder )


/// The layers every order ends with: Edge.Cuts and the margin, then the mechanical, comment, user and Eco layers
std::vector<PCB_LAYER_ID> userLayersTail()
{
    std::vector<PCB_LAYER_ID> tail = { Edge_Cuts, Margin, Dwgs_User, Cmts_User, Eco1_User, Eco2_User };

    for( int i = 0; i < 45; ++i )
        tail.push_back( static_cast<PCB_LAYER_ID>( User_1 + 2 * i ) );

    return tail;
}


std::vector<PCB_LAYER_ID> concatenated( std::vector<PCB_LAYER_ID> aFirst, const std::vector<PCB_LAYER_ID>& aSecond )
{
    aFirst.insert( aFirst.end(), aSecond.begin(), aSecond.end() );
    return aFirst;
}


BOOST_AUTO_TEST_CASE( TwoLayerFromAboveWithFrontCopperActive )
{
    const std::vector<PCB_LAYER_ID> head = { F_SilkS, B_SilkS, F_Cu,    B_Cu,    F_Paste, B_Paste, F_Mask,
                                             B_Mask,  F_Fab,   F_CrtYd, F_Adhes, B_Fab,   B_CrtYd, B_Adhes };

    BOOST_CHECK( StackLayersNearestFirst( 2, F_Cu, false ) == concatenated( head, userLayersTail() ) );
}


BOOST_AUTO_TEST_CASE( FourLayerFromAboveWithAnInnerLayerActive )
{
    const std::vector<PCB_LAYER_ID> head = { F_SilkS, B_SilkS, In1_Cu, F_Cu,    In2_Cu,  B_Cu,  F_Paste, B_Paste,
                                             F_Mask,  B_Mask,  F_Fab,  F_CrtYd, F_Adhes, B_Fab, B_CrtYd, B_Adhes };

    BOOST_CHECK( StackLayersNearestFirst( 4, In1_Cu, false ) == concatenated( head, userLayersTail() ) );
}


BOOST_AUTO_TEST_CASE( SixLayerFlippedWithBackCopperActive )
{
    // Flipped, the back side is the viewing side and the copper runs from the bottom up
    const std::vector<PCB_LAYER_ID> head = { B_SilkS, F_SilkS, B_Cu,    In4_Cu,  In3_Cu,  In2_Cu,
                                             In1_Cu,  F_Cu,    B_Paste, F_Paste, B_Mask,  F_Mask,
                                             B_Fab,   B_CrtYd, B_Adhes, F_Fab,   F_CrtYd, F_Adhes };

    BOOST_CHECK( StackLayersNearestFirst( 6, B_Cu, true ) == concatenated( head, userLayersTail() ) );
}


BOOST_AUTO_TEST_CASE( AnActiveSilkscreenStaysAmongTheOverlays )
{
    const std::vector<PCB_LAYER_ID> order = StackLayersNearestFirst( 4, B_SilkS, false );

    BOOST_CHECK_EQUAL( order[0], F_SilkS );
    BOOST_CHECK_EQUAL( order[1], B_SilkS );
    BOOST_CHECK_EQUAL( order[2], F_Cu );
}


BOOST_AUTO_TEST_CASE( AnActiveNonCopperLayerLeadsTheCopper )
{
    for( PCB_LAYER_ID active : { F_Mask, B_Paste, F_Fab, Edge_Cuts, Dwgs_User, User_3 } )
    {
        const std::vector<PCB_LAYER_ID> order = StackLayersNearestFirst( 4, active, false );

        BOOST_CHECK_EQUAL( order[2], active );
        BOOST_CHECK_EQUAL( order[3], F_Cu );
        BOOST_CHECK_EQUAL( std::count( order.begin(), order.end(), active ), 1 );
    }
}


BOOST_AUTO_TEST_CASE( FlippedRunsTheCopperBottomUpAndSwapsTheSides )
{
    for( int copperLayerCount : { 2, 4, 6 } )
    {
        const std::vector<PCB_LAYER_ID> above = StackLayersNearestFirst( copperLayerCount, UNDEFINED_LAYER, false );
        const std::vector<PCB_LAYER_ID> flipped = StackLayersNearestFirst( copperLayerCount, UNDEFINED_LAYER, true );

        BOOST_CHECK_EQUAL( above.size(), flipped.size() );
        BOOST_CHECK_EQUAL( above.size(), static_cast<size_t>( 12 + copperLayerCount + 51 ) );

        BOOST_CHECK_EQUAL( above[0], F_SilkS );
        BOOST_CHECK_EQUAL( flipped[0], B_SilkS );

        const std::vector<PCB_LAYER_ID> aboveCopper( above.begin() + 2, above.begin() + 2 + copperLayerCount );
        std::vector<PCB_LAYER_ID>       flippedCopper( flipped.begin() + 2, flipped.begin() + 2 + copperLayerCount );

        std::reverse( flippedCopper.begin(), flippedCopper.end() );
        BOOST_CHECK( aboveCopper == flippedCopper );
        BOOST_CHECK_EQUAL( aboveCopper.front(), F_Cu );
        BOOST_CHECK_EQUAL( aboveCopper.back(), B_Cu );

        // Paste, then mask, the viewing side first, come after the copper
        const size_t afterCopper = 2 + copperLayerCount;

        BOOST_CHECK_EQUAL( above[afterCopper], F_Paste );
        BOOST_CHECK_EQUAL( above[afterCopper + 2], F_Mask );
        BOOST_CHECK_EQUAL( flipped[afterCopper], B_Paste );
        BOOST_CHECK_EQUAL( flipped[afterCopper + 2], B_Mask );
    }
}


BOOST_AUTO_TEST_CASE( OverlaysDrawOverTheActiveCopperLayerAndMaskAndPasteUnderIt )
{
    for( int copperLayerCount : { 2, 4, 6 } )
    {
        for( bool isFlipped : { false, true } )
        {
            for( PCB_LAYER_ID active : { F_Cu, B_Cu, In1_Cu } )
            {
                if( active == In1_Cu && copperLayerCount == 2 )
                    continue;

                const std::vector<int> order =
                        StackDrawOrder( copperLayerCount, active, isFlipped, STACK_DRAW_ORDER_ON, altiumProfile );

                BOOST_TEST_CONTEXT( copperLayerCount << " layers, active " << active << ", flipped " << isFlipped )
                {
                    const int activePosition = positionOf( order, active );

                    for( PCB_LAYER_ID above : { F_SilkS, B_SilkS } )
                        BOOST_CHECK_LT( positionOf( order, above ), activePosition );

                    // The other copper, the paste, the mask and the documentation layers are behind it
                    for( PCB_LAYER_ID layer : { F_Cu, B_Cu, F_Paste, B_Paste, F_Mask, B_Mask, F_Fab, B_CrtYd } )
                    {
                        if( layer != active )
                            BOOST_CHECK_LT( activePosition, positionOf( order, layer ) );
                    }

                    // All the copper is over the paste and the mask
                    for( PCB_LAYER_ID copper : { F_Cu, B_Cu } )
                    {
                        BOOST_CHECK_LT( positionOf( order, copper ), positionOf( order, F_Paste ) );
                        BOOST_CHECK_LT( positionOf( order, copper ), positionOf( order, B_Mask ) );
                    }
                }
            }
        }
    }
}


BOOST_AUTO_TEST_CASE( TheActiveGroupLeadsTheCopper )
{
    for( PCB_LAYER_ID active : { F_Cu, In2_Cu, B_Cu } )
    {
        const std::vector<int> order = StackDrawOrder( 4, active, false, STACK_DRAW_ORDER_ON, altiumProfile );
        const std::vector<int> group = StackLayerGroup( active );
        const int              start = positionOf( order, group.front() );

        BOOST_REQUIRE_GE( start, 0 );
        BOOST_CHECK( std::equal( group.begin(), group.end(), order.begin() + start ) );

        // The two silkscreen layers, with a zone sub-layer each, come before it
        BOOST_CHECK_EQUAL( start, 4 );
    }
}


BOOST_AUTO_TEST_CASE( EveryLayerOfTheStackAppearsOnce )
{
    for( int copperLayerCount : { 2, 4, 6 } )
    {
        for( bool isFlipped : { false, true } )
        {
            const std::vector<int> order =
                    StackDrawOrder( copperLayerCount, F_Cu, isFlipped, STACK_DRAW_ORDER_ON, altiumProfile );

            size_t expectedSize = 0;

            for( PCB_LAYER_ID layer : StackLayersNearestFirst( copperLayerCount, F_Cu, isFlipped ) )
                expectedSize += StackLayerGroup( layer ).size();

            BOOST_CHECK_EQUAL( order.size(), expectedSize );

            std::vector<int> sorted = order;
            std::sort( sorted.begin(), sorted.end() );
            BOOST_CHECK( std::adjacent_find( sorted.begin(), sorted.end() ) == sorted.end() );
        }
    }
}


BOOST_AUTO_TEST_CASE( GroupsHoldEachLayersSublayers )
{
    const std::vector<int> technical = StackLayerGroup( F_SilkS );

    BOOST_CHECK( technical == ( std::vector<int>{ F_SilkS, ZONE_LAYER_FOR( F_SilkS ) } ) );

    const std::vector<int> inner = StackLayerGroup( In1_Cu );

    BOOST_CHECK_EQUAL( inner.size(), 7u );
    BOOST_CHECK( positionOf( inner, In1_Cu ) >= 0 );
    BOOST_CHECK( positionOf( inner, ZONE_LAYER_FOR( In1_Cu ) ) >= 0 );
    BOOST_CHECK( positionOf( inner, PAD_COPPER_LAYER_FOR( In1_Cu ) ) >= 0 );
    BOOST_CHECK( positionOf( inner, VIA_COPPER_LAYER_FOR( In1_Cu ) ) >= 0 );
    BOOST_CHECK( positionOf( inner, CLEARANCE_LAYER_FOR( In1_Cu ) ) >= 0 );

    // The outer layers carry their pad net names; the front point layer stays with the overlays
    BOOST_CHECK( positionOf( StackLayerGroup( F_Cu ), LAYER_PAD_FR_NETNAMES ) >= 0 );
    BOOST_CHECK( positionOf( StackLayerGroup( B_Cu ), LAYER_PAD_BK_NETNAMES ) >= 0 );
    BOOST_CHECK_EQUAL( positionOf( StackLayerGroup( F_Cu ), POINT_LAYER_FOR( F_Cu ) ), -1 );
}


BOOST_AUTO_TEST_CASE( StockProfileKeepsKiCadsOrder )
{
    // Following the profile, stock KiCad gets no order at all, so the canvas keeps its fixed table
    BOOST_CHECK( StackDrawOrder( 4, F_Cu, false, STACK_DRAW_ORDER_FOLLOW_PROFILE, stockProfile ).empty() );
    BOOST_CHECK( StackDrawOrder( 4, B_Cu, true, STACK_DRAW_ORDER_FOLLOW_PROFILE, stockProfile ).empty() );
    BOOST_CHECK( !StackDrawOrder( 4, F_Cu, false, STACK_DRAW_ORDER_FOLLOW_PROFILE, altiumProfile ).empty() );
}


BOOST_AUTO_TEST_CASE( SettingIsTriState )
{
    BOOST_CHECK( IsStackDrawOrderOn( STACK_DRAW_ORDER_FOLLOW_PROFILE, altiumProfile ) );
    BOOST_CHECK( !IsStackDrawOrderOn( STACK_DRAW_ORDER_FOLLOW_PROFILE, stockProfile ) );

    BOOST_CHECK( !IsStackDrawOrderOn( STACK_DRAW_ORDER_OFF, altiumProfile ) );
    BOOST_CHECK( !IsStackDrawOrderOn( STACK_DRAW_ORDER_OFF, stockProfile ) );

    BOOST_CHECK( IsStackDrawOrderOn( STACK_DRAW_ORDER_ON, altiumProfile ) );
    BOOST_CHECK( IsStackDrawOrderOn( STACK_DRAW_ORDER_ON, stockProfile ) );

    // A stored value that is none of the three follows the profile
    BOOST_CHECK( IsStackDrawOrderOn( 7, altiumProfile ) );
    BOOST_CHECK( !IsStackDrawOrderOn( 7, stockProfile ) );

    BOOST_CHECK( StackDrawOrder( 4, F_Cu, false, STACK_DRAW_ORDER_OFF, altiumProfile ).empty() );
    BOOST_CHECK( !StackDrawOrder( 4, F_Cu, false, STACK_DRAW_ORDER_ON, stockProfile ).empty() );
}


BOOST_AUTO_TEST_SUITE_END()
