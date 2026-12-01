/*
 * This program source code file is part of KiCad, a free EDA CAD application.
 *
 * Copyright (C) 2014-2015 Jean-Pierre Charras, jp.charras at wanadoo.fr
 * Copyright (C) 2008-2015 Wayne Stambaugh <stambaughw@verizon.net>
 * Copyright The KiCad Developers, see AUTHORS.txt for contributors.
 *
 * This program is free software; you can redistribute it and/or
 * modify it under the terms of the GNU General Public License
 * as published by the Free Software Foundation; either version 2
 * of the License, or (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program.  If not, see <https://www.gnu.org/licenses/>.
 */


#include <executable_names.h>

// clang-format off
#ifdef __WINDOWS__
const wxString KICAD_EXE           ( wxS( KICAD_MANAGER_PROGRAM ".exe" ) );
const wxString KICAD_CLI_EXE       ( wxS( KICAD_CLI_PROGRAM ".exe" ) );
const wxString CVPCB_EXE           ( wxS( KICAD_PROGRAM_PREFIX "cvpcb.exe" ) );
const wxString PCBNEW_EXE          ( wxS( KICAD_PROGRAM_PREFIX "pcbnew.exe" ) );
const wxString EESCHEMA_EXE        ( wxS( KICAD_PROGRAM_PREFIX "eeschema.exe" ) );
const wxString GERBVIEW_EXE        ( wxS( KICAD_PROGRAM_PREFIX "gerbview.exe" ) );
const wxString PCB_CALCULATOR_EXE  ( wxS( KICAD_PROGRAM_PREFIX "pcb_calculator.exe" ) );
const wxString PL_EDITOR_EXE       ( wxS( KICAD_PROGRAM_PREFIX "pl_editor.exe" ) );
#else
const wxString KICAD_EXE           ( wxS( KICAD_MANAGER_PROGRAM ) );
const wxString KICAD_CLI_EXE       ( wxS( KICAD_CLI_PROGRAM ) );
const wxString CVPCB_EXE           ( wxS( KICAD_PROGRAM_PREFIX "cvpcb" ) );
const wxString PCBNEW_EXE          ( wxS( KICAD_PROGRAM_PREFIX "pcbnew" ) );
const wxString EESCHEMA_EXE        ( wxS( KICAD_PROGRAM_PREFIX "eeschema" ) );
const wxString GERBVIEW_EXE        ( wxS( KICAD_PROGRAM_PREFIX "gerbview" ) );
const wxString PCB_CALCULATOR_EXE  ( wxS( KICAD_PROGRAM_PREFIX "pcb_calculator" ) );
const wxString PL_EDITOR_EXE       ( wxS( KICAD_PROGRAM_PREFIX "pl_editor" ) );
#endif
// clang-format on


wxString GetStockProgramName( const wxString& aProgramName )
{
    wxString name = aProgramName.Lower();

    // The Windows program names carry .exe (as KiCad's do), which is not part of the program's name
    if( name.EndsWith( wxS( ".exe" ) ) )
        name.RemoveLast( 4 );

    if( name == wxS( KICAD_MANAGER_PROGRAM ) )
        return wxS( "kicad" );

    if( name == wxS( KICAD_CLI_PROGRAM ) )
        return wxS( "kicad-cli" );

    if( name.StartsWith( wxS( KICAD_PROGRAM_PREFIX ) ) )
        return name.Mid( wxString( wxS( KICAD_PROGRAM_PREFIX ) ).length() );

    return name;
}
