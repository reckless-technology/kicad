#
# This program source code file is part of KiCad, a free EDA CAD application.
#
# Copyright (C) 2023 Mark Roszko <mark.roszko@gmail.com>
# Copyright (C) 2023 KiCad Developers
#
#  This program is free software; you can redistribute it and/or modify
#  it under the terms of the GNU General Public License as published by
#  the Free Software Foundation; either version 2 of the License, or
#  (at your option) any later version.
#
#  This program is distributed in the hope that it will be useful,
#  but WITHOUT ANY WARRANTY; without even the implied warranty of
#  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
#  GNU General Public License for more details.
#
#  You should have received a copy of the GNU General Public License
#  along with this program.  If not, see <https://www.gnu.org/licenses/>.
#

import atexit
import os
import shutil
import tempfile
from pathlib import Path

import pytest


def _isolate_user_locations() -> Path:
    """Point every user location kicad-cli can write at a temporary directory, so no test touches the real user
    settings, cache or documents. A variable the caller already set (the KICTIUM_ name counts as the KICAD_ one)
    is kept. The configuration home is chosen per command by utils.run_and_capture, which falls back to the
    "config" folder here. Runs when pytest loads this file, so every child process inherits it."""

    root = Path( tempfile.mkdtemp( prefix="kicad_qa_cli_" ) )
    atexit.register( shutil.rmtree, root, ignore_errors=True )

    for kicad_name, xdg_name, folder in ( ( 'KICAD_CACHE_HOME', 'XDG_CACHE_HOME', 'cache' ),
                                          ( 'KICAD_DOCUMENTS_HOME', None, 'documents' ),
                                          ( None, 'XDG_DATA_HOME', 'data' ),
                                          ( None, 'XDG_STATE_HOME', 'state' ),
                                          ( None, 'XDG_CONFIG_HOME', 'xdg-config' ) ):
        ( root / folder ).mkdir()

        if kicad_name and kicad_name not in os.environ and kicad_name.replace( 'KICAD_', 'KICTIUM_' ) not in os.environ:
            os.environ[kicad_name] = str( root / folder )

        if xdg_name and xdg_name not in os.environ:
            os.environ[xdg_name] = str( root / folder )

    ( root / 'config' ).mkdir()
    os.environ['KICAD_QA_SCRATCH_HOME'] = str( root )
    return root


_isolate_user_locations()

def pytest_report_header(config):
    """Print key environment vars."""
    path_val = os.environ.get("PATH", "")
    pythonpath_val = os.environ.get("PYTHONPATH", "")
    kibuildpaths_val = os.environ.get("KICAD_BUILD_PATHS", "")

    message = "Environment:\n"
    message += f"PATH={path_val}\n"
    message += f"PYTHONPATH={pythonpath_val}\n"
    message += f"KICAD_BUILD_PATHS={kibuildpaths_val}\n"

    return message


class KiTestFixture:
    junit: bool = False
    _output_path: Path = None
    _junit_folder: Path = None
    _ci_project_dir: Path = None

    def __init__( self, config ) -> None:
        self._junit = False

        env_project_dir = os.getenv( 'CI_PROJECT_DIR' )
        if env_project_dir is not None:
            self._ci_project_dir = Path( env_project_dir )

        junitxml = config.getoption("xmlpath")

        if junitxml is not None:
            p = Path( junitxml )
            p = Path( p.parent ) # get the directory as junitxml points to a file
            p = p.resolve() # get absolute path
            self._junit_folder = p
            self._junit = True
        else:
            p = Path.cwd()

        p = p.joinpath('output/')

        self._output_path = p

    def get_output_path( self, sub: str ) -> Path:
        """Return the calculated output path for test artifacts"""

        output_path =  self._output_path.joinpath( sub )

        os.makedirs( str( output_path ), exist_ok=True )

        return output_path

    def get_data_file_path( self, file: str ) -> Path:
        current_dir = os.path.dirname(__file__)
        base_data_path = os.path.abspath(os.path.join(current_dir, '../../data'))

        return Path(base_data_path).joinpath(file)

    def add_attachment( self, path ) -> None:
        """Prints the attachment message line for junit reports"""

        if not self._junit:
            return

        # Coerce at the boundary so callers passing either Path or str both work.
        # Without this, str arguments crash on .relative_to() only when running
        # under GitLab CI (where self._junit is True and CI_PROJECT_DIR is set).
        attach_src_path = Path( path )

        # Make the attachment path relative, gitlab in particular wants it
        # relative to the CI_PROJECT_DIR variable
        if self._ci_project_dir is not None:
            attach_path = attach_src_path.relative_to( self._ci_project_dir )
        else:
            attach_path = attach_src_path.relative_to( self._junit_folder )

        print( "[[ATTACHMENT|{}]]".format( str( attach_path ) ) )


@pytest.fixture
def kitest( pytestconfig ):
    kitesthelper = KiTestFixture( pytestconfig )
    yield kitesthelper


# We need this on Windows when executing from ctest
if os.name == 'nt':
    for p in os.environ[ 'KICAD_BUILD_PATHS' ].split( ':' ):
        if os.path.isdir( p ):
            os.add_dll_directory( p )
