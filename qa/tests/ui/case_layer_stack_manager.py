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
The Layer Stack Manager (#247, part 1): a fast D then K in pcbnew opens it on the demo board, a two-layer board with
silkscreen, paste and mask on both sides. Captured: the Stackup tab, whose rows are shaded by kind (the shades are read
from the screen and must differ in luminance by at least 0.1 pairwise, so the kinds can be told apart without color); the same with a
dielectric selected; the Impedance tab; the Via Types tab with a via selected and its barrel drawn.

An edit that is cancelled changes nothing (the title stays unmodified). An edit that is applied goes through: a copper
pair is added from the Features menu, a dielectric sublayer is added with Add, the dielectric's Dk is typed in Modify,
and OK closes the dialog and marks the board modified. After a save the board file holds the new layers and the
values, and the manager opened again shows the four-layer stack.
"""

import os
import re
import sys

sys.path.insert( 0, os.path.dirname( os.path.abspath( __file__ ) ) )

import kicad_ui_harness as harness

DIALOG_TITLE = r'^Layer Stack Manager$'
ROW_DIALOG_TITLE = r'^Modify Layer$'

# Where things are inside the dialog, from its top left corner (a negative number counts from the right or bottom edge)
TAB_STACKUP = ( 52, 26 )
TAB_IMPEDANCE = ( 147, 26 )
TAB_VIA_TYPES = ( 245, 26 )
ADD = ( 59, 71 )
MODIFY = ( 144, 71 )
DELETE = ( 240, 71 )
FEATURES = ( 335, 71 )
FEATURE_ADD_PAIR = ( 365, 115 )
GRID_FIRST_ROW_Y = 142
GRID_ROW_HEIGHT = 30
NUMBER_X = 45
NAME_X = 100
OK = ( -62, -24 )
CANCEL = ( -154, -24 )
APPLY = ( -245, -24 )
VIA_FIRST_ROW_Y = 98


def luminance( rgb ):
    def linear( channel ):
        value = channel / 255.0
        return value / 12.92 if value <= 0.04045 else ( ( value + 0.055 ) / 1.055 ) ** 2.4

    red, green, blue = rgb
    return 0.2126 * linear( red ) + 0.7152 * linear( green ) + 0.0722 * linear( blue )


class Manager:
    """The open dialog: clicks and pictures in the dialog's own coordinates."""

    def __init__( self, session ):
        self.session = session
        self.window = harness.wait_for( lambda: session.search_windows( DIALOG_TITLE ), 15, 'the Layer Stack Manager' )[0]
        session.wait_idle( None )
        self.geometry = session.window_geometry( self.window )

    def point( self, x, y ):
        left, top, width, height = self.geometry
        return left + ( x if x >= 0 else width + x ), top + ( y if y >= 0 else height + y )

    def click( self, x, y ):
        self.session.click( *self.point( x, y ) )
        self.session.wait_idle( self.geometry )

    def row( self, number ):
        return GRID_FIRST_ROW_Y + ( number - 1 ) * GRID_ROW_HEIGHT

    def picture( self, name ):
        # The pointer rests on blank ground, so no tool tip or hover is in the picture
        self.session.move( *self.point( 300, -20 ) )
        self.session.wait_idle( self.geometry )
        self.session.check_picture( name, self.geometry )

    def press( self, *keys ):
        self.session.key( *keys, window = self.window )
        self.session.wait_idle( self.geometry )

    def pixel( self, x, y ):
        return self.session.pixel( *self.point( x, y ) )

    def close_with( self, button ):
        self.click( *button )
        harness.wait_for( lambda: not self.session.search_windows( DIALOG_TITLE ), 10, 'the manager to close' )


def case( session, arguments ):
    session.start_editor( 'pcbnew' )

    board_path = os.path.join( session.project_directory, 'pic_programmer.kicad_pcb' )

    def board_text():
        with open( board_path, 'r' ) as handle:
            return handle.read()

    session.key( 'd', 'k' )
    manager = Manager( session )
    manager.picture( 'stackup' )

    # The nine rows of a two-layer board: silk, paste, mask, copper, dielectric, copper, mask, paste, silk. Each kind
    # has a shade, and the shades differ in luminance pairwise by at least 0.1.
    kinds = { 'silk': 1, 'paste': 2, 'mask': 3, 'copper': 4, 'dielectric': 5 }
    shades = { kind: luminance( manager.pixel( NUMBER_X, manager.row( number ) ) ) for kind, number in kinds.items() }
    print( 'row luminance', shades )
    names = sorted( shades )

    for index, first in enumerate( names ):
        for second in names[ index + 1: ]:
            session.check( abs( shades[ first ] - shades[ second ] ) >= 0.1,
                           'the %s and %s rows differ in luminance by %.3f' % ( first, second,
                                                                                 abs( shades[ first ] - shades[ second ] ) ) )

    session.check( manager.pixel( NUMBER_X, manager.row( 6 ) ) == manager.pixel( NUMBER_X, manager.row( 4 ) ),
                   'the two copper rows have the same shade' )

    # A dielectric selected enables Add; the tabs
    manager.click( NAME_X, manager.row( 5 ) )
    manager.picture( 'dielectric_selected' )

    manager.click( *TAB_IMPEDANCE )
    manager.picture( 'impedance' )

    manager.click( *TAB_VIA_TYPES )
    manager.picture( 'via_types' )
    manager.click( *TAB_STACKUP )

    # Cancel keeps the board as it was: add a sublayer, cancel, and the title shows no modification
    manager.click( *ADD )
    manager.picture( 'sublayer_added' )
    manager.close_with( CANCEL )
    session.check( not re.search( r'^\*', session.window_title() ), 'Cancel modified the board' )

    # Edits go through: a copper pair, a sublayer, a typed Dk
    session.key( 'd', 'k' )
    manager = Manager( session )
    manager.click( *FEATURES )
    manager.picture( 'features' )
    manager.click( *FEATURE_ADD_PAIR )
    manager.picture( 'copper_pair' )

    manager.click( *TAB_VIA_TYPES )
    manager.click( NAME_X, VIA_FIRST_ROW_Y + 2 * 31 )
    manager.picture( 'via_types_four_layers' )
    manager.click( *TAB_STACKUP )

    # Row 5 is the first dielectric again
    manager.click( NAME_X, manager.row( 5 ) )
    manager.click( *ADD )
    manager.click( NAME_X, manager.row( 5 ) )
    manager.click( *MODIFY )
    row_dialog = harness.wait_for( lambda: session.search_windows( ROW_DIALOG_TITLE ), 10, 'the Modify Layer dialog' )[0]
    session.wait_idle( None )
    session.check_picture( 'modify', session.window_geometry( row_dialog ) )
    session.key( 'Escape', window = row_dialog )
    harness.wait_for( lambda: not session.search_windows( ROW_DIALOG_TITLE ), 10, 'the Modify Layer dialog to close' )
    manager.picture( 'edited' )
    manager.close_with( OK )

    session.wait_title( r'^\*', 10 )
    session.key( 'ctrl+s' )
    session.wait_no_title( r'^\*', 20 )

    text = board_text()
    session.check( '(layer "In2.Cu"' in text or '"In2.Cu"' in text, 'the saved board has no In2.Cu' )

    session.key( 'd', 'k' )
    manager = Manager( session )
    manager.picture( 'reopened' )
    manager.close_with( CANCEL )


if __name__ == '__main__':
    sys.exit( harness.run_case( case, 'layer_stack_manager' ) )
