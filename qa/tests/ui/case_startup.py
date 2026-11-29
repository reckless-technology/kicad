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
Startup and toolbars: pcbnew and eeschema each start under the Altium-style profile and under stock KiCad, with the
profile read back from the settings, and the menu bar and toolbars match their reference pictures.
"""

import os
import sys

sys.path.insert( 0, os.path.dirname( os.path.abspath( __file__ ) ) )

import kicad_ui_harness as harness


# the menu bar with the toolbars along the top, then the toolbar columns down each side, per editor and profile; the
# Altium-style profile also has its panels (Properties, Appearance, the selection filter, the schematic hierarchy)
REGIONS = {
    ( 'pcbnew', 'altium' ): { 'top': ( 0, 0, 1600, 104 ), 'left': ( 0, 104, 36, 640 ), 'right': ( 1020, 104, 38, 830 ),
                              'panels': ( 1058, 66, 542, 872 ) },
    ( 'pcbnew', 'stock' ): { 'top': ( 0, 0, 1600, 104 ), 'left': ( 304, 104, 38, 640 ), 'right': ( 1324, 104, 40, 830 ) },
    ( 'eeschema', 'altium' ): { 'top': ( 0, 0, 1600, 66 ), 'left': ( 206, 66, 38, 330 ), 'right': ( 1260, 66, 36, 640 ),
                                'hierarchy': ( 0, 66, 204, 872 ), 'panels': ( 1296, 66, 304, 872 ) },
    ( 'eeschema', 'stock' ): { 'top': ( 0, 0, 1600, 66 ), 'left': ( 306, 66, 40, 330 ), 'right': ( 1564, 66, 36, 800 ) },
}


def case( session, arguments ):
    session.start_editor( arguments.editor, arguments.profile )

    # state first: the window is the editor on the demo project, and the settings still hold the profile asked for
    title = session.window_title()
    session.check( 'pic_programmer' in title, 'the title does not name the project: %r' % title )
    session.check( session.read_common_settings()['input']['interaction_profile']
                   == session.PROFILES[arguments.profile], 'the profile was not kept in kicad_common.json' )

    for name, region in REGIONS[( arguments.editor, arguments.profile )].items():
        session.check_picture( name, region )


def add_arguments( parser ):
    parser.add_argument( '--editor', required = True, choices = ( 'pcbnew', 'eeschema' ) )
    parser.add_argument( '--profile', required = True, choices = ( 'altium', 'stock' ) )


if __name__ == '__main__':
    sys.exit( harness.run_case( case, 'startup', add_arguments ) )
