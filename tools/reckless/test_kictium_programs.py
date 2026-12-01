#!/usr/bin/env python3
"""
Test the names of the programs and the kiface modules a build tree holds.

Every program is named kictium-* (the project manager is kictium, the command-line program kictium-cli) and its
kiface modules _kictium-*.kiface (.dll on Windows), and none of the tree has the stock KiCad names
(docs/reckless/kictium-release.md, decision 2).  The tree is the one the build wrote, so this runs after a build and
tests what was built, not what CMake was told.

Usage: test_kictium_programs.py --build-dir <build tree>
"""

import argparse
import os
import platform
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


# kiface modules are .dll files on Windows, where CMake's KIFACE_SUFFIX is the shared-module suffix,
# and .kiface elsewhere
KIFACE_SUFFIX = '.dll' if sys.platform == 'win32' else '.kiface'


def kiface_name( stock_name, is_kictium = True ):
    return ( '_kictium-' if is_kictium else '_' ) + stock_name + KIFACE_SUFFIX


# On macOS the build writes every program into an application bundle, and every kiface module into the containing
# bundle's PlugIns directory, so the flat <directory>/<name> the other platforms use is not where they are.
IS_MACOS = ( platform.system() == 'Darwin' )

# the bundle the project manager and the kiface modules are in, for a Kictium build and for a stock KiCad one
BUNDLE = 'Kictium.app'
STOCK_BUNDLE = 'KiCad.app'


def program_path( directory, name, is_kictium = True ):
    if not IS_MACOS:
        return os.path.join( directory, name )

    # the project manager and the command-line program share the containing bundle; every other program has its own
    if directory == 'kicad':
        bundle = BUNDLE if is_kictium else STOCK_BUNDLE
    else:
        bundle = name + '.app'

    return os.path.join( directory, bundle, 'Contents', 'MacOS', name )


def kiface_path( directory, name ):
    if not IS_MACOS:
        return os.path.join( directory, name )

    return os.path.join( 'kicad', BUNDLE, 'Contents', 'PlugIns', name )


def main():
    parser = argparse.ArgumentParser( description = __doc__ )
    parser.add_argument( '--build-dir', required = True )
    arguments = parser.parse_args()

    failures = []

    def is_file( relative_path ):
        return os.path.isfile( os.path.join( arguments.build_dir, relative_path ) )

    for directory, stock_names in PROGRAMS.items():
        for stock_name in stock_names:
            wanted = program_path( directory, program_name( stock_name ) )

            if not is_file( wanted ):
                failures.append( '%s was not built' % wanted )

            # the stock name must not be there beside it
            stock = program_path( directory, stock_name + EXECUTABLE_SUFFIX, False )

            if is_file( stock ):
                failures.append( '%s is here, and every program is named for Kictium' % stock )

    for directory, stock_name in KIFACES.items():
        wanted = kiface_path( directory, kiface_name( stock_name ) )

        if not is_file( wanted ):
            failures.append( '%s was not built' % wanted )

        stock = kiface_path( directory, kiface_name( stock_name, False ) )

        if is_file( stock ):
            failures.append( '%s is here, and every kiface module is named for Kictium' % stock )

    if failures:
        for failure in failures:
            print( 'FAIL: ' + failure )

        return 1

    print( 'ok: the programs and the kiface modules are named for Kictium' )
    return 0


if __name__ == '__main__':
    sys.exit( main() )
