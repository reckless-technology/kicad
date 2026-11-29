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
The layer tab bar: visible under the Altium-style profile, and a click on the B.Cu tab makes that layer active, shown by
the tab, the layer box in the toolbar and the heads-up display.
"""

import os
import sys

sys.path.insert( 0, os.path.dirname( os.path.abspath( __file__ ) ) )

import kicad_ui_harness as harness

TAB_BAR_REGION = ( 340, 906, 985, 36 )
HUD_REGION = ( 346, 112, 440, 84 )
LAYER_BOX_REGION = ( 706, 66, 190, 36 )

# the B.Cu tab ("bottom_layer": the demo board names its copper layers)
BOTTOM_COPPER_TAB = ( 560, 923 )


def case( session, arguments ):
    session.start_editor( 'pcbnew', 'altium' )
    session.check_picture( 'tabs', TAB_BAR_REGION )

    session.click( *BOTTOM_COPPER_TAB )
    session.move( 800, 500 )
    session.wait_idle()
    session.check_picture( 'tabs_bottom_active', TAB_BAR_REGION )
    session.check_picture( 'layer_box_bottom', LAYER_BOX_REGION )
    session.check_picture( 'hud_bottom', HUD_REGION )


if __name__ == '__main__':
    sys.exit( harness.run_case( case, 'layer_tab_bar' ) )
