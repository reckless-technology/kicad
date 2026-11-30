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

#include <kicommon.h>
#include <wx/bitmap.h>

class wxWindow;

/// The size of the pictures MakeProcessingOrderPicture() draws, in pixels.
constexpr int PROCESSING_ORDER_PICTURE_SIZE = 48;

/**
 * The picture of a processing order of the Annotate and Re-Annotate dialogs: three columns or rows, each an arrow
 * that starts at the same end, in the order the option visits them. A dashed line shows where the next one starts, and
 * a dot marks where the first one does. Drawn in the colors of the window so that it suits any theme.
 *
 * @param aAreColumns the lines are columns (arrows run up and down) rather than rows (arrows run left and right)
 * @param aIsVisitedTowardsHigh the lines are visited from the left (columns) or from the top (rows)
 * @param aIsArrowTowardsHigh the arrows point down (columns) or right (rows)
 */
KICOMMON_API wxBitmap MakeProcessingOrderPicture( wxWindow* aWindow, bool aAreColumns, bool aIsVisitedTowardsHigh,
                                                  bool aIsArrowTowardsHigh );
