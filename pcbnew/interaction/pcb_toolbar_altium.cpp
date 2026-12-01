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

#include "pcb_toolbar_altium.h"

#include <memory>

#include <tool/action_menu.h>
#include <tool/actions.h>
#include <tool/tool_manager.h>
#include <tool/ui/toolbar_group_collapse.h>
#include <tools/pcb_actions.h>
#include <tools/pcb_selection_tool.h>
#include <wx/translation.h>
#include <wx/intl.h>


namespace
{
std::unique_ptr<ACTION_MENU> newToolbarMenu( TOOL_MANAGER* aToolManager )
{
    PCB_SELECTION_TOOL* selectionTool = aToolManager->GetTool<PCB_SELECTION_TOOL>();

    return std::make_unique<ACTION_MENU>( false, selectionTool );
}
} // namespace


TOOLBAR_CONFIGURATION PcbAltiumDrawingToolbar()
{
    TOOLBAR_CONFIGURATION config;

    // clang-format off

    // The selection filter, which KiCad has as a panel. Altium's snap-objects button has no counterpart with an icon.
    config.AppendAction( ACTIONS::showSelectionFilter );

    config.AppendGroup( TOOLBAR_GROUP_CONFIG( _( "Move" ) )
                        .AddAction( PCB_ACTIONS::move )
                        .AddAction( PCB_ACTIONS::drag45Degree )
                        .AddAction( PCB_ACTIONS::dragFreeAngle )
                        .AddAction( PCB_ACTIONS::breakTrack )
                        .AddAction( PCB_ACTIONS::moveExact )
                        .AddAction( PCB_ACTIONS::moveWithReference )
                        .AddAction( PCB_ACTIONS::rotateCcw )
                        .AddAction( PCB_ACTIONS::rotateCw )
                        .AddAction( PCB_ACTIONS::flip ) );

    // The selection modes, and the local ratsnest, which stock keeps beside them
    config.AppendGroup( TOOLBAR_GROUP_CONFIG( _( "Select" ) )
                        .AddAction( ACTIONS::selectSetRect )
                        .AddAction( ACTIONS::selectSetLasso )
                        .AddAction( PCB_ACTIONS::selectConnection )
                        .AddAction( PCB_ACTIONS::localRatsnestTool ) );

    config.AppendGroup( TOOLBAR_GROUP_CONFIG( _( "Align" ) )
                        .AddAction( PCB_ACTIONS::alignLeft )
                        .AddAction( PCB_ACTIONS::alignRight )
                        .AddAction( PCB_ACTIONS::alignCenterX )
                        .AddAction( PCB_ACTIONS::distributeHorizontallyCenters )
                        .AddAction( PCB_ACTIONS::distributeHorizontallyGaps )
                        .AddAction( PCB_ACTIONS::alignTop )
                        .AddAction( PCB_ACTIONS::alignBottom )
                        .AddAction( PCB_ACTIONS::alignCenterY )
                        .AddAction( PCB_ACTIONS::distributeVerticallyCenters )
                        .AddAction( PCB_ACTIONS::distributeVerticallyGaps ) );

    config.AppendSeparator()
          .AppendAction( PCB_ACTIONS::placeFootprint );

    config.AppendGroup( TOOLBAR_GROUP_CONFIG( _( "Routing" ) )
                        .AddAction( PCB_ACTIONS::routeSingleTrack )
                        .AddAction( PCB_ACTIONS::routeDiffPair )
                        .AddContextMenu(
                            []( TOOL_MANAGER* aMgr ) -> std::unique_ptr<ACTION_MENU>
                            {
                                std::unique_ptr<ACTION_MENU> menu = newToolbarMenu( aMgr );

                                menu->Add( PCB_ACTIONS::routerHighlightMode, ACTION_MENU::CHECK );
                                menu->Add( PCB_ACTIONS::routerShoveMode, ACTION_MENU::CHECK );
                                menu->Add( PCB_ACTIONS::routerWalkaroundMode, ACTION_MENU::CHECK );
                                menu->AppendSeparator();
                                menu->Add( PCB_ACTIONS::routerSettingsDialog );

                                return menu;
                            } ) );

    config.AppendGroup( TOOLBAR_GROUP_CONFIG( _( "Length tuning" ) )
                        .AddAction( PCB_ACTIONS::tuneSingleTrack )
                        .AddAction( PCB_ACTIONS::tuneDiffPair )
                        .AddAction( PCB_ACTIONS::tuneSkew )
                        .AddAction( PCB_ACTIONS::showDiffPhaseSkew ) );

    config.AppendGroup( TOOLBAR_GROUP_CONFIG( _( "Via tools" ) )
                        .AddAction( PCB_ACTIONS::drawVia )
                        .AddAction( PCB_ACTIONS::placeViaStack )
                        .AddAction( PCB_ACTIONS::drawViaStitchArea ) );

    config.AppendAction( PCB_ACTIONS::drawZone )
          .WithContextMenu(
              []( TOOL_MANAGER* aMgr ) -> std::unique_ptr<ACTION_MENU>
              {
                  std::unique_ptr<ACTION_MENU> menu = newToolbarMenu( aMgr );

                  menu->Add( PCB_ACTIONS::zoneFillAll );
                  menu->Add( PCB_ACTIONS::zoneUnfillAll );
                  menu->AppendSeparator();
                  menu->Add( PCB_ACTIONS::zonesManager );

                  return menu;
              } );

    config.AppendAction( PCB_ACTIONS::drawRuleArea );

    config.AppendGroup( TOOLBAR_GROUP_CONFIG( _( "Dimension objects" ) )
                        .AddAction( PCB_ACTIONS::drawAlignedDimension )
                        .AddAction( PCB_ACTIONS::drawOrthogonalDimension )
                        .AddAction( PCB_ACTIONS::drawRadialDimension )
                        .AddAction( PCB_ACTIONS::drawLeader )
                        .AddAction( PCB_ACTIONS::drawCenterDimension ) );

    config.AppendGroup( TOOLBAR_GROUP_CONFIG( _( "Text objects" ) )
                        .AddAction( PCB_ACTIONS::placeText )
                        .AddAction( PCB_ACTIONS::drawTextBox )
                        .AddAction( PCB_ACTIONS::drawTable )
                        .AddAction( PCB_ACTIONS::placeBarcode ) );

    config.AppendAction( PCB_ACTIONS::drawLine )
          .AppendGroup( TOOLBAR_GROUP_CONFIG( _( "Arc" ) )
                        .AddAction( PCB_ACTIONS::drawArcCenter )
                        .AddAction( PCB_ACTIONS::drawArcStartEndMid )
                        .AddAction( PCB_ACTIONS::drawArcStartEndCenter )
                        .AddAction( PCB_ACTIONS::drawArcTangent )
                        .AddAction( PCB_ACTIONS::drawArcStartDirEnd )
                        .AddAction( PCB_ACTIONS::drawEllipseArc )
                        .AddContextMenu(
                            []( TOOL_MANAGER* aMgr ) -> std::unique_ptr<ACTION_MENU>
                            {
                                std::unique_ptr<ACTION_MENU> menu = newToolbarMenu( aMgr );

                                menu->Add( ACTIONS::pointEditorArcKeepCenter, ACTION_MENU::CHECK );
                                menu->Add( ACTIONS::pointEditorArcKeepEndpoint, ACTION_MENU::CHECK );
                                menu->Add( ACTIONS::pointEditorArcKeepRadius, ACTION_MENU::CHECK );

                                return menu;
                            } ) )
          .AppendGroup( TOOLBAR_GROUP_CONFIG( _( "Circle" ) )
                        .AddAction( PCB_ACTIONS::drawCircle )
                        .AddAction( PCB_ACTIONS::drawEllipse ) )
          .AppendAction( PCB_ACTIONS::drawRectangle )
          .AppendAction( PCB_ACTIONS::drawPolygon )
          .AppendAction( PCB_ACTIONS::drawBezier )
          .AppendAction( PCB_ACTIONS::placeReferenceImage );

    TOOLBAR_GROUP_CONFIG constraints( _( "Constraints" ) );

    for( const TOOL_ACTION* action : PCB_ACTIONS::ConstraintAddActions() )
        constraints.AddAction( *action );

    config.AppendGroup( constraints )
          .AppendAction( ACTIONS::deleteTool );

    config.AppendSeparator()
          .AppendGroup( TOOLBAR_GROUP_CONFIG( _( "PCB origins and points" ) )
                        .AddAction( ACTIONS::gridSetOrigin )
                        .AddAction( PCB_ACTIONS::drillOrigin ) )
          .AppendAction( PCB_ACTIONS::placePoint )
          .AppendAction( PCB_ACTIONS::placeSubGrid )
          .AppendAction( ACTIONS::measureTool );

    // clang-format on

    // A group of one action would show a drop-down corner with nothing to drop down
    CollapseSmallToolbarGroups( config );

    return config;
}
