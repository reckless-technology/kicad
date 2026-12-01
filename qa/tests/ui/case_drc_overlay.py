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
The DRC violation overlay (design 5.3): after a run against a 100 mil clearance rule around one resistor, the violating objects are
filled in the DRC color and covered with a pattern in the canvas color (circles with crosses where an object is large
enough, dots and an outline where it is not), the required value is written at the gaps once the zoom is close enough
to read it, and KiCad's marker glyph is not drawn. The board is captured zoomed to fit, nearer and close up.

The checker is the stock Design Rules Checker dialog until the Altium-style one replaces it.
"""

import os
import sys
import time

sys.path.insert( 0, os.path.dirname( os.path.abspath( __file__ ) ) )

import kicad_ui_harness as harness

RUN_DRC_BUTTON = ( 1088, 713 )
CLOSE_BUTTON = ( 995, 713 )
ZOOM_IN_BUTTON = ( 417, 45 )
DIALOG_TITLE = r'^Design Rules Checker'

# the canvas below the heads-up display, whose cursor coordinates would change with the pointer
BOARD_REGION = ( 36, 215, 982, 690 )


def zoom_in( session, times ):
    for _ in range( times ):
        session.click( *ZOOM_IN_BUTTON )
        session.wait_idle( BOARD_REGION )


def case( session, arguments ):
    session.start_editor( 'pcbnew' )

    # The rule is read when the check runs, so it can be written after the editor has started. It names one resistor's
    # neighborhood: a rule on the whole board hits the checker's per-kind limit, and which violations are reported
    # then depends on thread timing
    rules_path = os.path.join( session.project_directory, 'pic_programmer.kicad_dru' )

    with open( rules_path, 'w' ) as rules:
        rules.write( '(version 1)\n(rule big_clearance\n  (constraint clearance (min 100mil))\n'
                     '  (condition "A.memberOfFootprint(\'R14\') || B.memberOfFootprint(\'R14\')"))\n' )

    session.key( 't', 'd' )
    harness.wait_for( lambda: session.search_windows( DIALOG_TITLE ), 15, 'the Design Rules Checker' )
    session.wait_idle( None )
    session.click( *RUN_DRC_BUTTON )

    # The run is over when the board is marked as modified by the markers and the screen has stopped changing
    session.wait_idle( None, timeout = 120 )

    # The dialog is not modal and the editor comes in front of it when the run ends: raise it, then close it
    dialog = session.search_windows( DIALOG_TITLE )
    session.raise_window( dialog[0] )
    session.wait_idle( None )
    session.click( *CLOSE_BUTTON )
    harness.wait_for( lambda: not session.search_windows( DIALOG_TITLE ), 10, 'the checker to close' )

    # Keep the pointer off the canvas: it would draw the cursor and change the heads-up display
    session.move( 700, 990 )
    session.wait_idle( BOARD_REGION )
    session.check_picture( 'fit', BOARD_REGION )

    zoom_in( session, 3 )
    session.move( 700, 990 )
    session.wait_idle( BOARD_REGION )
    session.check_picture( 'near', BOARD_REGION )

    zoom_in( session, 2 )
    session.move( 700, 990 )
    session.wait_idle( BOARD_REGION )
    session.check_picture( 'close', BOARD_REGION )


if __name__ == '__main__':
    sys.exit( harness.run_case( case, 'drc_overlay' ) )
