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

#include <drawing_sheet/ds_data_model.h>
#include <io/altium/altium_project_file.h>
#include <eeschema_settings.h>
#include <project.h>
#include <settings/settings_manager.h>
#include <pgm_base.h>
#include <schematic_settings.h>
#include <lib_symbol.h>
#include <lib_id.h>
#include <ki_exception.h>
#include <sch_screen.h>
#include <sch_sheet_path.h>
#include <sch_symbol.h>
#include <schematic.h>
#include <sch_io/altium/altium_schdoc_writer.h>
#include <sch_io/altium/altium_schlib_writer.h>

#include <wx/filename.h>

#include <map>
#include <memory>
#include <set>
#include <wx/intl.h>


/// What an omission of the sheet writer is called in the report
static wxString omissionName( const std::string& aKind )
{
    static const std::map<std::string, wxString> names = {
        { "image", wxS( "images (not written)" ) },
        { "table", wxS( "tables (not written)" ) },
        { "group", wxS( "groups (not written)" ) },
        { "ruleArea", wxS( "rule areas (not written)" ) },
        { "busToBusEntry", wxS( "bus to bus entries (not written)" ) },
        { "directiveLabel", wxS( "directive labels (not written)" ) },
        { "drawingSheet.image", wxS( "drawing sheet images, such as a logo (not written)" ) },
        { "drawingSheet.shape", wxS( "drawing sheet shapes (not written)" ) },
        { "symbol.withoutLibrarySymbol", wxS( "symbols with no library symbol (not written)" ) },
    };

    auto found = names.find( aKind );
    return found == names.end() ? wxString::FromUTF8( aKind.c_str() ) : found->second;
}


ALTIUM_EXPORT_REPORT ExportSchematicToAltium( SCHEMATIC& aSchematic, const wxString& aDirectory,
                                              const wxString& aProjectName )
{
    ALTIUM_EXPORT_REPORT report;
    report.m_directory = aDirectory;

    SCH_SHEET* root = aSchematic.GetTopLevelSheet();

    if( !root || !root->GetScreen() )
        THROW_IO_ERROR( _( "The schematic has no root sheet" ) );

    wxFileName rootFile( aDirectory, aProjectName, wxS( "SchDoc" ) );
    wxFileName projectFile( rootFile );
    projectFile.SetExt( wxS( "PrjPcb" ) );

    // The project file is made again: the documents of an earlier export that are not schematics stay listed
    std::vector<wxString> keptDocuments;

    for( const wxString& document : ALTIUM_PROJECT_FILE::ReadDocuments( projectFile.GetFullPath() ) )
    {
        wxFileName name( document );

        if( name.GetExt().CmpNoCase( wxS( "SchDoc" ) ) != 0 && name.GetExt().CmpNoCase( wxS( "SchLib" ) ) != 0 )
            keptDocuments.push_back( document );
    }

    // The drawing sheet the design is set up with is what its documents get as their border and title block
    {
        wxString message;

        if( !DS_DATA_MODEL::GetTheInstance().LoadFromName( aSchematic.Settings().m_SchDrawingSheetFileName,
                                                           aSchematic.Project().GetProjectPath(), &aSchematic.Project(),
                                                           { aSchematic.GetEmbeddedFiles() }, &message ) )
        {
            report.AddLosses( std::map<wxString, int>{ { message, 1 } }, wxS( "SchDoc" ) );
        }
    }

    ALTIUM_SCHDOC_WRITER::OPTIONS options;
    options.m_isDrawingSheetWritten = true;

    // KiCad keeps no grid visibility in a schematic: the editor's own setting is the nearest thing the source has
    if( EESCHEMA_SETTINGS* settings = GetAppSettings<EESCHEMA_SETTINGS>( "eeschema" ) )
        options.m_isGridVisible = settings->m_Window.grid.show;

    ALTIUM_SCHDOC_WRITER::OMISSIONS omissions;
    std::vector<wxString>           written =
            ALTIUM_SCHDOC_WRITER( options ).WriteHierarchy( rootFile.GetFullPath(), root, aSchematic, &omissions );

    for( const wxString& file : written )
        report.AddFile( file );

    std::map<wxString, int> named;

    for( const auto& [kind, count] : omissions )
        named[omissionName( kind )] += count;

    report.AddLosses( named, wxS( "SchDoc" ) );

    // The symbols the sheets use, once each: the library of the design
    std::vector<std::unique_ptr<LIB_SYMBOL>> symbols;
    std::set<wxString>                       keys;
    std::set<wxString>                       names;

    for( const SCH_SHEET_PATH& path : aSchematic.Hierarchy() )
    {
        for( SCH_ITEM* item : path.LastScreen()->Items().OfType( SCH_SYMBOL_T ) )
        {
            const SCH_SYMBOL* symbol = static_cast<const SCH_SYMBOL*>( item );

            if( !symbol->GetLibSymbolRef() || !keys.insert( symbol->GetLibId().Format() ).second )
                continue;

            auto     copy = std::make_unique<LIB_SYMBOL>( *symbol->GetLibSymbolRef() );
            wxString name = symbol->GetLibId().GetLibItemName();

            if( !names.insert( name.Lower() ).second )
            {
                name = symbol->GetLibId().GetLibNickname().wx_str() + wxS( "_" ) + name;
                names.insert( name.Lower() );
            }

            copy->SetName( name );
            symbols.push_back( std::move( copy ) );
        }
    }

    std::vector<wxString> documents;

    for( const wxString& file : written )
    {
        wxFileName name( file );

        if( name.GetExt().CmpNoCase( wxS( "PrjPcb" ) ) != 0 )
            documents.push_back( name.GetFullName() );
    }

    if( !symbols.empty() )
    {
        std::vector<const LIB_SYMBOL*> pointers;

        for( const std::unique_ptr<LIB_SYMBOL>& symbol : symbols )
            pointers.push_back( symbol.get() );

        wxFileName libraryFile( rootFile );
        libraryFile.SetExt( wxS( "SchLib" ) );
        ALTIUM_SCHLIB_WRITER().Write( libraryFile.GetFullPath(), pointers );

        report.AddFile( libraryFile.GetFullPath() );
        documents.push_back( libraryFile.GetFullName() );
    }

    ALTIUM_PROJECT_FILE::AddDocuments( projectFile.GetFullPath(), keptDocuments );
    ALTIUM_PROJECT_FILE::AddDocuments( projectFile.GetFullPath(), documents );

    return report;
}


ALTIUM_EXPORT_REPORT ExportSymbolsToAltium( const std::vector<const LIB_SYMBOL*>& aSymbols, const wxString& aFilePath )
{
    ALTIUM_EXPORT_REPORT report;
    report.m_directory = wxFileName( aFilePath ).GetPath();

    ALTIUM_SCHLIB_WRITER().Write( aFilePath, aSymbols );
    report.AddFile( aFilePath );

    return report;
}
