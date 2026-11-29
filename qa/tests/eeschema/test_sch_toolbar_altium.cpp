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
/// Sets the profile for the test and puts the previous one back
class PROFILE_SCOPE
{
public:
    explicit PROFILE_SCOPE( INTERACTION_PROFILE_ID aProfile ) :
            m_previous( INTERACTION_PROFILE::Active() )
    {
        INTERACTION_PROFILE::SetActive( aProfile );
    }

    ~PROFILE_SCOPE() { INTERACTION_PROFILE::SetActive( m_previous ); }

private:
    INTERACTION_PROFILE_ID m_previous;
};


TOOLBAR_CONFIGURATION drawingToolbar( INTERACTION_PROFILE_ID aProfile )
{
    PROFILE_SCOPE             scope( aProfile );
    SCH_EDIT_TOOLBAR_SETTINGS settings;

    return settings.DefaultToolbarConfig( TOOLBAR_LOC::RIGHT ).value();
}


/// KiCad's own drawing toolbar, as a token list (see TOOLBAR_CHECKS::Tokens), kept here as it was when step 12 began
std::vector<std::string> stockTokens()
{
    std::vector<std::string> tokens;

    auto group = [&]( const char* aName, std::initializer_list<const TOOL_ACTION*> aActions )
    {
        tokens.push_back( std::string( "[" ) + aName );

        for( const TOOL_ACTION* action : aActions )
            tokens.push_back( action->GetName() );

        tokens.push_back( "]" );
    };

    auto one = [&]( const TOOL_ACTION& aAction )
    {
        tokens.push_back( aAction.GetName() );
    };

    group( "Selection modes", { &ACTIONS::selectSetRect, &ACTIONS::selectSetLasso } );
    one( SCH_ACTIONS::highlightNetTool );
    tokens.push_back( "|" );
    one( SCH_ACTIONS::placeSymbol );
    one( SCH_ACTIONS::placePower );
    one( SCH_ACTIONS::drawWire );
    one( SCH_ACTIONS::drawBus );
    one( SCH_ACTIONS::placeBusWireEntry );
    one( SCH_ACTIONS::placeNoConnect );
    one( SCH_ACTIONS::placeJunction );
    group( "Labels", { &SCH_ACTIONS::placeLabel, &SCH_ACTIONS::placeClassLabel, &SCH_ACTIONS::placeGlobalLabel,
                       &SCH_ACTIONS::placeHierLabel } );
    one( SCH_ACTIONS::drawRuleArea );
    one( SCH_ACTIONS::drawSheet );
    one( SCH_ACTIONS::placeSheetPin );
    one( SCH_ACTIONS::syncAllSheetsPins );
    tokens.push_back( "|" );
    group( "Text objects", { &SCH_ACTIONS::placeSchematicText, &SCH_ACTIONS::drawTextBox } );
    one( SCH_ACTIONS::drawTable );
    one( SCH_ACTIONS::drawRectangle );
    group( "Circle", { &SCH_ACTIONS::drawCircle, &SCH_ACTIONS::drawEllipse } );
    group( "Arc", { &SCH_ACTIONS::drawArcCenter, &SCH_ACTIONS::drawArcStartEndMid, &SCH_ACTIONS::drawArcStartEndCenter,
                    &SCH_ACTIONS::drawArcTangent, &SCH_ACTIONS::drawArcStartDirEnd, &SCH_ACTIONS::drawEllipseArc } );
    one( SCH_ACTIONS::drawBezier );
    one( SCH_ACTIONS::drawPolygon );
    one( SCH_ACTIONS::drawLines );
    one( SCH_ACTIONS::placeImage );
    one( ACTIONS::deleteTool );

    return tokens;
}
} // namespace


BOOST_AUTO_TEST_SUITE( SchAltiumToolbar )

BOOST_AUTO_TEST_CASE( TheStockDrawingToolbarIsUnchanged )
{
    // Same order, same groups: the stock profile does not see step 12
    std::vector<std::string> actual = TOOLBAR_CHECKS::Tokens( drawingToolbar( INTERACTION_PROFILE_ID::STOCK ) );
    std::vector<std::string> expected = stockTokens();

    BOOST_CHECK_EQUAL_COLLECTIONS( actual.begin(), actual.end(), expected.begin(), expected.end() );
}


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

    std::vector<std::string> buttons = TOOLBAR_CHECKS::Buttons( drawingToolbar( INTERACTION_PROFILE_ID::ALTIUM ) );

    BOOST_CHECK_EQUAL_COLLECTIONS( buttons.begin(), buttons.end(), expected.begin(), expected.end() );
}


BOOST_AUTO_TEST_CASE( TheNetsGroupOpensWithTheWire )
{
    TOOLBAR_CONFIGURATION config = drawingToolbar( INTERACTION_PROFILE_ID::ALTIUM );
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


BOOST_AUTO_TEST_CASE( NoStockActionIsLostAndEveryButtonHasAnIcon )
{
    TOOLBAR_CHECKS::CheckProfileToolbar( drawingToolbar( INTERACTION_PROFILE_ID::STOCK ),
                                         drawingToolbar( INTERACTION_PROFILE_ID::ALTIUM ) );
}


BOOST_AUTO_TEST_CASE( NoGroupHasFewerThanTwoActions )
{
    TOOLBAR_CHECKS::CheckNoSmallGroups( drawingToolbar( INTERACTION_PROFILE_ID::ALTIUM ) );
}


BOOST_AUTO_TEST_CASE( ASavedToolbarWinsOverTheProfileDefault )
{
    PROFILE_SCOPE             scope( INTERACTION_PROFILE_ID::ALTIUM );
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


BOOST_AUTO_TEST_CASE( TheLeftToolbarDoesNotFollowTheProfile )
{
    auto tokensUnder = []( INTERACTION_PROFILE_ID aProfile )
    {
        PROFILE_SCOPE             scope( aProfile );
        SCH_EDIT_TOOLBAR_SETTINGS settings;

        return TOOLBAR_CHECKS::Tokens( settings.DefaultToolbarConfig( TOOLBAR_LOC::LEFT ).value() );
    };

    BOOST_CHECK( !tokensUnder( INTERACTION_PROFILE_ID::STOCK ).empty() );
    BOOST_CHECK( tokensUnder( INTERACTION_PROFILE_ID::STOCK ) == tokensUnder( INTERACTION_PROFILE_ID::ALTIUM ) );
}

BOOST_AUTO_TEST_SUITE_END()
