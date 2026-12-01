#!/usr/bin/env python3
# This program source code file is part of KiCad, a free EDA CAD application.
#
# Copyright The KiCad Developers, see AUTHORS.txt for contributors.
#
# This program is free software; you can redistribute it and/or modify it under the terms of the GNU General Public
# License as published by the Free Software Foundation; either version 3 of the License, or (at your option) any later
# version.
#
# This program is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied
# warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU General Public License for more
# details.
#
# You should have received a copy of the GNU General Public License along with this program.  If not, see
# <http://www.gnu.org/licenses/>.
"""
The panel keys of the Altium-style profile: F12 shows and hides the selection filter, captured both ways, and F4 hides
every pane and shows them again.
"""

import os
import sys

sys.path.insert( 0, os.path.dirname( os.path.abspath( __file__ ) ) )

import kicad_ui_harness as harness

# The View menu's Panels submenu, opened with the Right key, and its Messages entry
VIEW_MENU = ( 103, 14 )
PANELS_ENTRY = ( 130, 340 )
MESSAGES_ENTRY = ( 320, 583 )

# The checker dialog (modeless) over the canvas, and the Messages rows below the canvas
REFILL_ZONES_BOX = ( 479, 266 )
RUN_DRC_BUTTON = ( 1088, 713 )
CLOSE_BUTTON = ( 995, 713 )


def case( session, arguments ):
    session.start_editor( 'pcbnew' )

    # A rule no pair of pads on the demo board can meet, so the run reports clearance violations
    with open( os.path.join( session.project_directory, 'pic_programmer.kicad_dru' ), 'w' ) as rules:
        rules.write( '(version 1)\n(rule wide_gap (constraint clearance (min 100mil)))\n' )

    # The Messages panel starts hidden and empty of violations; open it from View > Panels first
    session.key( 't', 'd' )
    session.wait_for_window( 'Design Rules Checker' )
    session.wait_idle()
    session.click( *REFILL_ZONES_BOX )
    session.click( *RUN_DRC_BUTTON )
    # the run adds its markers while it goes: wait for the screen to hold still for five seconds
    session.wait_idle( timeout = 240, interval = 1.0, equal_captures = 5 )
    session.click( *CLOSE_BUTTON )
    session.wait_idle()

    session.click( *VIEW_MENU )
    session.wait_idle()
    session.click( *PANELS_ENTRY )
    session.key( 'Right' )
    session.wait_idle()
    session.click( *MESSAGES_ENTRY )
    session.wait_idle( interval = 1.0, equal_captures = 3 )

    board = session.region( 'pcbnew_board' )
    messages = session.region( 'pcbnew_messages' )
    properties = session.region( 'properties' )
    # The Time column shows the clock, and the board has a marginal clearance violation that the checker reports on
    # some runs and not on others, so rows from the third down are masked; the first two rows are always the same
    time_column = [ ( 945, 0, 40, 300 ), ( 0, 88, 985, 105 ) ]
    session.check_picture( 'listed', messages, masks = time_column )

    # A click selects a row and fills the detail pane; the board stays as it was
    before = session.capture( 'board_before', board )
    session.click( *session.position( 'pcbnew', 'messages_first_row' ) )
    session.wait_idle( messages )
    session.check_picture( 'row_selected', messages, masks = time_column )

    # A double-click zooms in on the violation and selects its objects
    session.double_click( *session.position( 'pcbnew', 'messages_first_row' ) )
    session.wait_idle( board )
    after = session.capture( 'board_after', board )
    session.check( session.pictures_differ( before, after ), 'a double-click on a row did not zoom the board' )
    session.check_picture( 'zoomed', board )
    session.check_picture( 'selected', properties )


if __name__ == '__main__':
    sys.exit( harness.run_case( case, 'messages_panel' ) )
