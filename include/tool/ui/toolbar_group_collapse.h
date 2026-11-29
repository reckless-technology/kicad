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

#ifndef TOOLBAR_GROUP_COLLAPSE_H
#define TOOLBAR_GROUP_COLLAPSE_H

#include <tool/ui/toolbar_configuration.h>

/**
 * Turn each group of \a aConfig that has fewer than two actions into a plain button.
 *
 * A group with one action shows the drop-down corner and has nothing to drop down, so a long press runs the action.
 * An empty group is removed.
 */
inline void CollapseSmallToolbarGroups( TOOLBAR_CONFIGURATION& aConfig )
{
    std::vector<TOOLBAR_ITEM> items;

    for( const TOOLBAR_ITEM& item : aConfig.m_toolbarItems )
    {
        if( item.m_Type != TOOLBAR_ITEM_TYPE::TB_GROUP || item.m_GroupItems.size() >= 2 )
            items.push_back( item );
        else if( item.m_GroupItems.size() == 1 )
            items.push_back( item.m_GroupItems.front() );
    }

    aConfig.m_toolbarItems = std::move( items );
}

#endif // TOOLBAR_GROUP_COLLAPSE_H
