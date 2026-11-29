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

#pragma once

#include <map>
#include <set>
#include <vector>

#include <math/vector2d.h>
#include <wx/string.h>

class BOARD;
class COMMIT;
class FOOTPRINT;
class wxDateTime;


/// The order in which positional re-annotation visits the parts of one board side.
enum class POSITIONAL_ORDER
{
    X_ASCENDING_THEN_Y_ASCENDING,  ///< Columns from the left, each from the bottom up (the default)
    X_ASCENDING_THEN_Y_DESCENDING, ///< Columns from the left, each from the top down
    Y_ASCENDING_THEN_X_ASCENDING,  ///< Rows from the bottom, each from the left
    Y_DESCENDING_THEN_X_ASCENDING, ///< Rows from the top, each from the left
    NAME_FROM_POSITION             ///< `<prefix><X>_<Y>`, three digits each, in 100 mil steps
};


/// Which parts positional re-annotation renumbers.
enum class POSITIONAL_SCOPE
{
    TOP_THEN_BOTTOM, ///< Top side first, then the bottom side, one count per prefix across both (the default)
    TOP_ONLY,
    BOTTOM_ONLY,
    SELECTED_ONLY
};


struct POSITIONAL_REANNOTATE_OPTIONS
{
    POSITIONAL_ORDER order = POSITIONAL_ORDER::X_ASCENDING_THEN_Y_ASCENDING;
    POSITIONAL_SCOPE scope = POSITIONAL_SCOPE::TOP_THEN_BOTTOM;

    /// A locked part keeps its designator and no other part takes it.
    bool isProtectingLocked = true;

    /// Two parts whose coordinate along the primary axis differs by no more than this (internal units) are in the
    /// same row or column and are ordered along the secondary axis.
    int comparisonThreshold = 0;

    /// The first number given for every prefix.
    int startIndex = 1;

    /// A start index for particular prefixes, taking precedence over startIndex.
    std::map<wxString, int> startIndexByPrefix;

    /// The step of Name from Position, in internal units (100 mil).
    int nameStep = 0;

    /// The origin of Name from Position: the lower left corner of the board outline, in internal units, with the
    /// board's Y axis pointing down (so the lower left has the largest Y).
    VECTOR2I lowerLeft;
};


/// A part as the positional ordering sees it, free of the board so that it can be tested on its own.
struct POSITIONAL_PART
{
    wxString reference;
    VECTOR2I position; ///< In internal units, Y pointing down as on the board
    bool     isTop = true;
    bool     isLocked = false;
    bool     isSelected = false;
};


struct POSITIONAL_CHANGE
{
    size_t   partIndex = 0; ///< Index into the parts passed in
    wxString oldReference;
    wxString newReference;
};


/// @return the designator's letters before its first digit, without a trailing '?' (R12 gives R)
wxString PositionalReannotatePrefix( const wxString& aReference );

/// Work out the new designators. Only parts that change are returned, in processing order.
std::vector<POSITIONAL_CHANGE> ComputePositionalReannotation( const std::vector<POSITIONAL_PART>&  aParts,
                                                              const POSITIONAL_REANNOTATE_OPTIONS& aOptions );

/// Altium's record file name: `<board name> MM-DD-YYYY HH-MM-SS AM.WAS` on a 12 hour clock.
wxString PositionalReannotateRecordFileName( const wxString& aBoardName, const wxDateTime& aTime );

/// The record's text: one `OLD NEW` line per change, grouped by the old prefix, ASCII with CRLF line ends and no header.
std::string PositionalReannotateRecordText( const std::vector<POSITIONAL_CHANGE>& aChanges );

/// Write a new record file in aDirectory, never replacing a file: when the name is taken the time moves on a second.
/// @return the path written, or an empty string when the file could not be written
wxString WritePositionalReannotateRecord( const wxString& aDirectory, const wxString& aBoardName,
                                          const wxDateTime& aTime, const std::vector<POSITIONAL_CHANGE>& aChanges );

/// Describe the board's footprints for ComputePositionalReannotation(). Footprint i is part i.
std::vector<POSITIONAL_PART> CollectPositionalParts( const BOARD& aBoard, const std::set<const FOOTPRINT*>& aSelected );

/// The origin for Name from Position: the lower left of the board outline (the whole board when it has none).
VECTOR2I PositionalReannotateLowerLeft( const BOARD& aBoard );

/// Put the new designators on the board through one commit, so that one undo reverts the lot. The commit is not pushed.
void ApplyPositionalReannotation( const BOARD& aBoard, const std::vector<POSITIONAL_CHANGE>& aChanges,
                                  COMMIT& aCommit );
