/*
 * This program source code file is part of KiCad, a free EDA CAD application.
 *
 * Copyright The KiCad Developers, see AUTHORS.txt for contributors.
 *
 * This program is free software; you can redistribute it and/or
 * modify it under the terms of the GNU General Public License
 * as published by the Free Software Foundation; either version 3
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

#include "command_export_altium.h"

#include <cli/exit_codes.h>
#include <io/altium/altium_export_report.h>
#include <jobs/job_export_altium.h>
#include <kiway.h>
#include <macros.h>
#include <wildcards_and_files_ext.h>

#include <wx/crt.h>
#include <wx/filename.h>
#include <wx/intl.h>


CLI::EXPORT_ALTIUM_COMMAND::EXPORT_ALTIUM_COMMAND( SCOPE aScope ) :
        COMMAND( "altium" ),
        m_scope( aScope )
{
    addCommonArgs( true, true, IO_TYPE::FILE, IO_TYPE::DIRECTORY );

    switch( aScope )
    {
    case SCOPE::SCHEMATIC:
        m_argParser.add_description( UTF8STDSTR( _( "Export a schematic as Altium Designer files: a project "
                                                    "(.PrjPcb), a .SchDoc for each sheet and a .SchLib of the "
                                                    "symbols used. What cannot be kept is reported as warnings on "
                                                    "stderr." ) ) );
        break;
    case SCOPE::BOARD:
        m_argParser.add_description( UTF8STDSTR( _( "Export a board as Altium Designer files: a .PcbDoc and a "
                                                    ".PcbLib of the footprints used, listed in the project "
                                                    "(.PrjPcb). What cannot be kept is reported as warnings on "
                                                    "stderr." ) ) );
        break;
    case SCOPE::PROJECT:
        m_argParser.add_description( UTF8STDSTR( _( "Export the project's schematic and board as an Altium "
                                                    "Designer project with its libraries. The input is the "
                                                    ".kicad_pro file. What cannot be kept is reported as "
                                                    "warnings on stderr." ) ) );
        break;
    }
}


int CLI::EXPORT_ALTIUM_COMMAND::doPerform( KIWAY& aKiway )
{
    wxFileName input( m_argInput );
    wxString   directory = m_argOutput;

    if( directory.IsEmpty() )
    {
        wxFileName defaultDirectory( input.GetPath(), wxEmptyString );
        defaultDirectory.AppendDir( input.GetName() + wxS( "-altium" ) );
        directory = defaultDirectory.GetPath();
    }

    wxFileName schematic( input );
    wxFileName board( input );

    if( m_scope == SCOPE::PROJECT )
    {
        schematic.SetExt( FILEEXT::KiCadSchematicFileExtension );
        board.SetExt( FILEEXT::KiCadPcbFileExtension );
    }

    if( !input.FileExists() )
    {
        wxFprintf( stderr, _( "Input file does not exist or is not accessible: %s\n" ), m_argInput );
        return EXIT_CODES::ERR_INVALID_INPUT_FILE;
    }

    ALTIUM_EXPORT_REPORT report;
    report.m_directory = directory;

    // The schematic first: it makes the project file, and the board adds itself to it
    auto run = [&]( KIWAY::FACE_T aFace, JOB_EXPORT_ALTIUM& aJob, const wxFileName& aFile ) -> int
    {
        aJob.m_filename = aFile.GetFullPath();
        aJob.m_projectName = input.GetName();
        aJob.SetConfiguredOutputPath( directory );

        int exitCode = aKiway.ProcessJob( aFace, &aJob );

        if( exitCode == EXIT_CODES::SUCCESS )
            report.Merge( aJob.m_report );

        return exitCode;
    };

    int exitCode = EXIT_CODES::SUCCESS;

    if( m_scope == SCOPE::SCHEMATIC || ( m_scope == SCOPE::PROJECT && schematic.FileExists() ) )
    {
        JOB_EXPORT_SCH_ALTIUM job;
        exitCode = run( KIWAY::FACE_SCH, job, m_scope == SCOPE::SCHEMATIC ? input : schematic );
    }

    if( exitCode == EXIT_CODES::SUCCESS
        && ( m_scope == SCOPE::BOARD || ( m_scope == SCOPE::PROJECT && board.FileExists() ) ) )
    {
        JOB_EXPORT_PCB_ALTIUM job;
        exitCode = run( KIWAY::FACE_PCB, job, m_scope == SCOPE::BOARD ? input : board );
    }

    if( exitCode != EXIT_CODES::SUCCESS )
        return exitCode;

    if( report.m_filesWritten.empty() )
    {
        wxFprintf( stderr, _( "The project has no schematic or board file to export\n" ) );
        return EXIT_CODES::ERR_INVALID_INPUT_FILE;
    }

    // What could not be kept is a warning, not a failure
    for( const auto& [reason, count] : report.m_losses )
        wxFprintf( stderr, _( "Warning: %d not kept: %s\n" ), count, reason );

    return EXIT_CODES::SUCCESS;
}
