/*
 * This program source code file is part of KiCad, a free EDA CAD application.
 *
 * Copyright The KiCad Developers, see AUTHORS.txt for contributors.
 *
 * This program is free software; you can redistribute it and/or modify it under the terms of the GNU General Public
 * License as published by the Free Software Foundation; either version 3 of the License, or (at your option) any later
 * version.
 *
 * This program is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied
 * warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU General Public License for more
 * details.
 *
 * You should have received a copy of the GNU General Public License along with this program.  If not, see
 * <http://www.gnu.org/licenses/>.
 */

#include <qa_utils/wx_utils/unit_test_utils.h>

#include <tools/pcb_move_modes.h>
#include <widgets/pcb_heads_up_model.h>

BOOST_AUTO_TEST_SUITE( PcbMoveModes )


BOOST_AUTO_TEST_CASE( NCyclesPadToPadThenBreaksThenHiddenAndRound )
{
    NET_LINE_CONNECT_MODE mode = NET_LINE_CONNECT_MODE::PAD_TO_PAD;

    mode = NextNetLineConnectMode( mode );
    BOOST_CHECK( mode == NET_LINE_CONNECT_MODE::BREAKS );

    mode = NextNetLineConnectMode( mode );
    BOOST_CHECK( mode == NET_LINE_CONNECT_MODE::HIDDEN );

    mode = NextNetLineConnectMode( mode );
    BOOST_CHECK( mode == NET_LINE_CONNECT_MODE::PAD_TO_PAD );

    BOOST_CHECK_EQUAL( NetLineConnectModeName( NET_LINE_CONNECT_MODE::PAD_TO_PAD ), wxS( "Pad To Pad" ) );
    BOOST_CHECK_EQUAL( NetLineConnectModeName( NET_LINE_CONNECT_MODE::BREAKS ), wxS( "Breaks" ) );
    BOOST_CHECK_EQUAL( NetLineConnectModeName( NET_LINE_CONNECT_MODE::HIDDEN ), wxS( "Hidden" ) );
}


BOOST_AUTO_TEST_CASE( PadToPadDrawsEachMovingPadToTheNearestStayingPadOfItsNet )
{
    // Net 1 has two staying pads, net 2 one, net 3 none; pad 0 of the part is on no net
    const std::map<int, std::vector<VECTOR2I>> staying = {
        { 1, { VECTOR2I( 1000, 0 ), VECTOR2I( 100, 0 ) } },
        { 2, { VECTOR2I( 0, 500 ) } },
    };
    const std::vector<MOVING_PAD_POINT> moving = {
        { 0, VECTOR2I( 0, 0 ) }, { 1, VECTOR2I( 0, 0 ) }, { 1, VECTOR2I( 900, 0 ) },
        { 2, VECTOR2I( 0, 0 ) }, { 3, VECTOR2I( 0, 0 ) },
    };

    const std::vector<NET_LINE> lines = PadToPadLines( moving, staying );

    BOOST_REQUIRE_EQUAL( lines.size(), 3u ); // the pads on no net and on a net nothing else is on have no line
    BOOST_CHECK( lines[0].m_to == VECTOR2I( 100, 0 ) );
    BOOST_CHECK( lines[1].m_from == VECTOR2I( 900, 0 ) );
    BOOST_CHECK( lines[1].m_to == VECTOR2I( 1000, 0 ) );
    BOOST_CHECK_EQUAL( lines[2].m_netCode, 2 );
    BOOST_CHECK( lines[2].m_to == VECTOR2I( 0, 500 ) );
}


BOOST_AUTO_TEST_CASE( ShiftTabWalksTheMovingPartsAndWrapsRound )
{
    BOOST_CHECK_EQUAL( NextMoveAnchorIndex( 0, -1 ), -1 );
    BOOST_CHECK_EQUAL( NextMoveAnchorIndex( 3, 0 ), 1 );
    BOOST_CHECK_EQUAL( NextMoveAnchorIndex( 3, 1 ), 2 );
    BOOST_CHECK_EQUAL( NextMoveAnchorIndex( 3, 2 ), 0 );
    BOOST_CHECK_EQUAL( NextMoveAnchorIndex( 1, 0 ), 0 );

    const std::vector<VECTOR2I> parts = { VECTOR2I( 0, 0 ), VECTOR2I( 1000, 0 ), VECTOR2I( 0, 2000 ) };

    BOOST_CHECK_EQUAL( NearestPointIndex( parts, VECTOR2I( 900, 100 ) ), 1 );
    BOOST_CHECK_EQUAL( NearestPointIndex( parts, VECTOR2I( 50, 1800 ) ), 2 );
    BOOST_CHECK_EQUAL( NearestPointIndex( {}, VECTOR2I( 0, 0 ) ), -1 );
}


BOOST_AUTO_TEST_CASE( TheMoveLinesNameTheNetLineMode )
{
    HEADS_UP_MOVE move;
    move.objectCount = 1;
    move.netLineMode = NET_LINE_CONNECT_MODE::BREAKS;

    const std::vector<wxString> lines = BuildHeadsUpMoveLines( move, EDA_UNITS::MM );

    BOOST_REQUIRE_EQUAL( lines.size(), 3u );
    BOOST_CHECK_EQUAL( lines[2], wxS( "Net Line Connect Mode: Breaks (Press N to change mode)" ) );
}


BOOST_AUTO_TEST_SUITE_END()
