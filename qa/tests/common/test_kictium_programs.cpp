/*
 * This program source code file is part of KiCad, a free EDA CAD application.
 *
 * Copyright The KiCad Developers, see AUTHORS.txt for contributors.
 *
 * This program is free software: you can redistribute it and/or modify it
 * under the terms of the GNU General Public License as published by the
 * Free Software Foundation, either version 3 of the License, or (at your
 * option) any later version.
 *
 * This program is distributed in the hope that it will be useful, but
 * WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
 * General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program.  If not, see <https://www.gnu.org/licenses/>.
 */

/**
 * @file test_kictium_programs.cpp
 * The names of the programs and of the kiface modules they load, with KICTIUM_BRANDING on and off.  With the option off
 * every name is the stock KiCad one.  With it on, every program is named kictium-*, so that a Kictium package and a
 * KiCad package can be installed side by side (docs/reckless/kictium-release.md, decision 2).
 */

#include <qa_utils/wx_utils/unit_test_utils.h>

#include <config.h>
#include <executable_names.h>
#include <paths.h>
#include <pgm_base.h>

#include <wx/filename.h>

#include <cstring>


BOOST_AUTO_TEST_SUITE( KictiumPrograms )


BOOST_AUTO_TEST_CASE( ProgramNames )
{
#if defined( KICTIUM_BRANDING )
    BOOST_CHECK_EQUAL( KICAD_EXE.ToStdString(), "kictium" );
    BOOST_CHECK_EQUAL( KICAD_CLI_EXE.ToStdString(), "kictium-cli" );
    BOOST_CHECK_EQUAL( EESCHEMA_EXE.ToStdString(), "kictium-eeschema" );
    BOOST_CHECK_EQUAL( PCBNEW_EXE.ToStdString(), "kictium-pcbnew" );
    BOOST_CHECK_EQUAL( GERBVIEW_EXE.ToStdString(), "kictium-gerbview" );
    BOOST_CHECK_EQUAL( PL_EDITOR_EXE.ToStdString(), "kictium-pl_editor" );
    BOOST_CHECK_EQUAL( PCB_CALCULATOR_EXE.ToStdString(), "kictium-pcb_calculator" );
    BOOST_CHECK_EQUAL( CVPCB_EXE.ToStdString(), "kictium-cvpcb" );
#else
    BOOST_CHECK_EQUAL( KICAD_EXE.ToStdString(), "kicad" );
    BOOST_CHECK_EQUAL( KICAD_CLI_EXE.ToStdString(), "kicad-cli" );
    BOOST_CHECK_EQUAL( EESCHEMA_EXE.ToStdString(), "eeschema" );
    BOOST_CHECK_EQUAL( PCBNEW_EXE.ToStdString(), "pcbnew" );
    BOOST_CHECK_EQUAL( GERBVIEW_EXE.ToStdString(), "gerbview" );
    BOOST_CHECK_EQUAL( PL_EDITOR_EXE.ToStdString(), "pl_editor" );
    BOOST_CHECK_EQUAL( PCB_CALCULATOR_EXE.ToStdString(), "pcb_calculator" );
    BOOST_CHECK_EQUAL( CVPCB_EXE.ToStdString(), "cvpcb" );
#endif
}


BOOST_AUTO_TEST_CASE( KifaceModulesAreNamedForTheProduct )
{
    // A kiface's file name is KIFACE_PREFIX and the stock name of its program, and lives beside the programs
#if defined( KICTIUM_BRANDING )
    BOOST_CHECK_EQUAL( std::string( KIFACE_PREFIX ), "_kictium-" );
#else
    BOOST_CHECK_EQUAL( std::string( KIFACE_PREFIX ), "_" );
#endif
}


BOOST_AUTO_TEST_CASE( ExecutableNamesCarryTheProgramPrefix )
{
    // Every editor starts with the prefix, and only the project manager is the bare product name
    for( const wxString* name :
         { &CVPCB_EXE, &PCBNEW_EXE, &EESCHEMA_EXE, &GERBVIEW_EXE, &PCB_CALCULATOR_EXE, &PL_EDITOR_EXE } )
    {
        BOOST_CHECK_MESSAGE( name->StartsWith( wxString::FromAscii( KICAD_PROGRAM_PREFIX ) ), *name );
    }
}


BOOST_AUTO_TEST_CASE( StockNamesFromProgramNames )
{
    // The code that decides what a program is goes by the stock names, whatever this build calls the program
    BOOST_CHECK_EQUAL( GetStockProgramName( KICAD_EXE ).ToStdString(), "kicad" );
    BOOST_CHECK_EQUAL( GetStockProgramName( KICAD_CLI_EXE ).ToStdString(), "kicad-cli" );
    BOOST_CHECK_EQUAL( GetStockProgramName( EESCHEMA_EXE ).ToStdString(), "eeschema" );
    BOOST_CHECK_EQUAL( GetStockProgramName( PCBNEW_EXE ).ToStdString(), "pcbnew" );
    BOOST_CHECK_EQUAL( GetStockProgramName( PCB_CALCULATOR_EXE ).ToStdString(), "pcb_calculator" );
    BOOST_CHECK_EQUAL( GetStockProgramName( PL_EDITOR_EXE ).ToStdString(), "pl_editor" );

    // The case does not matter, and a name that is not a program of this build comes back as it is
    BOOST_CHECK_EQUAL( GetStockProgramName( wxS( "Something-Else" ) ).ToStdString(), "something-else" );
    BOOST_CHECK_EQUAL( GetStockProgramName( wxS( "pythonw" ) ).ToStdString(), "pythonw" );

#if defined( KICTIUM_BRANDING )
    BOOST_CHECK_EQUAL( GetStockProgramName( wxS( "KICTIUM-Pcbnew" ) ).ToStdString(), "pcbnew" );
    BOOST_CHECK_EQUAL( GetStockProgramName( wxS( "kictium" ) ).ToStdString(), "kicad" );
#else
    // Without the option the names are not renamed: kictium-pcbnew is not a program of this build
    BOOST_CHECK_EQUAL( GetStockProgramName( wxS( "kictium-pcbnew" ) ).ToStdString(), "kictium-pcbnew" );
#endif
}


BOOST_AUTO_TEST_CASE( InstallDirectoryName )
{
    // The directory a package installs its data under (share/<name>), which two packages must not share
#if defined( KICTIUM_BRANDING )
    BOOST_CHECK_EQUAL( wxString( KICAD_INSTALL_DIR_NAME ).ToStdString(), "kictium" );
    BOOST_CHECK_EQUAL( wxString( KICAD_BUNDLE_NAME_STR ).ToStdString(), "Kictium" );
#else
    BOOST_CHECK_EQUAL( wxString( KICAD_INSTALL_DIR_NAME ).ToStdString(), "kicad" );
    BOOST_CHECK_EQUAL( wxString( KICAD_BUNDLE_NAME_STR ).ToStdString(), "KiCad" );
#endif

    // and the data, documentation and plug-in directories the build was configured with end in it
    for( const char* path : { KICAD_DATA, KICAD_DOCS, KICAD_LIBRARY_DATA } )
    {
        BOOST_CHECK_MESSAGE( wxString::FromUTF8( path ).EndsWith( KICAD_INSTALL_DIR_NAME ), path );
    }
}


BOOST_AUTO_TEST_CASE( DesktopIdsFollowTheProgramNames )
{
#if defined( __WXGTK__ ) && defined( KICAD_DESKTOP_APP_NAME )
    // Whatever the program is called in this build, its launcher id is the one of its stock name
    BOOST_CHECK_EQUAL( PGM_BASE::DesktopAppIdForProgram( EESCHEMA_EXE ),
                       PGM_BASE::DesktopAppIdForProgram( wxS( "eeschema" ) ) );
    BOOST_CHECK_EQUAL( PGM_BASE::DesktopAppIdForProgram( KICAD_EXE ),
                       PGM_BASE::DesktopAppIdForProgram( wxS( "kicad" ) ) );
    BOOST_CHECK( !PGM_BASE::DesktopAppIdForProgram( KICAD_EXE ).IsEmpty() );
    BOOST_CHECK( PGM_BASE::DesktopAppIdForProgram( KICAD_CLI_EXE ).IsEmpty() );

#if defined( KICTIUM_BRANDING )
    BOOST_CHECK_EQUAL( PGM_BASE::DesktopAppIdForProgram( KICAD_EXE ), wxS( "com.recklesstechnology.kictium" ) );
    BOOST_CHECK_EQUAL( PGM_BASE::DesktopAppIdForProgram( PCBNEW_EXE ), wxS( "com.recklesstechnology.kictium.pcbnew" ) );
    BOOST_CHECK_EQUAL( PGM_BASE::DesktopAppIdForProgram( PCB_CALCULATOR_EXE ),
                       wxS( "com.recklesstechnology.kictium.pcbcalculator" ) );
#else
    BOOST_CHECK_EQUAL( PGM_BASE::DesktopAppIdForProgram( KICAD_EXE ), wxS( "org.kicad.kicad" ) );
#endif
#endif
}


BOOST_AUTO_TEST_SUITE_END()
