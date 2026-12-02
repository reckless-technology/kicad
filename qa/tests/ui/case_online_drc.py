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
On-line DRC (design 5.2): with the switch in Preferences on, a footprint moved onto a neighbor gets its violation marker
and the DRC color on the board a moment after the move is placed, with no T D; moved back, the marker goes. The switch
and its place are the setting editing.online_drc, which the case writes in the editor's settings file.

The editor then has to stay up (issue 386: it aborted a few seconds after the move back). The autosave runs at its
stock five-second cadence here rather than the suite's none, because the editor's timers are what an on-line run used
to dispatch from inside the checker while its worker threads were reading the board; the case waits out a cycle.

The overlay is read as pixels: nothing on the canvas is the overlay's green until a violation is drawn. The markers
are drawn in the same green, so no green is no marker either.
"""

import os
import subprocess
import sys
import time

sys.path.insert( 0, os.path.dirname( os.path.abspath( __file__ ) ) )

import kicad_ui_harness as harness

EDITOR_SETTINGS = { 'editing': { 'online_drc': True }, 'DRC': { 'refill_zones': False } }
# The autosave at its stock cadence (seconds), into the project's local history
COMMON_SETTINGS = { 'system': { 'local_history_debounce': 5 }, 'auto_backup': { 'enabled': True } }
AUTOSAVE_SECONDS = 5

# the board, below the heads-up display
BOARD_REGION = ( 36, 215, 982, 690 )
# R10, and a point to carry it to that is on top of another part
R10_POINT = ( 325, 262 )
ONTO_POINT = ( 380, 330 )


def count_drc_green( session, region ):
    """How many pixels of the region are the DRC color (#00FF00 in the classic theme, which the harness starts with)."""
    picture = session.grab( region )
    text = subprocess.run( [ 'convert', 'png:-', 'txt:-' ], input = picture, stdout = subprocess.PIPE, check = True ).stdout

    return text.count( b'#00FF00' )


def move_part( session, start, end ):
    session.key( 'm', 'c' )
    session.click( *start )
    session.carry( start, end )
    session.click( *end )
    session.move( 800, 500 )


def case( session, arguments ):
    session.start_editor( 'pcbnew', extra_editor = EDITOR_SETTINGS, extra_common = COMMON_SETTINGS )

    session.move( 700, 990 )
    session.wait_idle( BOARD_REGION )
    session.check( count_drc_green( session, BOARD_REGION ) == 0, 'the board has the DRC color before any edit' )

    # The move is placed; no Design Rule Checker is run, yet the violation is drawn
    move_part( session, R10_POINT, ONTO_POINT )
    session.move( 700, 990 )

    harness.wait_for( lambda: count_drc_green( session, BOARD_REGION ) > 0, 20,
                      'the on-line check to draw the violation' )
    session.wait_idle( BOARD_REGION )
    session.check_picture( 'violation', BOARD_REGION, fuzz = 4.0, threshold = 400 )

    # Moved back, the violation is gone
    move_part( session, ONTO_POINT, R10_POINT )
    session.move( 700, 990 )

    harness.wait_for( lambda: count_drc_green( session, BOARD_REGION ) == 0, 20,
                      'the on-line check to take the violation away' )

    # The editor outlives the run that took the marker away and an autosave after it, and nothing comes back
    deadline = time.monotonic() + AUTOSAVE_SECONDS + 1.5

    while time.monotonic() < deadline:
        session.check( session.editor.poll() is None,
                       'the editor exited (%s) after the move back' % session.editor.poll() )
        time.sleep( 0.25 )

    session.wait_idle( BOARD_REGION )
    session.check( count_drc_green( session, BOARD_REGION ) == 0, 'the violation came back after the move back' )


if __name__ == '__main__':
    sys.exit( harness.run_case( case, 'online_drc' ) )
