/*
 * This program source code file is part of KiCad, a free EDA CAD application.
 *
 * Copyright The KiCad Developers, see AUTHORS.txt for contributors.
 *
 * This program is free software: you can redistribute it and/or modify it
 * under the terms of the GNU General Public License as published by the
 * Free Software Foundation, either version 3 of the License, or (at your
 * option) any later version.
 *
 * This program is distributed in the hope that it will be useful, but
 * WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
 * General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program.  If not, see <https://www.gnu.org/licenses/>.
 */

/**
 * @file test_in_place_editing.cpp
 * The decisions behind editing schematic text in place (design note, 5.9, step 11) that are plain functions: the
 * setting that follows the profile, and the slow second click that starts the edit.
 */

#include <boost/test/unit_test.hpp>

#include <interaction_profile.h>

namespace
{
const INTERACTION_PROFILE_ID STOCK = INTERACTION_PROFILE_ID::STOCK;
const INTERACTION_PROFILE_ID ALTIUM = INTERACTION_PROFILE_ID::ALTIUM;

constexpr int    DOUBLE_CLICK_MILLISECONDS = 400;
constexpr double DRAG_THRESHOLD_PIXELS = 4.0;


bool isSlowClick( int aMillisecondsSinceLastClick, double aMotionPixels = 0.0,
                  CLICK_SELECTION_STATE aState = CLICK_SELECTION_STATE::ONLY_SELECTED )
{
    return INTERACTION_PROFILE::IsSlowSecondClick( aMillisecondsSinceLastClick, DOUBLE_CLICK_MILLISECONDS,
                                                   aMotionPixels, DRAG_THRESHOLD_PIXELS, aState );
}
} // namespace


BOOST_AUTO_TEST_SUITE( InPlaceEditing )


BOOST_AUTO_TEST_CASE( TheSettingFollowsTheProfileAtMinusOneAndIsTheUsersOtherwise )
{
    // -1 follows the profile: on in the Altium-style one, off in stock
    BOOST_CHECK( INTERACTION_PROFILE::IsInPlaceEditingEnabled( -1, ALTIUM ) );
    BOOST_CHECK( !INTERACTION_PROFILE::IsInPlaceEditingEnabled( -1, STOCK ) );

    // 0 and 1 are the user's, in either profile
    BOOST_CHECK( !INTERACTION_PROFILE::IsInPlaceEditingEnabled( 0, ALTIUM ) );
    BOOST_CHECK( !INTERACTION_PROFILE::IsInPlaceEditingEnabled( 0, STOCK ) );
    BOOST_CHECK( INTERACTION_PROFILE::IsInPlaceEditingEnabled( 1, ALTIUM ) );
    BOOST_CHECK( INTERACTION_PROFILE::IsInPlaceEditingEnabled( 1, STOCK ) );

    // A value that is none of the three follows the profile
    BOOST_CHECK( INTERACTION_PROFILE::IsInPlaceEditingEnabled( 7, ALTIUM ) );
    BOOST_CHECK( !INTERACTION_PROFILE::IsInPlaceEditingEnabled( 7, STOCK ) );
    BOOST_CHECK( INTERACTION_PROFILE::IsInPlaceEditingEnabled( -5, ALTIUM ) );
    BOOST_CHECK( !INTERACTION_PROFILE::IsInPlaceEditingEnabled( -5, STOCK ) );
}


BOOST_AUTO_TEST_CASE( ASlowSecondClickIsAfterTheDoubleClickTimeAndWithinTheLimit )
{
    // A click that would be a double-click is not one, and neither is the one at the double-click time itself
    BOOST_CHECK( !isSlowClick( 0 ) );
    BOOST_CHECK( !isSlowClick( 150 ) );
    BOOST_CHECK( !isSlowClick( DOUBLE_CLICK_MILLISECONDS ) );

    BOOST_CHECK( isSlowClick( DOUBLE_CLICK_MILLISECONDS + 1 ) );
    BOOST_CHECK( isSlowClick( 2000 ) );
    BOOST_CHECK( isSlowClick( INTERACTION_PROFILE::SLOW_CLICK_LIMIT_MILLISECONDS ) );

    // Too long a pause is a new click, not a second one
    BOOST_CHECK( !isSlowClick( INTERACTION_PROFILE::SLOW_CLICK_LIMIT_MILLISECONDS + 1 ) );
    BOOST_CHECK( !isSlowClick( 60000 ) );
}


BOOST_AUTO_TEST_CASE( ASlowSecondClickNeedsAClickBefore )
{
    BOOST_CHECK( !isSlowClick( -1 ) );
}


BOOST_AUTO_TEST_CASE( ASlowSecondClickAllowsMotionUpToTheDragThreshold )
{
    BOOST_CHECK( isSlowClick( 2000, 0.0 ) );
    BOOST_CHECK( isSlowClick( 2000, DRAG_THRESHOLD_PIXELS ) );
    BOOST_CHECK( !isSlowClick( 2000, DRAG_THRESHOLD_PIXELS + 0.5 ) );
    BOOST_CHECK( !isSlowClick( 2000, 80.0 ) );
}


BOOST_AUTO_TEST_CASE( ASlowSecondClickIsOnTheOnlySelectedItem )
{
    BOOST_CHECK( !isSlowClick( 2000, 0.0, CLICK_SELECTION_STATE::NOT_SELECTED ) );
    BOOST_CHECK( !isSlowClick( 2000, 0.0, CLICK_SELECTION_STATE::SELECTED_WITH_OTHERS ) );
    BOOST_CHECK( isSlowClick( 2000, 0.0, CLICK_SELECTION_STATE::ONLY_SELECTED ) );
}

BOOST_AUTO_TEST_SUITE_END()
