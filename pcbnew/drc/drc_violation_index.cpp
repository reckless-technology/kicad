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

#include "drc_violation_index.h"

#include <board.h>
#include <pcb_marker.h>
#include <drc/rule_editor/drc_rule_kinds.h>
#include <drc/rule_editor/drc_rule_view.h>


DRC_VIOLATION_INDEX::DRC_VIOLATION_INDEX( const BOARD* aBoard, bool aIncludeExcluded )
{
    Rebuild( aBoard, aIncludeExcluded );
}


void DRC_VIOLATION_INDEX::Rebuild( const BOARD* aBoard, bool aIncludeExcluded )
{
    m_markers.clear();
    m_byItem.clear();

    if( !aBoard )
        return;

    for( PCB_MARKER* marker : aBoard->Markers() )
    {
        if( !RecordOf( marker ) || ( marker->IsExcluded() && !aIncludeExcluded ) )
            continue;

        m_markers.push_back( marker );

        for( const KIID& id : RecordOf( marker )->GetIDs() )
        {
            if( id == niluuid )
                continue;

            std::vector<PCB_MARKER*>& markers = m_byItem[id];

            // A violation between two objects of one id (an item against itself) is listed once
            if( markers.empty() || markers.back() != marker )
                markers.push_back( marker );
        }
    }
}


const std::vector<PCB_MARKER*>& DRC_VIOLATION_INDEX::MarkersFor( const KIID& aItemId ) const
{
    static const std::vector<PCB_MARKER*> none;

    auto it = m_byItem.find( aItemId );
    return it == m_byItem.end() ? none : it->second;
}


std::shared_ptr<DRC_ITEM> DRC_VIOLATION_INDEX::RecordOf( const PCB_MARKER* aMarker )
{
    return aMarker ? std::dynamic_pointer_cast<DRC_ITEM>( aMarker->GetRCItem() ) : nullptr;
}


int DRC_VIOLATION_INDEX::ResolveRuleRow( const DRC_RULE_IDENTITY& aIdentity, int aViolationCode,
                                         const DRC_RULE_VIEW& aView )
{
    const DRC_RULE_KIND*             kind = DRC_RULE_KINDS::ForViolationCode( aViolationCode );
    const std::vector<DRC_RULE_ROW>& rows = aView.Rows();

    for( size_t row = 0; row < rows.size(); ++row )
    {
        const DRC_RULE_ROW& candidate = rows[row];

        switch( aIdentity.m_kind )
        {
        case DRC_RULE_IDENTITY::KIND::CUSTOM_RULE:
            // A rule is named once in its file; its kind may differ from the code's (a rule can set several
            // constraints), so the kind is not compared.
            if( candidate.m_source == DRC_RULE_ROW_SOURCE::DOCUMENT_RULE && candidate.m_name == aIdentity.m_name )
                return static_cast<int>( row );

            break;

        case DRC_RULE_IDENTITY::KIND::NET_CLASS:
            if( kind && candidate.m_source == DRC_RULE_ROW_SOURCE::NET_CLASS && candidate.m_kind == kind->m_id
                && candidate.m_netClassName == aIdentity.m_name )
            {
                return static_cast<int>( row );
            }

            break;

        case DRC_RULE_IDENTITY::KIND::BOARD_DEFAULT:
            if( kind && candidate.m_source == DRC_RULE_ROW_SOURCE::BOARD_DEFAULT && candidate.m_kind == kind->m_id )
                return static_cast<int>( row );

            break;

        default: return -1;
        }
    }

    return -1;
}
