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
The modes of a move: N cycles the moving part's net lines Pad To Pad, Breaks, Hidden and back, the heads-up display
saying which; and Shift+Tab, with two parts selected, puts the other one on the cursor.
"""

import os
import sys
import time

sys.path.insert( 0, os.path.dirname( os.path.abspath( __file__ ) ) )

import kicad_ui_harness as harness

# the heads-up display with its move lines, wide enough for the net line mode's row
HUD_REGION = ( 38, 108, 520, 200 )
BOARD_REGION = ( 36, 205, 984, 600 )
# U4, a part with several pads on shared nets, so Pad To Pad and Breaks draw differently, and a point to carry it to;
# the lines are read below the heads-up display, which covers the top of the board
U4_POINT = ( 293, 335 )
CARRIED_TO = ( 600, 520 )
LINES_REGION = ( 250, 330, 700, 470 )
# two parts side by side, R15 and R16, and a point to carry them to
R15_POINT = ( 326, 440 )
R16_POINT = ( 336, 415 )
# the heads-up display's "Net - Ref" row, which names the part under the cursor
REFERENCE_ROW = ( 38, 168, 390, 24 )


def carry( session, start, end ):
    """Move the pointer from start to end in steps, as a hand does, a moment apart."""
    for step in range( 1, 6 ):
        session.move( start[0] + ( end[0] - start[0] ) * step // 5, start[1] + ( end[1] - start[1] ) * step // 5 )
        time.sleep( 0.1 )

    session.wait_idle( BOARD_REGION )


def case( session, arguments ):
    session.start_editor( 'pcbnew' )

    # N cycles the net lines of a part being moved
    session.key( 'm', 'c' )
    session.click( *U4_POINT )
    carry( session, U4_POINT, CARRIED_TO )
    pad_to_pad_hud = session.capture( 'pad_to_pad_hud_taken', HUD_REGION )
    pad_to_pad = session.capture( 'pad_to_pad_board_taken', LINES_REGION )
    session.check_picture( 'pad_to_pad_hud', HUD_REGION )
    session.check_picture( 'pad_to_pad_board', LINES_REGION, fuzz = 4.0, threshold = 300 )

    session.key( 'n' )
    session.wait_for_change( HUD_REGION, pad_to_pad_hud )
    breaks = session.capture( 'breaks_board_taken', LINES_REGION )
    session.check_picture( 'breaks_hud', HUD_REGION )
    session.check_picture( 'breaks_board', LINES_REGION, fuzz = 4.0, threshold = 300 )
    session.check( session.pictures_differ( pad_to_pad, breaks ),
                   'N did not change how the net lines are drawn' )

    session.key( 'n' )
    session.wait_idle( BOARD_REGION )
    hidden = session.capture( 'hidden_board_taken', LINES_REGION )
    session.check_picture( 'hidden_hud', HUD_REGION )
    session.check_picture( 'hidden_board', LINES_REGION, fuzz = 4.0, threshold = 300 )
    session.check( session.pictures_differ( breaks, hidden, fuzz = 4.0, threshold = 100 ),
                   'Hidden draws the same as Breaks' )

    session.key( 'n' )
    session.wait_idle( BOARD_REGION )
    round_again = session.capture( 'round_again_board_taken', LINES_REGION )
    session.check( not session.pictures_differ( pad_to_pad, round_again, fuzz = 4.0, threshold = 100 ),
                   'a third N did not come back to Pad To Pad' )

    session.key( 'Escape' )
    session.key( 'Escape' )

    # Shift+Tab puts the next of several moving parts on the cursor
    session.click( *R15_POINT )
    session.drag( 300, 400, 420, 460 )
    session.wait_idle( BOARD_REGION )
    session.key( 'm', 's' )
    session.move( *R15_POINT )
    session.move( R15_POINT[0] + 20, R15_POINT[1] + 20 )
    session.wait_idle( BOARD_REGION )
    first = session.capture( 'two_parts_first_taken', LINES_REGION )
    session.check_picture( 'anchor_before_reference', REFERENCE_ROW )
    session.key( 'shift+Tab' )
    session.move( R15_POINT[0] + 21, R15_POINT[1] + 20 )  # the display names the part under the pointer when it moves
    session.move( R15_POINT[0] + 20, R15_POINT[1] + 20 )
    session.wait_idle( BOARD_REGION )
    second = session.capture( 'two_parts_second_taken', LINES_REGION )
    session.check( session.pictures_differ( first, second, fuzz = 4.0, threshold = 100 ),
                   'Shift+Tab did not move the parts to put another on the cursor' )
    session.check_picture( 'anchor_after_reference', REFERENCE_ROW )
    session.check_picture( 'two_parts_second', LINES_REGION, fuzz = 4.0, threshold = 300 )
    session.key( 'Escape' )


if __name__ == '__main__':
    sys.exit( harness.run_case( case, 'move_modes' ) )
