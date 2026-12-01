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

#include "sch_toolbar_altium.h"

#include <tools/sch_actions.h>
#include <tool/actions.h>
#include <tool/ui/toolbar_group_collapse.h>
#include <wx/translation.h>
#include <wx/intl.h>


TOOLBAR_CONFIGURATION SchAltiumDrawingToolbar()
{
    TOOLBAR_CONFIGURATION config;

    // clang-format off

    // The selection filter, which KiCad has as a panel
    config.AppendAction( ACTIONS::showSelectionFilter );

    config.AppendGroup( TOOLBAR_GROUP_CONFIG( _( "Move" ) )
                        .AddAction( SCH_ACTIONS::move )
                        .AddAction( SCH_ACTIONS::drag )
                        .AddAction( SCH_ACTIONS::rotateCW )
                        .AddAction( SCH_ACTIONS::rotateCCW )
                        .AddAction( SCH_ACTIONS::mirrorV )
                        .AddAction( SCH_ACTIONS::mirrorH ) );

    // The selection modes, and the net highlight tool, which stock keeps beside them
    config.AppendGroup( TOOLBAR_GROUP_CONFIG( _( "Select" ) )
                        .AddAction( ACTIONS::selectSetRect )
                        .AddAction( ACTIONS::selectSetLasso )
                        .AddAction( SCH_ACTIONS::selectConnection )
                        .AddAction( SCH_ACTIONS::highlightNetTool ) );

    config.AppendGroup( TOOLBAR_GROUP_CONFIG( _( "Align" ) )
                        .AddAction( SCH_ACTIONS::alignLeft )
                        .AddAction( SCH_ACTIONS::alignRight )
                        .AddAction( SCH_ACTIONS::alignCenterX )
                        .AddAction( SCH_ACTIONS::alignTop )
                        .AddAction( SCH_ACTIONS::alignBottom )
                        .AddAction( SCH_ACTIONS::alignCenterY )
                        .AddAction( SCH_ACTIONS::alignToGrid ) );

    config.AppendSeparator()
          .AppendAction( SCH_ACTIONS::placeSymbol );

    config.AppendGroup( TOOLBAR_GROUP_CONFIG( _( "Nets" ) )
                        .AddAction( SCH_ACTIONS::drawWire )
                        .AddAction( SCH_ACTIONS::drawBus )
                        .AddAction( SCH_ACTIONS::placeBusWireEntry )
                        .AddAction( SCH_ACTIONS::placeLabel )
                        .AddAction( SCH_ACTIONS::placeJunction ) );

    config.AppendAction( SCH_ACTIONS::placePower );

    // Altium's harnesses have no counterpart in KiCad
    config.AppendGroup( TOOLBAR_GROUP_CONFIG( _( "Sheet symbols" ) )
                        .AddAction( SCH_ACTIONS::drawSheet )
                        .AddAction( SCH_ACTIONS::placeSheetPin )
                        .AddAction( SCH_ACTIONS::syncAllSheetsPins ) );

    config.AppendGroup( TOOLBAR_GROUP_CONFIG( _( "Connectors" ) )
                        .AddAction( SCH_ACTIONS::placeHierLabel )
                        .AddAction( SCH_ACTIONS::placeGlobalLabel ) );

    config.AppendGroup( TOOLBAR_GROUP_CONFIG( _( "Directives" ) )
                        .AddAction( SCH_ACTIONS::placeClassLabel )
                        .AddAction( SCH_ACTIONS::placeNoConnect )
                        .AddAction( SCH_ACTIONS::drawRuleArea ) );

    config.AppendGroup( TOOLBAR_GROUP_CONFIG( _( "Text objects" ) )
                        .AddAction( SCH_ACTIONS::placeSchematicText )
                        .AddAction( SCH_ACTIONS::drawTextBox )
                        .AddAction( SCH_ACTIONS::drawTable ) );

    config.AppendAction( SCH_ACTIONS::drawLines )
          .AppendGroup( TOOLBAR_GROUP_CONFIG( _( "Arc" ) )
                        .AddAction( SCH_ACTIONS::drawArcCenter )
                        .AddAction( SCH_ACTIONS::drawArcStartEndMid )
                        .AddAction( SCH_ACTIONS::drawArcStartEndCenter )
                        .AddAction( SCH_ACTIONS::drawArcTangent )
                        .AddAction( SCH_ACTIONS::drawArcStartDirEnd )
                        .AddAction( SCH_ACTIONS::drawEllipseArc ) )
          .AppendGroup( TOOLBAR_GROUP_CONFIG( _( "Circle" ) )
                        .AddAction( SCH_ACTIONS::drawCircle )
                        .AddAction( SCH_ACTIONS::drawEllipse ) )
          .AppendAction( SCH_ACTIONS::drawRectangle )
          .AppendAction( SCH_ACTIONS::drawPolygon )
          .AppendAction( SCH_ACTIONS::drawBezier )
          .AppendAction( SCH_ACTIONS::placeImage )
          .AppendAction( ACTIONS::deleteTool );

    // clang-format on

    // A group of one action would show a drop-down corner with nothing to drop down
    CollapseSmallToolbarGroups( config );

    return config;
}
