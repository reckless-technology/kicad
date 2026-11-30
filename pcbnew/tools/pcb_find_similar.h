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

#ifndef PCB_FIND_SIMILAR_H
#define PCB_FIND_SIMILAR_H

#include <vector>

class BOARD;
class EDA_ITEM;

/**
 * Every object on a board that Find Similar Objects can look at: tracks, vias, footprints with their pads, fields,
 * graphics and zones, the board's own drawings and zones, and groups.
 */
std::vector<EDA_ITEM*> CollectFindSimilarCandidates( BOARD* aBoard );

#endif
