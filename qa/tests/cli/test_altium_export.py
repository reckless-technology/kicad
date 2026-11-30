#
# This program source code file is part of KiCad, a free EDA CAD application.
#
# Copyright The KiCad Developers, see AUTHORS.txt for contributors.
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

"""
Tests for the Altium Designer export: `sch export altium`, `pcb export altium` and `project export altium`.

The round trip is read back through Kictium's own importer (`import` of the written .PrjPcb): the schematic's netlist
and the board's pad-to-net connectivity must be the same as the original's. Nothing here has been opened in Altium
Designer itself.
"""

import os
import re
from pathlib import Path

import pytest
import utils
from conftest import KiTestFixture


DEMO_DIRECTORY = Path( __file__ ).resolve().parents[3] / "demos" / "pic_programmer"


def read_sexpr( text: str ):
    """A small s-expression reader: lists of strings and lists"""
    tokens = re.findall( r'\(|\)|"(?:[^"\\]|\\.)*"|[^\s()"]+', text )
    position = 0

    def parse():
        nonlocal position
        token = tokens[position]
        position += 1

        if token == "(":
            items = []

            while tokens[position] != ")":
                items.append( parse() )

            position += 1
            return items

        return token[1:-1] if token.startswith( '"' ) else token

    return parse()


def board_connectivity( board: Path ):
    """The sets of pads (reference, number) that share a net, for the nets of two or more pads"""
    nets = {}

    for footprint in read_sexpr( board.read_text() ):
        if not isinstance( footprint, list ) or footprint[0] != "footprint":
            continue

        reference = None

        for item in footprint:
            if isinstance( item, list ) and item[0] == "property" and item[1] == "Reference":
                reference = item[2]

        for item in footprint:
            if not isinstance( item, list ) or item[0] != "pad":
                continue

            for part in item:
                if isinstance( part, list ) and part[0] == "net":
                    name = part[-1]

                    if name:
                        nets.setdefault( name, set() ).add( ( reference, item[1] ) )

    return { frozenset( pads ) for pads in nets.values() if len( pads ) > 1 }


def netlist_connectivity( netlist: Path ):
    """The sets of pins (reference, number) that share a net, for the nets of two or more pins"""
    nets = {}
    name = None

    for line in netlist.read_text().splitlines():
        found = re.search( r'<net code="\d+" name="([^"]*)"', line )

        if found:
            name = found.group( 1 )
            nets[name] = set()

        found = re.search( r'<node ref="([^"]*)" pin="([^"]*)"', line )

        if found and name is not None:
            nets[name].add( ( found.group( 1 ), found.group( 2 ) ) )

    return { frozenset( pins ) for pins in nets.values() if len( pins ) > 1 }


def export_netlist( kitest: KiTestFixture, schematic: Path, output: Path ):
    command = [ utils.kicad_cli(), "sch", "export", "netlist", "--format", "kicadxml", "-o", str( output ),
                str( schematic ) ]
    _, stderr, return_code = utils.run_and_capture( command )
    assert return_code == 0, stderr
    return netlist_connectivity( output )


class TestAltiumExportHelp:
    def test_help( self, kitest: KiTestFixture ):
        for scope in ( "sch", "pcb", "project" ):
            stdout, _, return_code = utils.run_and_capture( [ utils.kicad_cli(), scope, "export", "altium", "--help" ] )
            assert return_code == 0
            assert "Altium" in stdout


class TestAltiumExportErrors:
    def test_missing_input_is_an_error( self, kitest: KiTestFixture ):
        output = kitest.get_output_path( "cli/altium_export/missing/" )
        _, _, return_code = utils.run_and_capture( [ utils.kicad_cli(), "project", "export", "altium", "-o",
                                                     str( output ), "/nonexistent/none.kicad_pro" ] )
        assert return_code != 0


class TestAltiumExportRoundTrip:
    def test_project_round_trip( self, kitest: KiTestFixture ):
        """Export pic_programmer, import the .PrjPcb again, and compare the netlist and the board's connectivity"""
        output = kitest.get_output_path( "cli/altium_export/project/" )
        exported = output / "altium"
        imported = output / "imported" / "round_trip.kicad_pro"

        stdout, stderr, return_code = utils.run_and_capture(
                [ utils.kicad_cli(), "project", "export", "altium", "-o", str( exported ),
                  str( DEMO_DIRECTORY / "pic_programmer.kicad_pro" ) ] )
        assert return_code == 0, stderr

        for name in ( "pic_programmer.PrjPcb", "pic_programmer.SchDoc", "pic_programmer.PcbDoc",
                      "pic_programmer.SchLib", "pic_programmer.PcbLib" ):
            assert ( exported / name ).stat().st_size > 0, name

        # The project lists the documents and the libraries
        project_text = ( exported / "pic_programmer.PrjPcb" ).read_text()

        for name in ( "SchDoc", "PcbDoc", "SchLib", "PcbLib" ):
            assert "DocumentPath=pic_programmer." + name in project_text


        imported.parent.mkdir( parents = True, exist_ok = True )
        _, stderr, return_code = utils.run_and_capture(
                [ utils.kicad_cli(), "import", "-o", str( imported ), str( exported / "pic_programmer.PrjPcb" ) ] )
        assert return_code == 0, stderr

        original_netlist = export_netlist( kitest, DEMO_DIRECTORY / "pic_programmer.kicad_sch", output / "original.xml" )
        imported_netlist = export_netlist( kitest, imported.with_suffix( ".kicad_sch" ), output / "imported.xml" )
        assert original_netlist, "the original has no nets?"
        assert imported_netlist == original_netlist

        original_board = board_connectivity( DEMO_DIRECTORY / "pic_programmer.kicad_pcb" )
        imported_board = board_connectivity( imported.with_suffix( ".kicad_pcb" ) )
        assert original_board, "the original board has no nets?"
        assert imported_board == original_board

    def test_halves_are_listed_once( self, kitest: KiTestFixture ):
        """The schematic and the board exports of one directory share one project; running one again changes nothing"""
        output = kitest.get_output_path( "cli/altium_export/halves/" )

        def run( scope, extension ):
            _, stderr, return_code = utils.run_and_capture(
                    [ utils.kicad_cli(), scope, "export", "altium", "-o", str( output ),
                      str( DEMO_DIRECTORY / ( "pic_programmer." + extension ) ) ] )
            assert return_code == 0, stderr

        run( "sch", "kicad_sch" )
        run( "pcb", "kicad_pcb" )
        first = ( output / "pic_programmer.PrjPcb" ).read_text()
        run( "pcb", "kicad_pcb" )
        run( "sch", "kicad_sch" )
        second = ( output / "pic_programmer.PrjPcb" ).read_text()

        for text in ( first, second ):
            assert text.count( "DocumentPath=pic_programmer.PcbDoc" ) == 1
            assert text.count( "DocumentPath=pic_programmer.SchDoc" ) == 1

        assert sorted( re.findall( r"DocumentPath=(.*)", first ) ) == sorted( re.findall( r"DocumentPath=(.*)", second ) )
