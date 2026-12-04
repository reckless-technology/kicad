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

#pragma once

#include <vector>

#include <wx/string.h>

class BOARD;
class ZONE;


/**
 * What the Altium-style polygon pour commands count (Tools > Polygon Pours, #298).
 *
 * A polygon pour is a copper zone of the board: not a rule area, not a teardrop area and not a footprint's. KiCad's
 * zone filler does the pouring; these are the states around it.
 *
 * *Modified* is the zone's own "needs refill" flag (set whenever its outline or its settings change, cleared by a
 * fill), or a pour that has no fill at all, as a new or restored pour has. A *shelved* pour is hidden, outline
 * included, and has no fill; the shelved state is not in the board file (the pours are all there in it, unfilled) but
 * in the project's local settings, as the ids of the shelved pours.
 */
namespace POLYGON_POURS
{
/// True for a zone the pour commands manage.
bool IsPour( const ZONE& aZone );

/// True for a pour that has changed since it was last poured, or has not been poured: "Modified".
bool IsModified( const ZONE& aZone );

/// How many pours there are of each state; the numbers in the captions of the Tools > Polygon Pours menu.
struct COUNTS
{
    int m_all = 0;       ///< pours, shelved or not
    int m_shelvable = 0; ///< pours that are not shelved: what "Shelve" acts on
    int m_shelved = 0;   ///< pours that are shelved: what "Restore" acts on
    int m_modified = 0;  ///< pours that are modified and not shelved: what "Repour Modified" acts on
    int m_selected = 0;  ///< pours among the selected items that are not shelved: what "Repour Selected" acts on
};

/// Count the pours of \a aBoard. \a aSelected is the zones among the selected items (null for none).
COUNTS Count( const BOARD& aBoard, const std::vector<ZONE*>* aSelected = nullptr );

/// The pours that are modified and not shelved, in board order.
std::vector<ZONE*> ModifiedPours( const BOARD& aBoard );

/// The pours that are not shelved, in board order.
std::vector<ZONE*> ShelvablePours( const BOARD& aBoard );

/// The pours that are shelved, in board order.
std::vector<ZONE*> ShelvedPours( const BOARD& aBoard );

/// Shelve \a aZone: hidden and unfilled, and no longer refilled. Nothing is committed; the caller owns the undo step.
void Shelve( ZONE& aZone );

/// Restore \a aZone: shown again, unfilled, so that it is modified until it is repoured.
void Restore( ZONE& aZone );

/// @name The captions of Tools > Polygon Pours, with the counts they show and the `&` mnemonic of each entry.
///@{
wxString RepourAllCaption( const COUNTS& aCounts );
wxString RepourSelectedCaption( const COUNTS& aCounts );
wxString RepourModifiedCaption( const COUNTS& aCounts );
wxString ShelveCaption( const COUNTS& aCounts );
wxString RestoreCaption( const COUNTS& aCounts );
///@}

/// The ids of the shelved pours, as the project's local settings keep them.
std::vector<wxString> ShelvedIds( const BOARD& aBoard );

/// Shelve every pour whose id is in \a aIds and restore the flag of every other: how a board opens.
void ApplyShelvedIds( BOARD& aBoard, const std::vector<wxString>& aIds );

} // namespace POLYGON_POURS
