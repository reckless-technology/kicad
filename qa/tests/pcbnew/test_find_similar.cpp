/*
 * This program source code file is part of KiCad, a free EDA CAD application.
 *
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
 * along with this program; if not, you may find one here:
 * http://www.gnu.org/licenses/old-licenses/gpl-2.0.html
 * or you may search the http://www.gnu.org/licenses/ website.
 */

#include <qa_utils/wx_utils/unit_test_utils.h>

#include <board.h>
#include <find_similar.h>
#include <footprint.h>
#include <lib_id.h>
#include <lseq.h>
#include <pad.h>
#include <properties/property_mgr.h>
#include <pcb_track.h>
#include <tools/pcb_find_similar.h>

#include <algorithm>
#include <memory>


namespace
{
/// A small board: two resistors and a capacitor, three tracks, and a via.
struct FIND_SIMILAR_BOARD
{
    FIND_SIMILAR_BOARD()
    {
        footprintR1 = addFootprint( wxS( "R1" ), LIB_ID( wxS( "Resistor_SMD" ), wxS( "R_0603" ) ), F_Cu );
        footprintR2 = addFootprint( wxS( "R2" ), LIB_ID( wxS( "Resistor_SMD" ), wxS( "R_0603" ) ), F_Cu );
        footprintC1 = addFootprint( wxS( "C1" ), LIB_ID( wxS( "Capacitor_SMD" ), wxS( "C_0603" ) ), B_Cu );

        trackFrontThin = addTrack( F_Cu, pcbIUScale.mmToIU( 0.25 ) );
        trackFrontThin2 = addTrack( F_Cu, pcbIUScale.mmToIU( 0.25 ) );
        trackBackThin = addTrack( B_Cu, pcbIUScale.mmToIU( 0.25 ) );
        trackFrontWide = addTrack( F_Cu, pcbIUScale.mmToIU( 0.5 ) );

        via = new PCB_VIA( &board );
        via->SetPosition( VECTOR2I( pcbIUScale.mmToIU( 5 ), pcbIUScale.mmToIU( 5 ) ) );
        board.Add( via );
    }

    FOOTPRINT* addFootprint( const wxString& aReference, const LIB_ID& aId, PCB_LAYER_ID aLayer )
    {
        FOOTPRINT* footprint = new FOOTPRINT( &board );
        footprint->SetReference( aReference );
        footprint->SetFPID( aId );
        footprint->SetLayer( aLayer );
        board.Add( footprint );
        return footprint;
    }

    PCB_TRACK* addTrack( PCB_LAYER_ID aLayer, int aWidth )
    {
        PCB_TRACK* track = new PCB_TRACK( &board );
        track->SetStart( VECTOR2I( 0, 0 ) );
        track->SetEnd( VECTOR2I( pcbIUScale.mmToIU( 10 ), 0 ) );
        track->SetLayer( aLayer );
        track->SetWidth( aWidth );
        board.Add( track );
        return track;
    }

    std::vector<EDA_ITEM*> candidates() { return CollectFindSimilarCandidates( &board ); }

    static bool contains( const std::vector<EDA_ITEM*>& aItems, const EDA_ITEM* aItem )
    {
        return std::find( aItems.begin(), aItems.end(), aItem ) != aItems.end();
    }

    BOARD      board;
    FOOTPRINT* footprintR1 = nullptr;
    FOOTPRINT* footprintR2 = nullptr;
    FOOTPRINT* footprintC1 = nullptr;
    PCB_TRACK* trackFrontThin = nullptr;
    PCB_TRACK* trackFrontThin2 = nullptr;
    PCB_TRACK* trackBackThin = nullptr;
    PCB_TRACK* trackFrontWide = nullptr;
    PCB_VIA*   via = nullptr;
};
} // namespace


BOOST_AUTO_TEST_SUITE( FindSimilar )


BOOST_FIXTURE_TEST_CASE( RowsComeFromThePropertySystem, FIND_SIMILAR_BOARD )
{
    FIND_SIMILAR criteria( trackFrontThin );

    for( const wxString& name : { wxS( "Type" ), wxS( "Layer" ), wxS( "Width" ), wxS( "Start X" ), wxS( "Locked" ) } )
        BOOST_CHECK_MESSAGE( criteria.FindRow( name ), "a track has a row for " << name );

    // The row is the property the track has, not a copy of it
    FIND_SIMILAR::ROW* width = criteria.FindRow( wxS( "Width" ) );
    BOOST_REQUIRE( width );
    BOOST_CHECK( width->m_property == PROPERTY_MANAGER::Instance().GetProperty( trackFrontThin, wxS( "Width" ) ) );

    // A footprint has the footprint's own, which a track does not
    FIND_SIMILAR footprintCriteria( footprintR1 );
    BOOST_CHECK( footprintCriteria.FindRow( wxS( "Reference" ) ) );
    BOOST_CHECK( !criteria.FindRow( wxS( "Reference" ) ) );
}


BOOST_FIXTURE_TEST_CASE( GroupsFollowTheNote, FIND_SIMILAR_BOARD )
{
    FIND_SIMILAR criteria( trackFrontThin );

    const std::pair<wxString, FIND_SIMILAR::GROUP> expected[] = {
        { wxS( "Type" ), FIND_SIMILAR::GROUP::KIND },        { wxS( "Layer" ), FIND_SIMILAR::GROUP::OBJECT_SPECIFIC },
        { wxS( "Width" ), FIND_SIMILAR::GROUP::GRAPHICAL },  { wxS( "Start X" ), FIND_SIMILAR::GROUP::GRAPHICAL },
        { wxS( "Locked" ), FIND_SIMILAR::GROUP::GRAPHICAL },
    };

    for( const auto& [name, group] : expected )
    {
        FIND_SIMILAR::ROW* row = criteria.FindRow( name );

        BOOST_REQUIRE_MESSAGE( row, "a track has a row for " << name );
        BOOST_CHECK_MESSAGE( row->m_group == group, name << " is in the group the note gives it" );
    }
}


BOOST_FIXTURE_TEST_CASE( KindIsPresetToSameAndTheRestToAny, FIND_SIMILAR_BOARD )
{
    FIND_SIMILAR criteria( trackFrontThin );

    for( const FIND_SIMILAR::ROW& row : criteria.Rows() )
    {
        if( row.m_group == FIND_SIMILAR::GROUP::KIND )
            BOOST_CHECK( row.m_mode == FIND_SIMILAR::MODE::SAME );
        else
            BOOST_CHECK( row.m_mode == FIND_SIMILAR::MODE::ANY );
    }

    // Kind alone: every track, and nothing else
    std::vector<EDA_ITEM*> matches = criteria.Filter( candidates() );

    BOOST_CHECK_EQUAL( matches.size(), 4u );

    for( const EDA_ITEM* item : matches )
        BOOST_CHECK( item->Type() == PCB_TRACE_T );
}


BOOST_FIXTURE_TEST_CASE( SameOnALayer, FIND_SIMILAR_BOARD )
{
    FIND_SIMILAR criteria( trackFrontThin );
    criteria.FindRow( wxS( "Layer" ) )->m_mode = FIND_SIMILAR::MODE::SAME;

    std::vector<EDA_ITEM*> matches = criteria.Filter( candidates() );

    BOOST_CHECK_EQUAL( matches.size(), 3u );
    BOOST_CHECK( contains( matches, trackFrontThin ) );
    BOOST_CHECK( contains( matches, trackFrontThin2 ) );
    BOOST_CHECK( contains( matches, trackFrontWide ) );
    BOOST_CHECK( !contains( matches, trackBackThin ) );
}


BOOST_FIXTURE_TEST_CASE( DifferentOnAWidth, FIND_SIMILAR_BOARD )
{
    FIND_SIMILAR criteria( trackFrontThin );
    criteria.FindRow( wxS( "Width" ) )->m_mode = FIND_SIMILAR::MODE::DIFFERENT;

    std::vector<EDA_ITEM*> matches = criteria.Filter( candidates() );

    BOOST_CHECK_EQUAL( matches.size(), 1u );
    BOOST_CHECK( contains( matches, trackFrontWide ) );
}


BOOST_FIXTURE_TEST_CASE( SameAndDifferentTogether, FIND_SIMILAR_BOARD )
{
    // Thin tracks, on a layer other than the template's
    FIND_SIMILAR criteria( trackFrontThin );
    criteria.FindRow( wxS( "Width" ) )->m_mode = FIND_SIMILAR::MODE::SAME;
    criteria.FindRow( wxS( "Layer" ) )->m_mode = FIND_SIMILAR::MODE::DIFFERENT;

    std::vector<EDA_ITEM*> matches = criteria.Filter( candidates() );

    BOOST_REQUIRE_EQUAL( matches.size(), 1u );
    BOOST_CHECK( matches.front() == trackBackThin );
}


BOOST_FIXTURE_TEST_CASE( AnyIgnoresTheRow, FIND_SIMILAR_BOARD )
{
    FIND_SIMILAR criteria( trackFrontThin );

    criteria.FindRow( wxS( "Width" ) )->m_mode = FIND_SIMILAR::MODE::SAME;
    BOOST_CHECK_EQUAL( criteria.Filter( candidates() ).size(), 3u );

    criteria.FindRow( wxS( "Width" ) )->m_mode = FIND_SIMILAR::MODE::ANY;
    BOOST_CHECK_EQUAL( criteria.Filter( candidates() ).size(), 4u );
}


BOOST_FIXTURE_TEST_CASE( FootprintsByLibraryLink, FIND_SIMILAR_BOARD )
{
    FIND_SIMILAR criteria( footprintR1 );

    BOOST_REQUIRE( criteria.FindRow( wxS( "Library Link" ) ) );

    criteria.FindRow( wxS( "Library Link" ) )->m_mode = FIND_SIMILAR::MODE::SAME;

    std::vector<EDA_ITEM*> same = criteria.Filter( candidates() );

    BOOST_CHECK_EQUAL( same.size(), 2u );
    BOOST_CHECK( contains( same, footprintR1 ) );
    BOOST_CHECK( contains( same, footprintR2 ) );

    criteria.FindRow( wxS( "Library Link" ) )->m_mode = FIND_SIMILAR::MODE::DIFFERENT;

    std::vector<EDA_ITEM*> different = criteria.Filter( candidates() );

    BOOST_REQUIRE_EQUAL( different.size(), 1u );
    BOOST_CHECK( different.front() == footprintC1 );
}


BOOST_FIXTURE_TEST_CASE( AnyKindMatchesAcrossKinds, FIND_SIMILAR_BOARD )
{
    // Layer Same with the kind left open finds every kind of object on the front copper layer
    FIND_SIMILAR criteria( trackFrontThin );
    criteria.FindRow( wxS( "Type" ) )->m_mode = FIND_SIMILAR::MODE::ANY;
    criteria.FindRow( wxS( "Layer" ) )->m_mode = FIND_SIMILAR::MODE::SAME;

    std::vector<EDA_ITEM*> matches = criteria.Filter( candidates() );

    BOOST_CHECK( contains( matches, trackFrontThin ) );
    BOOST_CHECK( contains( matches, footprintR1 ) );
    BOOST_CHECK( contains( matches, footprintR2 ) );
    BOOST_CHECK( !contains( matches, footprintC1 ) );
    BOOST_CHECK( !contains( matches, trackBackThin ) );
}


BOOST_FIXTURE_TEST_CASE( AnObjectWithoutTheRowsPropertyIsNeitherSameNorDifferent, FIND_SIMILAR_BOARD )
{
    // A footprint has no track width, so it can be neither the same nor different in it
    FIND_SIMILAR criteria( trackFrontThin );
    criteria.FindRow( wxS( "Type" ) )->m_mode = FIND_SIMILAR::MODE::ANY;
    criteria.FindRow( wxS( "Width" ) )->m_mode = FIND_SIMILAR::MODE::DIFFERENT;

    BOOST_CHECK( !criteria.Matches( footprintR1 ) );

    criteria.FindRow( wxS( "Width" ) )->m_mode = FIND_SIMILAR::MODE::SAME;

    BOOST_CHECK( !criteria.Matches( footprintR1 ) );
}


BOOST_FIXTURE_TEST_CASE( TheCandidatesIncludeWhatSitsInsideFootprints, FIND_SIMILAR_BOARD )
{
    PAD* pad = new PAD( footprintR1 );
    footprintR1->Add( pad );

    std::vector<EDA_ITEM*> all = candidates();

    BOOST_CHECK( contains( all, pad ) );
    BOOST_CHECK( contains( all, footprintR1->GetField( FIELD_T::REFERENCE ) ) );
    BOOST_CHECK( contains( all, via ) );
}


BOOST_AUTO_TEST_SUITE_END()
