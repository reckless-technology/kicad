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

/**
 * Altium-style polygon pours (#298): what "Modified" means, the counts the Tools > Polygon Pours captions show, and
 * shelving and restoring through a save and a reload.
 */

#include <qa_utils/wx_utils/unit_test_utils.h>

#include <board.h>
#include <pcbnew_utils/board_file_utils.h>
#include <project/project_local_settings.h>
#include <settings/settings_manager.h>
#include <zone.h>
#include <zone_pour_state.h>

#include <filesystem>
#include <fstream>
#include <memory>


namespace
{

/// A copper pour on \a aLayer with a square outline, as if it had been placed and poured.
ZONE* addPour( BOARD& aBoard, PCB_LAYER_ID aLayer, int aOffset, bool aIsPoured )
{
    ZONE* zone = new ZONE( &aBoard );

    zone->SetLayer( aLayer );
    zone->SetZoneName( wxString::Format( wxS( "Pour %d" ), aOffset ) );
    zone->AppendCorner( VECTOR2I( aOffset, 0 ), -1 );
    zone->AppendCorner( VECTOR2I( aOffset + 1000000, 0 ), -1 );
    zone->AppendCorner( VECTOR2I( aOffset + 1000000, 1000000 ), -1 );
    zone->AppendCorner( VECTOR2I( aOffset, 1000000 ), -1 );
    zone->SetNeedRefill( false );
    zone->SetIsFilled( aIsPoured );

    aBoard.Add( zone );
    return zone;
}

} // namespace


BOOST_AUTO_TEST_SUITE( PolygonPours )


BOOST_AUTO_TEST_CASE( ModifiedIsNeedsRefillOrNeverPoured )
{
    BOARD board;
    ZONE* pour = addPour( board, F_Cu, 0, true );

    BOOST_CHECK( POLYGON_POURS::IsPour( *pour ) );
    BOOST_CHECK( !POLYGON_POURS::IsModified( *pour ) );

    // a change of the outline or of the settings sets the flag the zone already has
    pour->SetNeedRefill( true );
    BOOST_CHECK( POLYGON_POURS::IsModified( *pour ) );

    pour->SetNeedRefill( false );
    pour->SetThermalReliefGap( pour->GetThermalReliefGap() + 1000 );
    BOOST_CHECK_MESSAGE( POLYGON_POURS::IsModified( *pour ), "a settings change makes the pour modified" );

    // a pour that has never been poured is modified, and a fill (which clears both) makes it clean again
    ZONE* fresh = addPour( board, B_Cu, 5000000, false );
    BOOST_CHECK( POLYGON_POURS::IsModified( *fresh ) );

    fresh->SetIsFilled( true );
    fresh->SetNeedRefill( false );
    BOOST_CHECK( !POLYGON_POURS::IsModified( *fresh ) );
}


BOOST_AUTO_TEST_CASE( RuleAreasAndTeardropsAreNotPours )
{
    BOARD board;
    ZONE* keepout = addPour( board, F_Cu, 0, false );
    keepout->SetIsRuleArea( true );

    ZONE* teardrop = addPour( board, F_Cu, 2000000, false );
    teardrop->SetTeardropAreaType( TEARDROP_TYPE::TD_VIAPAD );

    ZONE* graphicLayer = addPour( board, F_SilkS, 4000000, false );

    BOOST_CHECK( !POLYGON_POURS::IsPour( *keepout ) );
    BOOST_CHECK( !POLYGON_POURS::IsPour( *teardrop ) );
    BOOST_CHECK( !POLYGON_POURS::IsPour( *graphicLayer ) );
    BOOST_CHECK_EQUAL( POLYGON_POURS::Count( board ).m_all, 0 );
}


BOOST_AUTO_TEST_CASE( CountsFollowTheStateOfThePours )
{
    BOARD board;
    ZONE* first = addPour( board, F_Cu, 0, true );
    ZONE* second = addPour( board, F_Cu, 2000000, true );
    ZONE* third = addPour( board, B_Cu, 4000000, false );

    std::vector<ZONE*>    selected = { first, third };
    POLYGON_POURS::COUNTS counts = POLYGON_POURS::Count( board, &selected );

    BOOST_CHECK_EQUAL( counts.m_all, 3 );
    BOOST_CHECK_EQUAL( counts.m_shelvable, 3 );
    BOOST_CHECK_EQUAL( counts.m_shelved, 0 );
    BOOST_CHECK_EQUAL( counts.m_modified, 1 );
    BOOST_CHECK_EQUAL( counts.m_selected, 2 );

    BOOST_CHECK_EQUAL( POLYGON_POURS::ShelveCaption( counts ), wxString( wxS( "S&helve 3 Polygon(s)" ) ) );
    BOOST_CHECK_EQUAL( POLYGON_POURS::RestoreCaption( counts ), wxString( wxS( "R&estore 0 Shelved Polygon(s)" ) ) );
    BOOST_CHECK_EQUAL( POLYGON_POURS::RepourAllCaption( counts ), wxString( wxS( "Repour &All 3 Polygon(s)" ) ) );
    BOOST_CHECK_EQUAL( POLYGON_POURS::RepourSelectedCaption( counts ),
                       wxString( wxS( "&Repour Selected 2 Polygon(s)" ) ) );
    BOOST_CHECK_EQUAL( POLYGON_POURS::RepourModifiedCaption( counts ),
                       wxString( wxS( "Repour M&odified 1 Polygon(s)" ) ) );

    POLYGON_POURS::Shelve( *second );
    counts = POLYGON_POURS::Count( board, &selected );

    BOOST_CHECK_EQUAL( counts.m_all, 3 );
    BOOST_CHECK_EQUAL( counts.m_shelvable, 2 );
    BOOST_CHECK_EQUAL( counts.m_shelved, 1 );
    BOOST_CHECK_EQUAL( POLYGON_POURS::ShelveCaption( counts ), wxString( wxS( "S&helve 2 Polygon(s)" ) ) );
    BOOST_CHECK_EQUAL( POLYGON_POURS::RestoreCaption( counts ), wxString( wxS( "R&estore 1 Shelved Polygon(s)" ) ) );

    // a shelved pour is neither selected for a repour nor modified
    selected.push_back( second );
    BOOST_CHECK_EQUAL( POLYGON_POURS::Count( board, &selected ).m_selected, 2 );
    BOOST_CHECK( !POLYGON_POURS::IsModified( *second ) );
}


BOOST_AUTO_TEST_CASE( ShelveHidesAndUnfillsAndRestoreBringsThemBackModified )
{
    BOARD board;
    ZONE* pour = addPour( board, F_Cu, 0, true );

    POLYGON_POURS::Shelve( *pour );

    BOOST_CHECK( pour->IsShelved() );
    BOOST_CHECK( !pour->IsFilled() );
    BOOST_CHECK_EQUAL( pour->Outline()->OutlineCount(), 1 );

    POLYGON_POURS::Restore( *pour );

    BOOST_CHECK( !pour->IsShelved() );
    BOOST_CHECK( !pour->IsFilled() );
    BOOST_CHECK( POLYGON_POURS::IsModified( *pour ) );
    BOOST_CHECK_EQUAL( pour->Outline()->OutlineCount(), 1 );

    // an undo step copies the zone, and the copy keeps the state
    POLYGON_POURS::Shelve( *pour );
    ZONE copy( *pour );
    BOOST_CHECK( copy.IsShelved() );
}


BOOST_AUTO_TEST_CASE( ShelvedStateSurvivesASaveAndAReload )
{
    const std::filesystem::path directory = std::filesystem::temp_directory_path() / "kictium_shelved_pours";
    std::filesystem::remove_all( directory );
    std::filesystem::create_directories( directory );

    BOARD          board;
    ZONE*          kept = addPour( board, F_Cu, 0, true );
    ZONE*          shelved = addPour( board, B_Cu, 2000000, true );
    const wxString shelvedId = shelved->m_Uuid.AsString();

    POLYGON_POURS::Shelve( *shelved );

    // the project's local settings keep which pours are shelved
    const std::filesystem::path projectPath = directory / "shelved.kicad_pro";

    {
        std::ofstream projectFile( projectPath );
        projectFile << R"({ "meta": { "filename": "shelved.kicad_pro", "version": 3 } })";
    }

    {
        SETTINGS_MANAGER settingsManager;
        BOOST_REQUIRE( settingsManager.LoadProject( wxString::FromUTF8( projectPath.string() ) ) );

        PROJECT_LOCAL_SETTINGS& settings = settingsManager.Prj().GetLocalSettings();
        settings.m_ShelvedPours = POLYGON_POURS::ShelvedIds( board );
        BOOST_REQUIRE( settings.SaveToFile( wxString::FromUTF8( directory.string() ), true ) );
        settingsManager.UnloadProject( &settingsManager.Prj(), false );
    }

    // the board file holds both pours: the shelved one unfilled, its outline whole
    const std::filesystem::path boardPath = directory / "shelved.kicad_pcb";
    KI_TEST::DumpBoardToFile( board, boardPath );

    std::unique_ptr<BOARD> reloaded = KI_TEST::ReadBoardFromFileOrStream( boardPath.string() );
    BOOST_REQUIRE( reloaded );
    BOOST_REQUIRE_EQUAL( reloaded->Zones().size(), 2u );

    for( ZONE* zone : reloaded->Zones() )
        BOOST_CHECK( !zone->IsShelved() ); // not in the board file

    SETTINGS_MANAGER reloadManager;
    BOOST_REQUIRE( reloadManager.LoadProject( wxString::FromUTF8( projectPath.string() ) ) );

    const std::vector<wxString> loadedIds = reloadManager.Prj().GetLocalSettings().m_ShelvedPours;
    BOOST_REQUIRE_EQUAL( loadedIds.size(), 1u );
    BOOST_CHECK_EQUAL( loadedIds[0], shelvedId );

    POLYGON_POURS::ApplyShelvedIds( *reloaded, loadedIds );

    int shelvedCount = 0;

    for( ZONE* zone : reloaded->Zones() )
    {
        if( zone->m_Uuid == kept->m_Uuid )
        {
            BOOST_CHECK( !zone->IsShelved() );
        }
        else
        {
            BOOST_CHECK( zone->IsShelved() );
            BOOST_CHECK( !zone->IsFilled() );
            BOOST_CHECK_EQUAL( zone->Outline()->OutlineCount(), 1 );
            ++shelvedCount;
        }
    }

    BOOST_CHECK_EQUAL( shelvedCount, 1 );
    BOOST_CHECK_EQUAL( POLYGON_POURS::Count( *reloaded ).m_shelved, 1 );

    std::filesystem::remove_all( directory );
}


BOOST_AUTO_TEST_SUITE_END()
