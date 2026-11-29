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

#ifndef SCH_TOOLBAR_ALTIUM_H
#define SCH_TOOLBAR_ALTIUM_H

#include <tool/ui/toolbar_configuration.h>

/**
 * The schematic editor's drawing toolbar for the Altium-style interaction profile (interaction-profile note, 5.11): the
 * order of the Active Bar, each button a drop-down of the actions KiCad has for it. Every action the stock drawing
 * toolbar has is somewhere in it; one with no place in the Active Bar is at the end of the nearest group.
 *
 * Built on each call, so the labels follow the language. A toolbar the user has customized replaces it.
 */
TOOLBAR_CONFIGURATION SchAltiumDrawingToolbar();

#endif // SCH_TOOLBAR_ALTIUM_H
