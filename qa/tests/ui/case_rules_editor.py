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
The rules editor (design section 4.1, piece R3): a fast D then R in pcbnew opens "PCB Rules and Constraints Editor"
with the unit in its title. The demo is given a rules file with four rules: two clearance rules, a width rule and a
disabled silk rule. The case captures the root table and the tree, a kind's table and a rule's selection, then edits
through the table: a click on a check box disables a rule (gray and italic), a click on a selected name renames it in
place (Esc cancels, Enter keeps), a priority is typed, Duplicate adds a rule next to its source, New Rule makes
`<Kind>_<n>`, and Delete asks first. Apply writes the rules file (checked as text, and that a stock reader would see
the disabled rule as a comment), and the editor opened again shows what was saved.
"""

import os
import re
import sys

sys.path.insert( 0, os.path.dirname( os.path.abspath( __file__ ) ) )

import kicad_ui_harness as harness

DIALOG_TITLE = r'^PCB Rules and Constraints Editor \[(mil|mm|in)\]$'

RULES = '''(version 1)

(rule "Clearance_HV"
\t(constraint clearance (min 0.5mm))
\t(condition "A.hasNetclass('HV')"))

(rule "Clearance_Wide"
\t(constraint clearance (min 0.3mm)))

(rule "Width_Rail"
\t(constraint track_width (min 0.4mm))
\t(condition "A.hasNetclass('Power')"))

#@kictium disabled
# (rule "SilkToSilk"
#     (constraint silk_clearance (min 0.15mm)))
'''

# Where things are inside the dialog, from its top left corner (a negative number counts from the right or bottom edge)
TREE_X = 80
TREE_ROOT_Y = 60
TREE_ROW_HEIGHT = 23
GRID_FIRST_ROW_Y = 52
GRID_ROW_HEIGHT = 31
NAME_X = 330
PRIORITY_X = 499
ENABLED_X = 563
TYPE_X = 690
NEW_RULE = ( 300, -67 )
DELETE_RULES = ( 417, -67 )
DUPLICATE_RULE = ( 551, -67 )

# With a rule selected in the tree its page's place appears under the buttons and lifts them
PAGE_SHOWN_BUTTONS_Y = -164
APPLY = ( -245, -24 )
CANCEL = ( -154, -24 )
OK = ( -62, -24 )


def rule_names( text ):
    return [ quoted or bare for quoted, bare in re.findall( r'^\(rule (?:"([^"]+)"|(\S+))', text, re.M ) ]


def disabled_names( text ):
    return re.findall( r'^#@kictium disabled\n# \(rule "([^"]+)"', text, re.M )


class Editor:
    """The open dialog: clicks and pictures in the dialog's own coordinates."""

    def __init__( self, session ):
        self.session = session
        self.window = harness.wait_for( lambda: session.search_windows( DIALOG_TITLE ), 15, 'the rules editor' )[0]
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

    def tree_row( self, number ):
        return TREE_ROOT_Y + ( number - 1 ) * TREE_ROW_HEIGHT

    def picture( self, name ):
        self.session.wait_idle( self.geometry )
        self.session.check_picture( name, self.geometry )

    def press( self, *keys ):
        self.session.key( *keys, window = self.window )
        self.session.wait_idle( self.geometry )

    def type_text( self, text ):
        names = { '_': 'underscore', ' ': 'space' }

        self.session.key( *[ names.get( character, character ) for character in text ], window = self.window,
                          refocus = False )

    def edit_cell( self, column_x, row, text ):
        """Select a row, click its cell again to start the in-place editor, replace the text and keep it."""
        self.click( column_x, self.row( row ) )
        self.click( column_x, self.row( row ) )
        self.press( 'ctrl+a' )
        self.type_text( text )
        self.press( 'Return' )


def case( session, arguments ):
    original_copy = session.copy_demo

    def copy_with_rules():
        directory = original_copy()

        with open( os.path.join( directory, 'pic_programmer.kicad_dru' ), 'w' ) as handle:
            handle.write( RULES )

        return directory

    session.copy_demo = copy_with_rules
    session.start_editor( 'pcbnew' )

    rules_path = os.path.join( session.project_directory, 'pic_programmer.kicad_dru' )

    def saved():
        with open( rules_path, 'r' ) as handle:
            return handle.read()

    session.key( 'd', 'r' )
    editor = Editor( session )
    title = session.window_title( editor.window )
    session.check( title in ( 'PCB Rules and Constraints Editor [mm]', 'PCB Rules and Constraints Editor [mil]' ),
                   'the title is %r' % title )

    # The root: every rule of the board in one table, and the tree of categories
    editor.picture( 'root' )

    # Down to the Clearance kind: Electrical opens, and its first kind is Clearance
    editor.click( TREE_X, editor.tree_row( 1 ) )
    editor.press( 'Down', 'Right', 'Down' )
    editor.picture( 'kind' )

    # And to its first rule: the table keeps the kind's rules, the row is selected, the page's place says so
    editor.press( 'Right', 'Down' )
    editor.picture( 'rule' )
    editor.press( 'Up' )

    # Clearance_HV (priority 2) is disabled by its check box: gray and italic
    editor.click( ENABLED_X, editor.row( 2 ) )
    editor.picture( 'disabled' )

    # Esc leaves a name as it was
    editor.click( NAME_X, editor.row( 1 ) )
    editor.click( NAME_X, editor.row( 1 ) )
    editor.press( 'ctrl+a' )
    editor.type_text( 'Abandoned' )
    editor.picture( 'renaming' )
    editor.press( 'Escape' )
    session.check( session.find_window( DIALOG_TITLE ) == editor.window, 'Esc closed the editor' )
    editor.picture( 'rename_cancelled' )

    # Enter keeps a new name
    editor.edit_cell( NAME_X, 1, 'Clearance_Mid' )
    editor.picture( 'renamed' )

    # The priority is typed: Clearance_Mid goes from 1 to 2
    editor.edit_cell( PRIORITY_X, 1, '2' )
    editor.picture( 'priority' )

    # Duplicate puts a copy next to the original; New Rule makes Clearance_1 at priority 1
    editor.click( TYPE_X, editor.row( 2 ) )
    editor.click( *DUPLICATE_RULE )
    editor.picture( 'duplicated' )
    editor.click( NEW_RULE[0], PAGE_SHOWN_BUTTONS_Y )
    editor.picture( 'new' )

    # Delete asks, and the new rule goes
    editor.click( DELETE_RULES[0], PAGE_SHOWN_BUTTONS_Y )
    question = harness.wait_for( lambda: session.find_window( r'^Confirmation$' ), 10, 'the question' )
    session.check_picture( 'question', session.window_geometry( question ) )
    session.key( 'Return', window = question )
    harness.wait_for( lambda: not session.find_window( r'^Confirmation$' ), 10, 'the question to close' )
    editor.picture( 'after_delete' )

    # Nothing is written until Apply
    session.check( rule_names( saved() ) == [ 'Clearance_HV', 'Clearance_Wide', 'Width_Rail' ],
                   'the file changed before Apply: %r' % rule_names( saved() ) )
    editor.click( *APPLY )

    def applied():
        return 'Clearance_Mid' in saved()

    harness.wait_for( applied, 15, 'Apply to write the rules' )
    text = saved()
    print( text )
    session.check( rule_names( text ) == [ 'Clearance_Mid', 'Clearance_Mid 1', 'Width_Rail' ],
                   'the saved rules are %r' % rule_names( text ) )
    session.check( disabled_names( text ) == [ 'Clearance_HV', 'SilkToSilk' ],
                   'the disabled rules are %r' % disabled_names( text ) )
    session.check( 'Abandoned' not in text and 'Clearance_1' not in text, 'a cancelled or deleted rule was saved' )

    # OK closes it, and the editor opened again shows what was saved
    editor.click( *OK )
    harness.wait_for( lambda: not session.search_windows( DIALOG_TITLE ), 10, 'the editor to close' )
    session.check( saved() == text, 'OK changed the saved rules' )

    session.key( 'd', 'r' )
    editor = Editor( session )
    editor.click( TREE_X, editor.tree_row( 1 ) )
    editor.press( 'Down', 'Right', 'Down' )
    editor.picture( 'reloaded' )


if __name__ == '__main__':
    sys.exit( harness.run_case( case, 'rules_editor' ) )
