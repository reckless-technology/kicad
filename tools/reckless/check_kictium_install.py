#!/usr/bin/env python3
"""
The co-install check: a Kictium package and a KiCad package installed side by side.

Both packages are installed (cmake --install) into prefixes of their own, Kictium from a build of this tree and KiCad
from an unmodified KiCad source tree built and installed the same way.  Then:

  0. the package carries the source offer, the third-party license list and the library notice;
  1. the two file sets share no path (relative to the prefix, so the same holds when both go into one /usr), and
     nothing the Kictium prefix holds is a stock KiCad program, kiface, share directory or icon name;
  2. with --run, the Kictium install works from where it was installed: kictium-cli reports its version and exports
     from a schematic and a board (which loads the eeschema and pcbnew kiface modules by their own names), every
     program starts under a private Xvfb with a scratch home and has its kiface mapped, and each is stopped by its pid.

Usage: check_kictium_install.py --kictium-prefix <dir> --kicad-prefix <dir> [--run] [--list <file>]
"""

import argparse
import os
import re
import shutil
import signal
import subprocess
import sys
import tempfile
import time

# the stock file names that nothing in a Kictium package may have
STOCK_PROGRAMS = ( 'kicad', 'kicad-cli', 'eeschema', 'pcbnew', 'gerbview', 'pl_editor', 'pcb_calculator', 'bitmap2component' )


def list_files( prefix ):
    """Every file, symlink and directory under the prefix, relative to it, with a trailing / on a directory."""
    found = set()

    for directory, subdirectories, names in os.walk( prefix ):
        relative = os.path.relpath( directory, prefix )

        for name in names:
            found.add( os.path.normpath( os.path.join( relative, name ) ) )

        for name in subdirectories:
            path = os.path.join( directory, name )

            # a symlink to a directory is a file for this purpose
            if os.path.islink( path ):
                found.add( os.path.normpath( os.path.join( relative, name ) ) )
            else:
                found.add( os.path.normpath( os.path.join( relative, name ) ) + '/' )

    found.discard( './' )
    found.discard( '.' )
    return found


def check_disjoint( kictium_files, kicad_files ):
    failures = []
    shared_files = sorted( path for path in kictium_files & kicad_files if not path.endswith( '/' ) )

    for path in shared_files:
        failures.append( 'both packages install %s' % path )

    # a directory may be shared (bin/, share/, lib/) but never a directory that is a package's own: the data directory
    # under share and the library directory under lib are named for the product
    for path in sorted( kictium_files & kicad_files ):
        if path.endswith( '/' ) and re.fullmatch( r'(share|lib[^/]*|share/doc|lib[^/]*/pkgconfig)/(kicad|kictium)/', path ):
            failures.append( 'both packages install the directory %s' % path )

    return failures


def check_kictium_names( kictium_files ):
    failures = []

    for path in sorted( kictium_files ):
        parts = path.rstrip( '/' ).split( '/' )
        name = parts[-1]

        if parts[0] == 'bin' and len( parts ) == 2 and not name.startswith( ( 'kictium', '_kictium-' ) ):
            failures.append( 'bin/%s is not a kictium program' % name )

        if name in STOCK_PROGRAMS and parts[0] == 'bin':
            failures.append( '%s has the name of a KiCad program' % path )

        if re.fullmatch( r'_(eeschema|pcbnew|gerbview|cvpcb|pl_editor|pcb_calculator)\.kiface', name ):
            failures.append( '%s has the name of a KiCad kiface module' % path )

        if len( parts ) > 1 and parts[0] in ( 'share', 'lib', 'lib64' ) and 'kicad' in parts[1:3] \
                and parts[1] != 'doc':
            failures.append( '%s is in a KiCad directory' % path )

        if path.startswith( 'share/doc/kicad' ):
            failures.append( '%s is in KiCad\'s documentation directory' % path )

    return failures


# the notices every package carries (cmake/KictiumNotices.cmake), relative to the prefix
REQUIRED_NOTICES = (
    ( 'share/doc/kictium/SOURCE-OFFER.txt', 'the GPL source offer' ),
    ( 'share/doc/kictium/THIRD-PARTY-LICENSES.txt', 'the third-party license list' ),
    ( 'share/doc/kictium/LIBRARIES-NOTICE.txt', 'the library notice' ),
    ( 'share/doc/kictium/NOTICE', 'the modification notice' ),
    ( 'share/doc/kictium/LICENSE.GPLv3', 'the GPL text' ),
    ( 'share/doc/kictium/LICENSE.CC-BY-SA-4.0', 'the library license text' ),
    ( 'share/kictium/LIBRARIES-NOTICE.txt', 'the library notice beside the stock libraries' ),
)


def check_notices( prefix, kictium_files ):
    failures = []

    for path, description in REQUIRED_NOTICES:
        if path not in kictium_files:
            failures.append( '%s (%s) is not installed' % ( path, description ) )
        elif os.path.getsize( os.path.join( prefix, path ) ) == 0:
            failures.append( '%s (%s) is empty' % ( path, description ) )

    listing = os.path.join( prefix, 'share/doc/kictium/THIRD-PARTY-LICENSES.txt' )

    if os.path.isfile( listing ):
        with open( listing, encoding = 'utf-8' ) as handle:
            text = handle.read()

        for component in ( 'wxWidgets', 'Boost', 'OpenCascade' ):
            if component not in text:
                failures.append( 'THIRD-PARTY-LICENSES.txt does not name %s' % component )

        # every license file the list points into third-party/ is installed
        for relative in re.findall( r'License text: (third-party/\S+),', text ):
            if 'share/doc/kictium/' + relative not in kictium_files:
                failures.append( 'the list names %s, which is not installed' % relative )

    return failures


# -- the run -----------------------------------------------------------------------------------------------------------

def run( command, **keywords ):
    return subprocess.run( command, stdout = subprocess.PIPE, stderr = subprocess.STDOUT, timeout = 600, **keywords )


def mapped_modules( pid ):
    try:
        with open( '/proc/%d/maps' % pid, 'r' ) as handle:
            return set( re.findall( r'(\S+\.(?:kiface|so[.\d]*))$', handle.read(), re.MULTILINE ) )
    except OSError:
        return set()


def check_run( prefix, work ):
    failures = []
    bin_dir = os.path.join( prefix, 'bin' )
    home = os.path.join( work, 'home' )
    os.makedirs( home )
    environment = {
        'PATH': os.environ.get( 'PATH', '' ), 'HOME': home,
        'XDG_CONFIG_HOME': os.path.join( home, '.config' ), 'XDG_CACHE_HOME': os.path.join( home, '.cache' ),
        'XDG_DATA_HOME': os.path.join( home, '.local', 'share' ), 'LANG': 'C.UTF-8', 'LC_ALL': 'C.UTF-8',
    }

    demo = os.path.join( work, 'pic_programmer' )
    shutil.copytree( os.path.join( prefix, 'share', 'kictium', 'demos', 'pic_programmer' ), demo )

    cli = os.path.join( bin_dir, 'kictium-cli' )
    result = run( [ cli, 'version', '--format', 'about' ], env = environment )
    text = result.stdout.decode( errors = 'replace' )

    if result.returncode != 0 or 'Kictium' not in text:
        failures.append( 'kictium-cli version failed (%d): %s' % ( result.returncode, text[:300] ) )
    else:
        print( 'kictium-cli version: ' + text.splitlines()[0] )

    # These two jobs load the schematic and the board kiface modules, by their own names, from the install
    for arguments, output in ( ( [ 'sch', 'export', 'svg', '-o', os.path.join( work, 'sch-out' ),
                                  os.path.join( demo, 'pic_programmer.kicad_sch' ) ], 'sch-out' ),
                                ( [ 'pcb', 'export', 'svg', '--layers', 'F.Cu', '-o',
                                    os.path.join( work, 'pcb.svg' ),
                                    os.path.join( demo, 'pic_programmer.kicad_pcb' ) ], 'pcb.svg' ) ):
        result = run( [ cli ] + arguments, env = environment )

        if result.returncode != 0 or not os.path.exists( os.path.join( work, output ) ):
            failures.append( 'kictium-cli %s failed (%d): %s' % ( ' '.join( arguments[:2] ), result.returncode,
                                                                   result.stdout.decode( errors = 'replace' )[-400:] ) )
        else:
            print( 'kictium-cli %s %s: ok' % ( arguments[0], arguments[1] ) )

    if shutil.which( 'Xvfb' ) is None or shutil.which( 'xdotool' ) is None:
        print( 'Xvfb or xdotool is missing: the programs were not started' )
        return failures

    # the programs, each with the kiface module it has to have loaded (the manager has none until an editor opens)
    programs = ( ( 'kictium-pcbnew', os.path.join( demo, 'pic_programmer.kicad_pcb' ), '_kictium-pcbnew.kiface' ),
                 ( 'kictium-eeschema', os.path.join( demo, 'pic_programmer.kicad_sch' ), '_kictium-eeschema.kiface' ),
                 ( 'kictium-gerbview', None, '_kictium-gerbview.kiface' ),
                 ( 'kictium-pl_editor', None, '_kictium-pl_editor.kiface' ),
                 ( 'kictium-pcb_calculator', None, '_kictium-pcb_calculator.kiface' ),
                 ( 'kictium', os.path.join( demo, 'pic_programmer.kicad_pro' ), None ) )

    display = ':%d' % ( 90 + os.getpid() % 100 )
    xvfb = subprocess.Popen( [ 'Xvfb', display, '-screen', '0', '1600x1000x24', '-nolisten', 'tcp' ],
                             stdout = subprocess.DEVNULL, stderr = subprocess.DEVNULL )
    environment['DISPLAY'] = display
    environment['GDK_BACKEND'] = 'x11'
    time.sleep(2)

    try:
        for program, argument, kiface in programs:
            command = [ os.path.join( bin_dir, program ) ] + ( [ argument ] if argument else [] )
            log = open( os.path.join( work, program + '.log' ), 'wb' )
            process = subprocess.Popen( command, env = environment, stdin = subprocess.DEVNULL, stdout = log,
                                        stderr = subprocess.STDOUT, cwd = work )
            deadline = time.time() + 90
            up = False

            while time.time() < deadline and process.poll() is None:
                windows = subprocess.run( [ 'xdotool', 'search', '--onlyvisible', '--pid', str( process.pid ) ],
                                          env = environment, stdout = subprocess.PIPE, stderr = subprocess.DEVNULL )

                if windows.stdout.strip() and ( kiface is None or any( kiface in m for m in mapped_modules( process.pid ) ) ):
                    up = True
                    break

                time.sleep( 1 )

            exited = process.poll()

            if exited is None:
                process.send_signal( signal.SIGTERM )

                try:
                    process.wait( 20 )
                except subprocess.TimeoutExpired:
                    process.kill()

            log.close()

            if not up:
                failures.append( '%s did not come up with a window%s (exit %s)' % (
                        program, ' and its kiface %s' % kiface if kiface else '', exited ) )
            else:
                print( '%s: started, window up%s, stopped' % ( program, ', %s loaded' % kiface if kiface else '' ) )
    finally:
        xvfb.terminate()
        xvfb.wait()

    return failures


def main():
    parser = argparse.ArgumentParser( description = __doc__ )
    parser.add_argument( '--kictium-prefix', required = True )
    parser.add_argument( '--kicad-prefix', required = True )
    parser.add_argument( '--run', action = 'store_true' )
    parser.add_argument( '--list', help = 'write the two file lists beside this name (.kictium, .kicad)' )
    arguments = parser.parse_args()

    kictium_files = list_files( arguments.kictium_prefix )
    kicad_files = list_files( arguments.kicad_prefix )

    if arguments.list:
        for suffix, files in ( ( '.kictium', kictium_files ), ( '.kicad', kicad_files ) ):
            with open( arguments.list + suffix, 'w' ) as handle:
                handle.write( '\n'.join( sorted( files ) ) + '\n' )

    count = lambda files: sum( 1 for path in files if not path.endswith( '/' ) )
    print( 'the Kictium package has %d files, the KiCad package %d' % ( count( kictium_files ), count( kicad_files ) ) )

    failures = check_disjoint( kictium_files, kicad_files ) + check_kictium_names( kictium_files ) \
        + check_notices( arguments.kictium_prefix, kictium_files )
    print( 'files in common: %d' % len( [ p for p in kictium_files & kicad_files if not p.endswith( '/' ) ] ) )

    if arguments.run and not failures:
        work = tempfile.mkdtemp( prefix = 'kictium-install-check-' )

        try:
            failures += check_run( arguments.kictium_prefix, work )
        finally:
            shutil.rmtree( work, ignore_errors = True )

    for failure in failures[:60]:
        print( 'FAIL: ' + failure )

    if len( failures ) > 60:
        print( '... and %d more' % ( len( failures ) - 60 ) )

    print( 'co-install check: ' + ( 'FAILED' if failures else 'passed' ) )
    return 1 if failures else 0


if __name__ == '__main__':
    sys.exit( main() )
