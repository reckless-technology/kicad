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
The heads-up display: Shift+H toggles it, captured both ways.
"""

import os
import sys

sys.path.insert( 0, os.path.dirname( os.path.abspath( __file__ ) ) )

import kicad_ui_harness as harness

def case( session, arguments ):
    session.start_editor( 'pcbnew', 'altium' )
    HUD_REGION = session.region( 'pcbnew_hud' )
    session.check_picture( 'on', HUD_REGION )

    session.key( 'shift+h' )
    session.wait_idle( HUD_REGION )
    session.check_picture( 'off', HUD_REGION )

    session.key( 'shift+h' )
    session.wait_idle( HUD_REGION )
    session.check_picture( 'on_again', HUD_REGION )


if __name__ == '__main__':
    sys.exit( harness.run_case( case, 'heads_up_display' ) )
