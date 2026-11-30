#!/usr/bin/env python3
"""
Test the names of the programs and the kiface modules a build tree holds.

A build with KICTIUM_BRANDING on has every program named kictium-* (the project manager is kictium, the command-line
program kictium-cli) and its kiface modules named _kictium-*.kiface, and none of the stock names; a build with it off has
the stock names and none of Kictium's (docs/reckless/kictium-release.md, decision 2).  The tree is the one the build
wrote, so this runs after a build and tests what was built, not what CMake was told.

Usage: test_kictium_programs.py --build-dir <build tree> --branding ON|OFF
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


def program_name( stock_name, is_branded ):
    if not is_branded:
        return stock_name

    return { 'kicad': 'kictium', 'kicad-cli': 'kictium-cli' }.get( stock_name, 'kictium-' + stock_name )


def kiface_name( stock_name, is_branded ):
    return ( '_kictium-' if is_branded else '_' ) + stock_name + '.kiface'


def main():
    parser = argparse.ArgumentParser( description = __doc__ )
    parser.add_argument( '--build-dir', required = True )
    parser.add_argument( '--branding', required = True, choices = ( 'ON', 'OFF' ) )
    arguments = parser.parse_args()

    is_branded = arguments.branding == 'ON'
    failures = []

    def is_file( directory, name ):
        return os.path.isfile( os.path.join( arguments.build_dir, directory, name ) )

    for directory, stock_names in PROGRAMS.items():
        for stock_name in stock_names:
            wanted = program_name( stock_name, is_branded )

            if not is_file( directory, wanted ):
                failures.append( '%s/%s was not built' % ( directory, wanted ) )

            # a program that has a name in both builds must not be there under the other build's name
            other = program_name( stock_name, not is_branded )

            if other != wanted and is_file( directory, other ):
                failures.append( '%s/%s is here, and this build is branding %s' % ( directory, other,
                                                                                      arguments.branding ) )

    for directory, stock_name in KIFACES.items():
        wanted = kiface_name( stock_name, is_branded )

        if not is_file( directory, wanted ):
            failures.append( '%s/%s was not built' % ( directory, wanted ) )

        other = kiface_name( stock_name, not is_branded )

        if is_file( directory, other ):
            failures.append( '%s/%s is here, and this build is branding %s' % ( directory, other, arguments.branding ) )

    # the programs of one build have one prefix: every file that starts with kictium is a Kictium one, and an OFF
    # build has none
    for directory in sorted( set( list( PROGRAMS ) + list( KIFACES ) ) ):
        path = os.path.join( arguments.build_dir, directory )

        if not os.path.isdir( path ):
            continue

        for name in os.listdir( path ):
            if not is_branded and 'kictium' in name.lower() and os.path.isfile( os.path.join( path, name ) ) \
                    and not name.endswith( ( '.cmake', '.ninja', '.txt', '.json' ) ):
                failures.append( '%s/%s is named for Kictium in a build without KICTIUM_BRANDING' % ( directory, name ) )

    if failures:
        for failure in failures:
            print( 'FAIL: ' + failure )

        return 1

    print( 'ok: the programs and the kiface modules are named for KICTIUM_BRANDING %s' % arguments.branding )
    return 0


if __name__ == '__main__':
    sys.exit( main() )
