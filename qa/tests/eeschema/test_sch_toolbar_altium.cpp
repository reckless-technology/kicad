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

#include <boost/test/unit_test.hpp>

#include <interaction_profile.h>
#include <tool/actions.h>
#include <tool/ui/toolbar_configuration.h>
#include <toolbars_sch_editor.h>
#include <tools/sch_actions.h>

#include <interaction/sch_toolbar_altium.h>

#include "../common/toolbar_checks.h"

// The schematic editor's drawing toolbar under each interaction profile (interaction-profile note, 5.11).

namespace
{
TOOLBAR_CONFIGURATION drawingToolbar()
{
    SCH_EDIT_TOOLBAR_SETTINGS settings;

    return settings.DefaultToolbarConfig( TOOLBAR_LOC::RIGHT ).value();
}
} // namespace


BOOST_AUTO_TEST_SUITE( SchAltiumToolbar )

BOOST_AUTO_TEST_CASE( TheAltiumDrawingToolbarFollowsTheActiveBar )
{
    const std::vector<std::string> expected = {
        ACTIONS::showSelectionFilter.GetName(), // Selection Filter
        "Move",
        "Select",
        "Align",
        "|",
        SCH_ACTIONS::placeSymbol.GetName(), // Part
        "Nets",
        SCH_ACTIONS::placePower.GetName(), // Power ports
        "Sheet symbols",
        "Connectors",
        "Directives",
        "Text objects",
        // The drawing tools
        SCH_ACTIONS::drawLines.GetName(),
        "Arc",
        "Circle",
        SCH_ACTIONS::drawRectangle.GetName(),
        SCH_ACTIONS::drawPolygon.GetName(),
        SCH_ACTIONS::drawBezier.GetName(),
        SCH_ACTIONS::placeImage.GetName(),
        ACTIONS::deleteTool.GetName(),
    };

    std::vector<std::string> buttons = TOOLBAR_CHECKS::Buttons( drawingToolbar() );

    BOOST_CHECK_EQUAL_COLLECTIONS( buttons.begin(), buttons.end(), expected.begin(), expected.end() );
}


BOOST_AUTO_TEST_CASE( TheNetsGroupOpensWithTheWire )
{
    TOOLBAR_CONFIGURATION config = drawingToolbar();
    bool                  isFound = false;

    for( const TOOLBAR_ITEM& item : config.GetToolbarItems() )
    {
        if( item.m_Type == TOOLBAR_ITEM_TYPE::TB_GROUP && item.m_GroupName == wxS( "Nets" ) )
        {
            isFound = true;
            BOOST_CHECK_EQUAL( item.m_GroupItems.front().m_ActionName, SCH_ACTIONS::drawWire.GetName() );
        }
    }

    BOOST_CHECK( isFound );
}


BOOST_AUTO_TEST_CASE( EveryButtonHasAnIcon )
{
    TOOLBAR_CHECKS::CheckToolbarActions( drawingToolbar() );
}


BOOST_AUTO_TEST_CASE( NoGroupHasFewerThanTwoActions )
{
    TOOLBAR_CHECKS::CheckNoSmallGroups( drawingToolbar() );
}


BOOST_AUTO_TEST_CASE( ASavedToolbarWinsOverTheProfileDefault )
{
    SCH_EDIT_TOOLBAR_SETTINGS settings;

    TOOLBAR_CONFIGURATION custom;
    custom.AppendAction( SCH_ACTIONS::drawWire );
    settings.SetStoredToolbarConfig( TOOLBAR_LOC::RIGHT, custom );

    BOOST_CHECK( TOOLBAR_CHECKS::Tokens( settings.GetToolbarConfig( TOOLBAR_LOC::RIGHT ).value() )
                 == TOOLBAR_CHECKS::Tokens( custom ) );

    // Asked for the default, it is the profile's
    BOOST_CHECK( TOOLBAR_CHECKS::Tokens( settings.GetToolbarConfig( TOOLBAR_LOC::RIGHT, false ).value() )
                 == TOOLBAR_CHECKS::Tokens( SchAltiumDrawingToolbar() ) );
}

BOOST_AUTO_TEST_SUITE_END()
