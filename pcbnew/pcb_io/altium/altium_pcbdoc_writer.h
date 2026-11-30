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

#ifndef ALTIUM_PCBDOC_WRITER_H_
#define ALTIUM_PCBDOC_WRITER_H_

#include <cstdint>
#include <map>
#include <vector>

#include <wx/string.h>

class BOARD;


/**
 * Writes a board as an Altium PCB document (.PcbDoc, "PCB 6.0 Binary File"): the core of one, in the terms
 * PCB_IO_ALTIUM_DESIGNER reads back.
 *
 * What is written: the board record with its layer stack (copper layer count, names, copper thickness and the
 * dielectric between each pair of layers) and its outline, the nets, the components (designator, footprint name,
 * position, rotation, side, locked) with the pads, graphics and text they own, and the free tracks, arcs, vias,
 * graphics and text. Copper pours and their fills, design rules, net and component classes, 3D models, dimensions
 * and unions are not written; they are counted as losses.
 *
 * Primitives are written with the record writers of ALTIUM_PCBLIB_WRITER.
 */
class ALTIUM_PCBDOC_WRITER
{
public:
    ALTIUM_PCBDOC_WRITER() = default;

    /**
     * The document as the bytes of its compound file.
     *
     * @throw IO_ERROR for a board that cannot be written.
     */
    std::vector<uint8_t> Serialize( BOARD& aBoard ) const;

    /// @throw IO_ERROR if the file cannot be written
    void Write( const wxString& aFilePath, BOARD& aBoard ) const;

    /// What the most recent Serialize() left out or changed, by reason, with the number of items.
    const std::map<wxString, int>& GetLosses() const { return m_losses; }

private:
    mutable std::map<wxString, int> m_losses;
};

#endif // ALTIUM_PCBDOC_WRITER_H_
