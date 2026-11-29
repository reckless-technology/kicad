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
 * along with this program.  If not, see <https://www.gnu.org/licenses/>.
 */

#include "board_positional_reannotate.h"

#include <algorithm>
#include <cmath>

#include <board.h>
#include <commit.h>
#include <footprint.h>
#include <string_utils.h>
#include <wx/datetime.h>
#include <wx/ffile.h>
#include <wx/filename.h>


wxString PositionalReannotatePrefix( const wxString& aReference )
{
    size_t   firstDigit = aReference.find_first_of( wxS( "0123456789" ) );
    wxString prefix = firstDigit == wxString::npos ? aReference : aReference.Left( firstDigit );

    while( prefix.EndsWith( wxS( "?" ) ) )
        prefix.RemoveLast();

    return prefix;
}


namespace
{
/// A reference that takes part: not empty and not a power symbol or other hidden designator.
bool isRenumberable( const wxString& aReference )
{
    return !aReference.IsEmpty() && !aReference.StartsWith( wxS( "#" ) );
}


bool isInScope( const POSITIONAL_PART& aPart, POSITIONAL_SCOPE aScope )
{
    switch( aScope )
    {
    case POSITIONAL_SCOPE::TOP_THEN_BOTTOM: return true;
    case POSITIONAL_SCOPE::TOP_ONLY: return aPart.isTop;
    case POSITIONAL_SCOPE::BOTTOM_ONLY: return !aPart.isTop;
    case POSITIONAL_SCOPE::SELECTED_ONLY: return aPart.isSelected;
    }

    return false;
}


/// The two sort keys of a part in the order in which a person looks at the side, as in Altium: Y points up, and
/// seen from below X is mirrored. The first is the row or column key and the second orders within it.
struct SORT_KEYS
{
    long long primary;
    long long secondary;
    long long tieBreak; ///< The other axis, so that equal keys order the same way every time
    size_t    index;
};


SORT_KEYS makeKeys( const POSITIONAL_PART& aPart, size_t aIndex, POSITIONAL_ORDER aOrder )
{
    long long x = aPart.isTop ? aPart.position.x : -(long long) aPart.position.x;
    long long y = -(long long) aPart.position.y;

    switch( aOrder )
    {
    case POSITIONAL_ORDER::X_ASCENDING_THEN_Y_DESCENDING: return { x, -y, y, aIndex };
    case POSITIONAL_ORDER::Y_ASCENDING_THEN_X_ASCENDING: return { y, x, x, aIndex };
    case POSITIONAL_ORDER::Y_DESCENDING_THEN_X_ASCENDING: return { -y, x, x, aIndex };
    case POSITIONAL_ORDER::X_ASCENDING_THEN_Y_ASCENDING:
    default: return { x, y, y, aIndex };
    }
}


/// Order the parts of one side: by the primary key, gather parts within the threshold of a row's or column's first
/// part into that row or column, and order each of those by the secondary key.
std::vector<size_t> orderSide( const std::vector<POSITIONAL_PART>& aParts, const std::vector<size_t>& aIndices,
                               POSITIONAL_ORDER aOrder, int aThreshold )
{
    std::vector<SORT_KEYS> keys;

    for( size_t index : aIndices )
        keys.push_back( makeKeys( aParts[index], index, aOrder ) );

    std::stable_sort( keys.begin(), keys.end(),
                      []( const SORT_KEYS& aLeft, const SORT_KEYS& aRight )
                      {
                          if( aLeft.primary != aRight.primary )
                              return aLeft.primary < aRight.primary;

                          return aLeft.index < aRight.index;
                      } );

    std::vector<size_t> ordered;

    for( size_t groupStart = 0; groupStart < keys.size(); )
    {
        size_t groupEnd = groupStart + 1;

        while( groupEnd < keys.size() && keys[groupEnd].primary - keys[groupStart].primary <= aThreshold )
            ++groupEnd;

        std::stable_sort( keys.begin() + groupStart, keys.begin() + groupEnd,
                          []( const SORT_KEYS& aLeft, const SORT_KEYS& aRight )
                          {
                              if( aLeft.secondary != aRight.secondary )
                                  return aLeft.secondary < aRight.secondary;

                              if( aLeft.primary != aRight.primary )
                                  return aLeft.primary < aRight.primary;

                              return aLeft.index < aRight.index;
                          } );

        for( size_t ii = groupStart; ii < groupEnd; ++ii )
            ordered.push_back( keys[ii].index );

        groupStart = groupEnd;
    }

    return ordered;
}
} // namespace


std::vector<POSITIONAL_CHANGE> ComputePositionalReannotation( const std::vector<POSITIONAL_PART>&  aParts,
                                                              const POSITIONAL_REANNOTATE_OPTIONS& aOptions )
{
    std::vector<size_t> topParts;
    std::vector<size_t> bottomParts;
    std::set<wxString>  reserved; // designators nothing else may take: protected locked parts and parts out of scope

    for( size_t index = 0; index < aParts.size(); ++index )
    {
        const POSITIONAL_PART& part = aParts[index];

        if( !isRenumberable( part.reference ) )
            continue;

        if( !isInScope( part, aOptions.scope ) || ( aOptions.isProtectingLocked && part.isLocked ) )
            reserved.insert( part.reference );
        else if( part.isTop )
            topParts.push_back( index );
        else
            bottomParts.push_back( index );
    }

    std::vector<size_t> processing;

    // Name from Position needs no order: each part is named for where it is
    if( aOptions.order == POSITIONAL_ORDER::NAME_FROM_POSITION )
    {
        processing = topParts;
        processing.insert( processing.end(), bottomParts.begin(), bottomParts.end() );
    }
    else
    {
        processing = orderSide( aParts, topParts, aOptions.order, aOptions.comparisonThreshold );

        for( size_t index : orderSide( aParts, bottomParts, aOptions.order, aOptions.comparisonThreshold ) )
            processing.push_back( index );
    }

    std::map<wxString, long>       nextNumber;
    std::vector<POSITIONAL_CHANGE> changes;

    for( size_t index : processing )
    {
        const POSITIONAL_PART& part = aParts[index];
        wxString               prefix = PositionalReannotatePrefix( part.reference );
        wxString               newReference;

        if( aOptions.order == POSITIONAL_ORDER::NAME_FROM_POSITION )
        {
            // The origin is the lower left of the board outline, as in Altium; Y counts up from there
            long long step = std::max( 1, aOptions.nameStep );
            long long columnCount = std::llround( double( part.position.x - aOptions.lowerLeft.x ) / double( step ) );
            long long rowCount = std::llround( double( aOptions.lowerLeft.y - part.position.y ) / double( step ) );

            newReference = wxString::Format( wxS( "%s%03lld_%03lld" ), prefix, std::max( 0LL, columnCount ),
                                             std::max( 0LL, rowCount ) );
        }
        else
        {
            auto next = nextNumber.find( prefix );

            if( next == nextNumber.end() )
            {
                auto override = aOptions.startIndexByPrefix.find( prefix );
                long start = override != aOptions.startIndexByPrefix.end() ? override->second : aOptions.startIndex;
                next = nextNumber.emplace( prefix, start ).first;
            }

            while( reserved.count( wxString::Format( wxS( "%s%ld" ), prefix, next->second ) ) )
                ++next->second;

            newReference = wxString::Format( wxS( "%s%ld" ), prefix, next->second );
            ++next->second;
        }

        if( newReference != part.reference )
            changes.push_back( { index, part.reference, newReference } );
    }

    return changes;
}


wxString PositionalReannotateRecordFileName( const wxString& aBoardName, const wxDateTime& aTime )
{
    int hour = aTime.GetHour();
    int hourOnClock = hour % 12 == 0 ? 12 : hour % 12;

    return wxString::Format( wxS( "%s %02d-%02d-%04d %02d-%02d-%02d %s.WAS" ), aBoardName, (int) aTime.GetMonth() + 1,
                             (int) aTime.GetDay(), (int) aTime.GetYear(), hourOnClock, (int) aTime.GetMinute(),
                             (int) aTime.GetSecond(), hour < 12 ? wxS( "AM" ) : wxS( "PM" ) );
}


std::string PositionalReannotateRecordText( const std::vector<POSITIONAL_CHANGE>& aChanges )
{
    std::vector<const POSITIONAL_CHANGE*> sorted;

    for( const POSITIONAL_CHANGE& change : aChanges )
        sorted.push_back( &change );

    // Grouped by the old prefix, in the order of the old numbers within each group
    std::stable_sort( sorted.begin(), sorted.end(),
                      []( const POSITIONAL_CHANGE* aLeft, const POSITIONAL_CHANGE* aRight )
                      {
                          int byPrefix = PositionalReannotatePrefix( aLeft->oldReference )
                                                 .Cmp( PositionalReannotatePrefix( aRight->oldReference ) );

                          if( byPrefix != 0 )
                              return byPrefix < 0;

                          return StrNumCmp( aLeft->oldReference, aRight->oldReference ) < 0;
                      } );

    std::string text;

    for( const POSITIONAL_CHANGE* change : sorted )
    {
        text += change->oldReference.ToStdString();
        text += ' ';
        text += change->newReference.ToStdString();
        text += "\r\n";
    }

    return text;
}


wxString WritePositionalReannotateRecord( const wxString& aDirectory, const wxString& aBoardName,
                                          const wxDateTime& aTime, const std::vector<POSITIONAL_CHANGE>& aChanges )
{
    wxDateTime time = aTime;

    // Never overwrite a record: a run in the same second as an earlier one takes the next free second
    for( int attempt = 0; attempt < 3600; ++attempt, time += wxTimeSpan::Seconds( 1 ) )
    {
        wxFileName path( aDirectory, PositionalReannotateRecordFileName( aBoardName, time ) );

        if( path.FileExists() )
            continue;

        wxFFile     file( path.GetFullPath(), wxS( "wb" ) );
        std::string text = PositionalReannotateRecordText( aChanges );

        if( !file.IsOpened() || file.Write( text.data(), text.size() ) != text.size() )
            return wxEmptyString;

        return path.GetFullPath();
    }

    return wxEmptyString;
}


std::vector<POSITIONAL_PART> CollectPositionalParts( const BOARD& aBoard, const std::set<const FOOTPRINT*>& aSelected )
{
    std::vector<POSITIONAL_PART> parts;

    for( const FOOTPRINT* footprint : aBoard.Footprints() )
    {
        POSITIONAL_PART part;

        part.reference = footprint->GetReference();
        part.position = footprint->GetPosition();
        part.isTop = !footprint->IsFlipped();
        part.isLocked = footprint->IsLocked();
        part.isSelected = aSelected.count( footprint ) > 0;
        parts.push_back( part );
    }

    return parts;
}


VECTOR2I PositionalReannotateLowerLeft( const BOARD& aBoard )
{
    // Altium numbers Name from Position from the lower left corner of the board outline, so measure from there
    BOX2I outline = aBoard.GetBoardEdgesBoundingBox();

    if( outline.GetWidth() == 0 && outline.GetHeight() == 0 )
        outline = aBoard.ComputeBoundingBox( false );

    return VECTOR2I( outline.GetLeft(), outline.GetBottom() );
}


void ApplyPositionalReannotation( const BOARD& aBoard, const std::vector<POSITIONAL_CHANGE>& aChanges, COMMIT& aCommit )
{
    const FOOTPRINTS& footprints = aBoard.Footprints();

    // Parts are indexed in board order, as CollectPositionalParts() lists them
    for( const POSITIONAL_CHANGE& change : aChanges )
    {
        FOOTPRINT* footprint = footprints[change.partIndex];

        aCommit.Modify( footprint );
        footprint->SetReference( change.newReference );
    }
}
