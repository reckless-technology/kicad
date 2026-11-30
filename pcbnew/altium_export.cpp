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

#include "altium_export.h"

#include <board.h>
#include <footprint.h>
#include <io/altium/altium_project_file.h>
#include <lib_id.h>
#include <pcb_io/altium/altium_pcbdoc_writer.h>
#include <pcb_io/altium/altium_pcblib_writer.h>

#include <ki_exception.h>

#include <wx/filename.h>

#include <exception>
#include <set>


ALTIUM_EXPORT_REPORT ExportBoardToAltium( BOARD& aBoard, const wxString& aDirectory, const wxString& aProjectName )
{
    ALTIUM_EXPORT_REPORT report;
    report.m_directory = aDirectory;

    wxFileName boardFile( aDirectory, aProjectName, wxS( "PcbDoc" ) );
    wxFileName libraryFile( aDirectory, aProjectName, wxS( "PcbLib" ) );
    wxFileName projectFile( aDirectory, aProjectName, wxS( "PrjPcb" ) );

    ALTIUM_PCBDOC_WRITER boardWriter;
    boardWriter.Write( boardFile.GetFullPath(), aBoard );
    report.AddFile( boardFile.GetFullPath() );
    report.AddLosses( boardWriter.GetLosses(), wxS( "PcbDoc" ) );

    // The footprints the board uses, once each by name: the library of the design
    std::vector<const FOOTPRINT*> footprints;
    std::set<wxString>            names;

    for( const FOOTPRINT* footprint : aBoard.Footprints() )
    {
        wxString name = footprint->GetFPID().GetLibItemName();

        if( names.insert( name.Lower() ).second )
            footprints.push_back( footprint );
    }

    // The board is a document of the project whatever happens to its library: the project lists it before the library
    // is tried
    std::vector<wxString> documents = { boardFile.GetFullName() };

    if( !footprints.empty() )
    {
        try
        {
            ALTIUM_PCBLIB_WRITER libraryWriter;
            libraryWriter.Write( libraryFile.GetFullPath(), footprints );
            report.AddFile( libraryFile.GetFullPath() );
            report.AddLosses( libraryWriter.GetLosses(), wxS( "PcbLib" ) );
            documents.push_back( libraryFile.GetFullName() );
        }
        catch( const std::exception& )
        {
            // Counted as a loss of the library, so the summary says so; the file may be partly written
            if( libraryFile.FileExists() )
                wxRemoveFile( libraryFile.GetFullPath() );
            report.m_losses[wxS( "PcbLib: the footprint library could not be written" )]++;
        }
    }

    ALTIUM_PROJECT_FILE::AddDocuments( projectFile.GetFullPath(), documents );
    return report;
}


ALTIUM_EXPORT_REPORT ExportFootprintsToAltium( const std::vector<const FOOTPRINT*>& aFootprints,
                                               const wxString&                      aFilePath )
{
    ALTIUM_EXPORT_REPORT report;
    report.m_directory = wxFileName( aFilePath ).GetPath();

    ALTIUM_PCBLIB_WRITER writer;
    writer.Write( aFilePath, aFootprints );
    report.AddFile( aFilePath );
    report.AddLosses( writer.GetLosses(), wxS( "PcbLib" ) );
    return report;
}
