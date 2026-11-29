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
#include <toolbars_pcb_editor.h>
#include <tools/pcb_actions.h>

#include <interaction/pcb_toolbar_altium.h>

#include "../common/toolbar_checks.h"

// The PCB editor's drawing toolbar under each interaction profile (interaction-profile note, 5.11).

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
    PCB_EDIT_TOOLBAR_SETTINGS settings;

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
    one( PCB_ACTIONS::localRatsnestTool );
    tokens.push_back( "|" );
    one( PCB_ACTIONS::placeFootprint );
    group( "Track routing tools", { &PCB_ACTIONS::routeSingleTrack, &PCB_ACTIONS::routeDiffPair } );
    group( "Track tuning tools",
           { &PCB_ACTIONS::tuneSingleTrack, &PCB_ACTIONS::tuneDiffPair, &PCB_ACTIONS::tuneSkew } );
    one( PCB_ACTIONS::showDiffPhaseSkew );
    group( "Via tools", { &PCB_ACTIONS::drawVia, &PCB_ACTIONS::placeViaStack, &PCB_ACTIONS::drawViaStitchArea } );
    one( PCB_ACTIONS::drawZone );
    one( PCB_ACTIONS::drawRuleArea );
    tokens.push_back( "|" );
    one( PCB_ACTIONS::drawLine );
    group( "Arc", { &PCB_ACTIONS::drawArcCenter, &PCB_ACTIONS::drawArcStartEndMid, &PCB_ACTIONS::drawArcStartEndCenter,
                    &PCB_ACTIONS::drawArcTangent, &PCB_ACTIONS::drawArcStartDirEnd, &PCB_ACTIONS::drawEllipseArc } );
    one( PCB_ACTIONS::drawRectangle );
    group( "Circle", { &PCB_ACTIONS::drawCircle, &PCB_ACTIONS::drawEllipse } );

    group( "Constraints", { &PCB_ACTIONS::addConstraintCoincident, &PCB_ACTIONS::addConstraintPointOnLine,
                            &PCB_ACTIONS::addConstraintMidpoint, &PCB_ACTIONS::addConstraintSymmetric,
                            &PCB_ACTIONS::addConstraintFixedPosition, &PCB_ACTIONS::addConstraintParallel,
                            &PCB_ACTIONS::addConstraintPerpendicular, &PCB_ACTIONS::addConstraintCollinear,
                            &PCB_ACTIONS::addConstraintHorizontal, &PCB_ACTIONS::addConstraintVertical,
                            &PCB_ACTIONS::addConstraintTangent, &PCB_ACTIONS::addConstraintEqualLength,
                            &PCB_ACTIONS::addConstraintEqualRadius, &PCB_ACTIONS::addConstraintConcentric,
                            &PCB_ACTIONS::addConstraintFixedLength, &PCB_ACTIONS::addConstraintFixedRadius,
                            &PCB_ACTIONS::addConstraintArcAngle, &PCB_ACTIONS::addConstraintAngular } );
    one( PCB_ACTIONS::drawPolygon );
    one( PCB_ACTIONS::drawBezier );
    one( PCB_ACTIONS::placeReferenceImage );
    group( "Text objects", { &PCB_ACTIONS::placeText, &PCB_ACTIONS::drawTextBox } );
    one( PCB_ACTIONS::drawTable );
    group( "Dimension objects",
           { &PCB_ACTIONS::drawOrthogonalDimension, &PCB_ACTIONS::drawAlignedDimension,
             &PCB_ACTIONS::drawCenterDimension, &PCB_ACTIONS::drawRadialDimension, &PCB_ACTIONS::drawLeader } );
    one( PCB_ACTIONS::placeBarcode );
    one( ACTIONS::deleteTool );
    tokens.push_back( "|" );
    group( "PCB origins and points", { &ACTIONS::gridSetOrigin, &PCB_ACTIONS::drillOrigin } );
    one( PCB_ACTIONS::placePoint );
    one( PCB_ACTIONS::placeSubGrid );
    one( ACTIONS::measureTool );

    return tokens;
}
} // namespace


BOOST_AUTO_TEST_SUITE( PcbAltiumToolbar )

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
        PCB_ACTIONS::placeFootprint.GetName(), // Components
        "Routing",
        "Length tuning",
        "Via tools",                         // Pad/Via
        PCB_ACTIONS::drawZone.GetName(),     // Polygons
        PCB_ACTIONS::drawRuleArea.GetName(), // Keepout
        "Dimension objects",
        "Text objects", // String
        // The drawing tools
        PCB_ACTIONS::drawLine.GetName(),
        "Arc",
        "Circle",
        PCB_ACTIONS::drawRectangle.GetName(),
        PCB_ACTIONS::drawPolygon.GetName(),
        PCB_ACTIONS::drawBezier.GetName(),
        PCB_ACTIONS::placeReferenceImage.GetName(),
        "Constraints",
        ACTIONS::deleteTool.GetName(),
        // KiCad's own tools, after the Active Bar's
        "|",
        "PCB origins and points",
        PCB_ACTIONS::placePoint.GetName(),
        PCB_ACTIONS::placeSubGrid.GetName(),
        ACTIONS::measureTool.GetName(),
    };

    std::vector<std::string> buttons = TOOLBAR_CHECKS::Buttons( drawingToolbar( INTERACTION_PROFILE_ID::ALTIUM ) );

    BOOST_CHECK_EQUAL_COLLECTIONS( buttons.begin(), buttons.end(), expected.begin(), expected.end() );
}


BOOST_AUTO_TEST_CASE( TheGroupsOpenWithTheEntryTheActiveBarShows )
{
    TOOLBAR_CONFIGURATION config = drawingToolbar( INTERACTION_PROFILE_ID::ALTIUM );

    std::map<std::string, std::string> firstEntries = {
        { "Move", PCB_ACTIONS::move.GetName() },
        { "Select", ACTIONS::selectSetRect.GetName() },
        { "Align", PCB_ACTIONS::alignLeft.GetName() },
        { "Routing", PCB_ACTIONS::routeSingleTrack.GetName() },
        { "Length tuning", PCB_ACTIONS::tuneSingleTrack.GetName() },
        { "Via tools", PCB_ACTIONS::drawVia.GetName() },
    };

    size_t found = 0;

    for( const TOOLBAR_ITEM& item : config.GetToolbarItems() )
    {
        auto expected = firstEntries.find( item.m_GroupName.ToStdString() );

        if( item.m_Type == TOOLBAR_ITEM_TYPE::TB_GROUP && expected != firstEntries.end() )
        {
            BOOST_CHECK_EQUAL( item.m_GroupItems.front().m_ActionName, expected->second );
            ++found;
        }
    }

    BOOST_CHECK_EQUAL( found, firstEntries.size() );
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
    PCB_EDIT_TOOLBAR_SETTINGS settings;

    TOOLBAR_CONFIGURATION custom;
    custom.AppendAction( PCB_ACTIONS::drawLine );
    settings.SetStoredToolbarConfig( TOOLBAR_LOC::RIGHT, custom );

    BOOST_CHECK( TOOLBAR_CHECKS::Tokens( settings.GetToolbarConfig( TOOLBAR_LOC::RIGHT ).value() )
                 == TOOLBAR_CHECKS::Tokens( custom ) );

    // Asked for the default, it is the profile's
    BOOST_CHECK( TOOLBAR_CHECKS::Tokens( settings.GetToolbarConfig( TOOLBAR_LOC::RIGHT, false ).value() )
                 == TOOLBAR_CHECKS::Tokens( PcbAltiumDrawingToolbar() ) );
}


BOOST_AUTO_TEST_CASE( TheLeftToolbarDoesNotFollowTheProfile )
{
    auto tokensUnder = []( INTERACTION_PROFILE_ID aProfile )
    {
        PROFILE_SCOPE             scope( aProfile );
        PCB_EDIT_TOOLBAR_SETTINGS settings;

        return TOOLBAR_CHECKS::Tokens( settings.DefaultToolbarConfig( TOOLBAR_LOC::LEFT ).value() );
    };

    BOOST_CHECK( !tokensUnder( INTERACTION_PROFILE_ID::STOCK ).empty() );
    BOOST_CHECK( tokensUnder( INTERACTION_PROFILE_ID::STOCK ) == tokensUnder( INTERACTION_PROFILE_ID::ALTIUM ) );
}

BOOST_AUTO_TEST_SUITE_END()
