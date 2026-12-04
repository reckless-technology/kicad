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
The layer drawing order (#220) and Highlight (#221).

The tab menu's "Layer Drawing Order..." opens Preferences > PCB Editor > Display Options, where the sixteen layer
classes are listed top first, with Promote, Demote and Default beside them. The list is captured as shipped (Altium's
order) and after the top solder mask is promoted over the signal layers; OK redraws the board with the mask over the
copper, Default and OK put it back (compared with the first picture of the same run), and the saved order is read from
pcbnew's settings after the editor closes. The reordered view is also drawn with the other copper layer active, with
the board flipped, and in high contrast mode, to see that the order holds there.

Highlight is measured by luminance, which is what tells it apart for a viewer who cannot rely on hue: the luminance of
the highlighted layer's pixels against the other layers' before and after.
"""

import os
import sys

sys.path.insert( 0, os.path.dirname( os.path.abspath( __file__ ) ) )

import kicad_ui_harness as harness
import layer_tab_menu_steps as steps

# Where the list and its buttons sit in the Preferences dialog, from the dialog's top left corner. The dialog opens
# centered in the 1600x1000 window with no window manager, 900 pixels tall the first time and taller afterwards (it
# remembers its size), so its position moves; the list's rows are 22 pixels apart from "Multi Layer" at the top.
LIST_REGION = ( 880, 505, 450, 375 )   # the Layer Drawing Order list and its three buttons, with the dialog at the top
LIST_X = 666
FIRST_ROW_Y = 502
ROW_HEIGHT = 22
PROMOTE = ( 998, 507 )
DEMOTE = ( 998, 546 )
DEFAULT = ( 998, 585 )
OK_FROM_RIGHT = 68      # the OK button's center, from the dialog's right and bottom edges
OK_FROM_BOTTOM = 22

# The classes' rows in the shipped order
TOP_SOLDER_MASK = 8
SIGNAL_LAYERS = 5


def open_preferences( session ):
    steps.open_tab_menu( session )
    steps.choose( session, 'layer_drawing_order' )
    session.wait_for_window( r'Preferences' )
    session.wait_idle()


def dialog_origin( session ):
    """The top left corner of the Preferences dialog"""
    x, y, _, _ = session.window_geometry( session.search_windows( r'Preferences' )[0] )
    return x, y


def click_in_dialog( session, offset ):
    x, y = dialog_origin( session )
    session.click( x + offset[0], y + offset[1] )
    session.wait_idle()


def select_row( session, index ):
    click_in_dialog( session, ( LIST_X, FIRST_ROW_Y + ROW_HEIGHT * index ) )


def press_ok( session ):
    # The dialog remembers its size, and it is taller the second time it opens, so OK is found from its corner
    dialog = session.search_windows( r'Preferences' )[0]
    x, y, width, height = session.window_geometry( dialog )
    session.click( x + width - OK_FROM_RIGHT, y + height - OK_FROM_BOTTOM )
    harness.wait_for( lambda: not session.search_windows( r'Preferences' ), 30, 'Preferences to close' )
    session.move( *session.position( 'pcbnew', 'canvas_center' ) )
    session.wait_idle()


def case( session, arguments ):
    session.start_editor( 'pcbnew' )
    board = session.region( 'pcbnew_board_pours' )
    default_picture = session.capture( 'default_order', board )

    # The page as Altium ships the list, and then with the top solder mask promoted three places, over the signal layers
    open_preferences( session )
    session.check_picture( 'preferences', LIST_REGION )
    select_row( session, TOP_SOLDER_MASK )

    for _ in range( TOP_SOLDER_MASK - SIGNAL_LAYERS ):
        click_in_dialog( session, PROMOTE )

    session.check_picture( 'preferences_promoted', LIST_REGION )
    press_ok( session )
    session.wait_for_change( board, default_picture )
    session.check_picture( 'mask_over_copper', board )

    # The order holds with the other copper layer active, flipped, and in the highlight (high contrast) display
    before = session.capture( 'before_back_active', board )
    session.click( *session.position( 'pcbnew', 'bottom_copper_tab' ) )
    session.move( *session.position( 'pcbnew', 'canvas_center' ) )
    session.wait_for_change( board, before )
    session.check_picture( 'back_active', board )

    before = session.capture( 'before_flip', board )
    session.key( 'ctrl+f' )
    session.move( *session.position( 'pcbnew', 'canvas_center' ) )
    session.wait_for_change( board, before )
    session.check_picture( 'flipped_back_active', board )

    before = session.capture( 'before_highlight', board )
    steps.open_tab_menu( session, 'bottom_copper_tab' )
    steps.choose( session, 'highlight' )
    session.move( *session.position( 'pcbnew', 'canvas_center' ) )
    session.wait_for_change( board, before )
    session.check_picture( 'flipped_highlighted', board )

    # Back to the start: highlight off, not flipped, the top layer active
    steps.open_tab_menu( session, 'bottom_copper_tab' )
    steps.choose( session, 'highlight' )
    session.key( 'ctrl+f' )
    session.click( *session.position( 'pcbnew', 'front_copper_tab' ) )
    session.move( *session.position( 'pcbnew', 'canvas_center' ) )
    session.wait_idle()
    session.check( session.pictures_differ( session.capture( 'promoted_again', board ), default_picture, threshold = 100 ),
                   'the promoted order draws as the default does' )

    # Default puts the shipped order back, and the board with it
    open_preferences( session )
    click_in_dialog( session, DEFAULT )
    session.check_picture( 'preferences_default', LIST_REGION )
    press_ok( session )
    session.wait_idle()
    session.check( not session.pictures_differ( session.capture( 'default_again', board ), default_picture, threshold = 100 ),
                   'Default does not draw the board as the shipped order did' )

    # A promotion saved with OK is in pcbnew's settings after the editor closes
    open_preferences( session )
    select_row( session, TOP_SOLDER_MASK )
    click_in_dialog( session, PROMOTE )
    press_ok( session )
    session.key( 'ctrl+shift+q' )
    harness.wait_for( lambda: session.editor.poll() is not None, 30, 'the editor to close' )
    saved = session.read_editor_settings( 'pcbnew' )['display']['layer_drawing_order']
    session.check( saved[:8] == [ 'multi_layer', 'top_overlay', 'bottom_overlay', 'connect_layer', 'current_layer',
                                  'signal_layers', 'top_paste', 'top_solder_mask' ] and len( saved ) == 16,
                   'the saved order is not the promoted one: %r' % ( saved, ) )


if __name__ == '__main__':
    sys.exit( harness.run_case( case, 'layer_drawing_order' ) )
