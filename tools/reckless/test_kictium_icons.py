#!/usr/bin/env python3
"""
Test that the committed Kictium icons are complete and well formed, so a build needs no Inkscape.

It reads resources/kictium/ as tools/reckless/kictium_icons.py writes it: every PNG size is present and has the size in
its name, the .ico holds the six Windows sizes, the .icns holds well-formed entries, and the small-size art exists.

Usage: test_kictium_icons.py [--source <kicad source tree>]
"""

import argparse
import struct
import sys
from pathlib import Path

SIZES = [ 16, 24, 32, 48, 64, 128, 256, 512 ]
ICO_SIZES = [ 16, 24, 32, 48, 64, 256 ]
PNG_SIGNATURE = b'\x89PNG\r\n\x1a\n'


def png_size( data ):
    assert data[:8] == PNG_SIGNATURE, 'not a PNG'
    return struct.unpack( '>II', data[16:24] )


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument( '--source', type = Path, default = Path( __file__ ).resolve().parents[2] )
    kictium = parser.parse_args().source / 'resources' / 'kictium'
    problems = []

    for size in SIZES:
        path = kictium / 'png' / f'kictium-kicad-{size}.png'
        if not path.is_file():
            problems.append( f'missing {path.name}' )
        elif png_size( path.read_bytes() ) != ( size, size ):
            problems.append( f'{path.name} is not {size} x {size}' )

    if png_size( ( kictium / 'png' / 'kictium-splash.png' ).read_bytes() ) != ( 620, 300 ):
        problems.append( 'kictium-splash.png is not 620 x 300' )

    ico = ( kictium / 'windows' / 'kictium-kicad.ico' ).read_bytes()
    reserved, kind, count = struct.unpack( '<HHH', ico[:6] )
    if ( reserved, kind ) != ( 0, 1 ) or count != len( ICO_SIZES ):
        problems.append( 'kictium-kicad.ico has the wrong header or entry count' )
    else:
        found = []
        for index in range( count ):
            width, _, _, _, _, _, length, offset = struct.unpack( '<BBBBHHII', ico[6 + 16 * index:22 + 16 * index] )
            found.append( png_size( ico[offset:offset + length] )[0] )
            if ( width or 256 ) != found[-1]:
                problems.append( 'an .ico directory entry disagrees with its image' )
        if sorted( found ) != ICO_SIZES:
            problems.append( f'kictium-kicad.ico holds {sorted( found )}, not {ICO_SIZES}' )

    icns = ( kictium / 'macos' / 'kictium-kicad.icns' ).read_bytes()
    if icns[:4] != b'icns' or struct.unpack( '>I', icns[4:8] )[0] != len( icns ):
        problems.append( 'kictium-kicad.icns has a bad header or length' )
    else:
        position, codes = 8, []
        while position < len( icns ):
            code, length = icns[position:position + 4], struct.unpack( '>I', icns[position + 4:position + 8] )[0]
            png_size( icns[position + 8:position + length] )
            codes.append( code.decode() )
            position += length
        for needed in ( 'ic07', 'ic08', 'ic09', 'ic10' ):
            if needed not in codes:
                problems.append( f'kictium-kicad.icns lacks {needed}' )

    if not ( kictium / 'kictium-small.svg' ).is_file():
        problems.append( 'kictium-small.svg is missing' )

    for problem in problems:
        print( 'FAIL:', problem )
    if not problems:
        print( 'The Kictium icons are complete.' )
    return 1 if problems else 0


if __name__ == '__main__':
    sys.exit( main() )
