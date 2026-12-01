#!/usr/bin/env python3
"""
Test the names of the programs and the kiface modules a build tree holds.

Every program is named kictium-* (the project manager is kictium, the command-line program kictium-cli) and its kiface
modules _kictium-*.kiface, and none of the tree has the stock KiCad names (docs/reckless/kictium-release.md,
decision 2).  The tree is the one the build wrote, so this runs after a build and tests what was built, not what CMake
was told.

Usage: test_kictium_programs.py --build-dir <build tree>
"""

import argparse
import os
import sys

# the directory of the build tree each program is in, and its stock name
PROGRAMS = {
    'kicad': [ 'kicad', 'kicad-cli' ],
    'eeschema': [ 'eeschema' ],
    'pcbnew': [ 'pcbnew' ],
    'gerbview': [ 'gerbview' ],
    'pagelayout_editor': [ 'pl_editor' ],
    'pcb_calculator': [ 'pcb_calculator' ],
}

# the kiface modules: the directory, and the stock name of the program they belong to
KIFACES = {
    'eeschema': 'eeschema',
    'pcbnew': 'pcbnew',
    'gerbview': 'gerbview',
    'cvpcb': 'cvpcb',
    'pagelayout_editor': 'pl_editor',
    'pcb_calculator': 'pcb_calculator',
}


# programs are .exe files on Windows
EXECUTABLE_SUFFIX = '.exe' if sys.platform == 'win32' else ''


def program_name( stock_name ):
    name = { 'kicad': 'kictium', 'kicad-cli': 'kictium-cli' }.get( stock_name, 'kictium-' + stock_name )
    return name + EXECUTABLE_SUFFIX


def kiface_name( stock_name, is_kictium = True ):
    return ( '_kictium-' if is_kictium else '_' ) + stock_name + '.kiface'


def main():
    parser = argparse.ArgumentParser( description = __doc__ )
    parser.add_argument( '--build-dir', required = True )
    arguments = parser.parse_args()

    failures = []

    def is_file( directory, name ):
        return os.path.isfile( os.path.join( arguments.build_dir, directory, name ) )

    for directory, stock_names in PROGRAMS.items():
        for stock_name in stock_names:
            wanted = program_name( stock_name )

            if not is_file( directory, wanted ):
                failures.append( '%s/%s was not built' % ( directory, wanted ) )

            # the stock name must not be there beside it
            if is_file( directory, stock_name + EXECUTABLE_SUFFIX ):
                failures.append( '%s/%s is here, and every program is named for Kictium' % ( directory, stock_name ) )

    for directory, stock_name in KIFACES.items():
        wanted = kiface_name( stock_name )

        if not is_file( directory, wanted ):
            failures.append( '%s/%s was not built' % ( directory, wanted ) )

        stock = kiface_name( stock_name, False )

        if is_file( directory, stock ):
            failures.append( '%s/%s is here, and every kiface module is named for Kictium' % ( directory, stock ) )

    if failures:
        for failure in failures:
            print( 'FAIL: ' + failure )

        return 1

    print( 'ok: the programs and the kiface modules are named for Kictium' )
    return 0


if __name__ == '__main__':
    sys.exit( main() )
