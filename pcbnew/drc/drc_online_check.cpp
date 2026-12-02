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

#include <drc/drc_online_check.h>

#include <algorithm>
#include <map>

#include <board.h>
#include <board_design_settings.h>
#include <drc/drc_check_settings.h>
#include <drc/drc_engine.h>
#include <drc/drc_exclusion.h>
#include <drc/drc_item.h>
#include <drc/rule_editor/drc_rule_kinds.h>
#include <footprint.h>
#include <lset.h>
#include <pcb_marker.h>
#include <pcb_track.h>
#include <zone.h>


bool DRC_ONLINE_PENDING::IsRelevant( const BOARD_ITEM* aItem )
{
    if( !aItem )
        return false;

    switch( aItem->Type() )
    {
    case PCB_FOOTPRINT_T:
    case PCB_PAD_T:
    case PCB_TRACE_T:
    case PCB_ARC_T:
    case PCB_VIA_T:
    case PCB_ZONE_T: return true;

    case PCB_SHAPE_T:
    case PCB_TEXT_T:
    case PCB_TEXTBOX_T:
    case PCB_FIELD_T: return ( aItem->GetLayerSet() & LSET::AllCuMask() ).any();

    default: return false;
    }
}


bool DRC_ONLINE_PENDING::AddEdit( const std::vector<BOARD_ITEM*>& aAdded, const std::vector<BOARD_ITEM*>& aRemoved,
                                  const std::vector<BOARD_ITEM*>& aChanged )
{
    std::vector<BOARD_ITEM*> relevant;

    for( const std::vector<BOARD_ITEM*>* list : { &aAdded, &aRemoved, &aChanged } )
    {
        for( BOARD_ITEM* item : *list )
        {
            if( IsRelevant( item ) )
                relevant.push_back( item );
        }
    }

    if( relevant.empty() )
        return false;

    // The scope builds the footprints' children; its ids are every id a violation of the edit can name
    DRC_ITEM_SCOPE scope( relevant );

    m_ids.insert( scope.GetIds().begin(), scope.GetIds().end() );

    for( BOARD_ITEM* item : relevant )
        m_rootIds.insert( item->m_Uuid );

    return true;
}


void DRC_ONLINE_PENDING::Merge( const DRC_ONLINE_PENDING& aOther )
{
    m_isWholeBoard = m_isWholeBoard || aOther.m_isWholeBoard;
    m_ids.insert( aOther.m_ids.begin(), aOther.m_ids.end() );
    m_rootIds.insert( aOther.m_rootIds.begin(), aOther.m_rootIds.end() );
}


void DRC_ONLINE_PENDING::Clear()
{
    m_isWholeBoard = false;
    m_ids.clear();
    m_rootIds.clear();
}


wxString DRC_ONLINE_PROGRESS::GetPhaseText() const
{
    std::lock_guard<std::mutex> lock( m_mutex );
    return m_phaseText;
}


double DRC_ONLINE_PROGRESS::GetFraction() const
{
    std::lock_guard<std::mutex> lock( m_mutex );

    double inPhase = m_currentProgress;

    if( m_maxProgress > 0 )
        inPhase = std::max( inPhase, static_cast<double>( m_progressCount ) / m_maxProgress );

    return std::clamp( ( m_phase + std::clamp( inPhase, 0.0, 1.0 ) ) / std::max( 1, m_numPhases ), 0.0, 1.0 );
}


void DRC_ONLINE_PROGRESS::SetNumPhases( int aNumPhases )
{
    std::lock_guard<std::mutex> lock( m_mutex );
    m_numPhases = std::max( 1, aNumPhases );
}


void DRC_ONLINE_PROGRESS::AddPhases( int aNumPhases )
{
    std::lock_guard<std::mutex> lock( m_mutex );
    m_numPhases += aNumPhases;
}


void DRC_ONLINE_PROGRESS::BeginPhase( int aPhase )
{
    std::lock_guard<std::mutex> lock( m_mutex );
    m_phase = aPhase;
    m_maxProgress = 0;
    m_progressCount = 0;
    m_currentProgress = 0.0;
}


void DRC_ONLINE_PROGRESS::AdvancePhase()
{
    std::lock_guard<std::mutex> lock( m_mutex );
    m_numPhases = std::max( m_numPhases, m_phase + 2 );
    ++m_phase;
    m_maxProgress = 0;
    m_progressCount = 0;
    m_currentProgress = 0.0;
}


void DRC_ONLINE_PROGRESS::AdvancePhase( const wxString& aMessage )
{
    AdvancePhase();
    Report( aMessage );
}


void DRC_ONLINE_PROGRESS::Report( const wxString& aMessage )
{
    std::lock_guard<std::mutex> lock( m_mutex );
    m_phaseText = aMessage;
}


void DRC_ONLINE_PROGRESS::SetCurrentProgress( double aProgress )
{
    std::lock_guard<std::mutex> lock( m_mutex );
    m_currentProgress = aProgress;
}


void DRC_ONLINE_PROGRESS::SetMaxProgress( int aMaxProgress )
{
    std::lock_guard<std::mutex> lock( m_mutex );
    m_maxProgress = aMaxProgress;
}


void DRC_ONLINE_PROGRESS::AdvanceProgress()
{
    std::lock_guard<std::mutex> lock( m_mutex );
    ++m_progressCount;
}


bool DRC_ONLINE_PROGRESS::KeepRefreshing( bool aWait [[maybe_unused]] )
{
    if( m_refreshHandler )
        m_refreshHandler();

    return !m_isCancelled;
}


std::unordered_set<int> DRC_ONLINE_CHECK::OnlineCodes( const BOARD_DESIGN_SETTINGS& aSettings )
{
    std::unordered_set<int> codes;

    for( DRC_RULE_KIND_ID kindId : DRC_CHECK_SETTINGS::OnlineKinds( aSettings ) )
    {
        for( int code : DRC_RULE_KINDS::Get( kindId ).m_violationCodes )
            codes.insert( code );
    }

    return codes;
}


DRC_ONLINE_RESULT DRC_ONLINE_CHECK::Collect( BOARD* aBoard, DRC_ENGINE& aEngine, EDA_UNITS aUnits,
                                             const DRC_ONLINE_PENDING& aPending, const std::unordered_set<int>& aCodes,
                                             DRC_ONLINE_PROGRESS&              aProgress,
                                             const std::function<void( int )>& aOnViolation )
{
    DRC_ONLINE_RESULT result;

    if( aCodes.empty() || aPending.IsEmpty() )
        return result;

    // The scope: the items the edits named that are still on the board.  An item a later commit deleted is not there
    // to be checked, and its markers go below because their violations name its id.
    std::vector<BOARD_ITEM*> scopeItems;

    if( aPending.IsWholeBoard() )
    {
        for( FOOTPRINT* footprint : aBoard->Footprints() )
            scopeItems.push_back( footprint );

        for( PCB_TRACK* track : aBoard->Tracks() )
            scopeItems.push_back( track );

        for( ZONE* zone : aBoard->Zones() )
            scopeItems.push_back( zone );

        for( BOARD_ITEM* drawing : aBoard->Drawings() )
        {
            if( DRC_ONLINE_PENDING::IsRelevant( drawing ) )
                scopeItems.push_back( drawing );
        }
    }
    else
    {
        for( const KIID& id : aPending.GetRootIds() )
        {
            BOARD_ITEM* item = aBoard->ResolveItem( id, true );

            if( item && DRC_ONLINE_PENDING::IsRelevant( item ) )
                scopeItems.push_back( item );
        }
    }

    // The markers of the scope, with what a waiver of each said
    std::unordered_map<std::string, wxString> waivers;

    for( PCB_MARKER* marker : aBoard->Markers() )
    {
        if( marker->GetMarkerType() != MARKER_BASE::MARKER_DRC || !marker->GetRCItem() )
            continue;

        if( !aCodes.contains( marker->GetRCItem()->GetErrorCode() ) )
            continue;

        bool isInScope = aPending.IsWholeBoard();

        if( !isInScope )
        {
            for( const KIID& id : marker->GetRCItem()->GetIDs() )
            {
                if( aPending.GetIds().contains( id ) )
                {
                    isInScope = true;
                    break;
                }
            }
        }

        if( !isInScope )
            continue;

        if( marker->IsExcluded() )
        {
            DRC_EXCLUSION exclusion = DRC_EXCLUSION::FromMarker( *marker );
            waivers[exclusion.GetSortKey()] = exclusion.GetComment();
        }

        result.m_staleMarkers.push_back( marker );
    }

    result.m_wasRun = true;

    std::mutex foundMutex;
    int        count = 0;

    aEngine.SetProgressReporter( &aProgress );
    aEngine.SetViolationHandler(
            [&]( const std::shared_ptr<DRC_ITEM>& aItem, const VECTOR2I& aPos, int aLayer,
                 const std::function<void( PCB_MARKER* )>& aPathGenerator )
            {
                if( !aCodes.contains( aItem->GetErrorCode() ) )
                    return;

                PCB_MARKER* marker = new PCB_MARKER( aItem, aPos, aLayer );
                aPathGenerator( marker );

                std::lock_guard<std::mutex> lock( foundMutex );

                result.m_newMarkers.push_back( marker );
                ++count;

                if( aOnViolation )
                    aOnViolation( count );
            } );

    aEngine.RunScopedTests( aUnits, scopeItems, false, aCodes );

    aEngine.ClearViolationHandler();
    aEngine.SetProgressReporter( nullptr );

    result.m_isIncomplete = aProgress.IsCancelled();
    result.m_violationCount = count;

    for( PCB_MARKER* marker : result.m_newMarkers )
    {
        auto waiver = waivers.find( DRC_EXCLUSION::FromMarker( *marker ).GetSortKey() );

        if( waiver != waivers.end() )
            marker->SetExcluded( true, waiver->second );
    }

    return result;
}


void DRC_ONLINE_CHECK::ApplyToBoard( BOARD* aBoard, DRC_ONLINE_RESULT& aResult )
{
    for( PCB_MARKER* marker : aResult.m_staleMarkers )
        aBoard->Delete( marker );

    for( PCB_MARKER* marker : aResult.m_newMarkers )
        aBoard->Add( marker, ADD_MODE::APPEND );

    aResult.m_staleMarkers.clear();
    aResult.m_newMarkers.clear();
}
