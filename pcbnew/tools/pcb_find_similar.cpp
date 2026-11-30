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

#include <tools/pcb_find_similar.h>

#include <board.h>
#include <footprint.h>
#include <pad.h>
#include <pcb_field.h>
#include <pcb_group.h>
#include <pcb_track.h>
#include <zone.h>


std::vector<EDA_ITEM*> CollectFindSimilarCandidates( BOARD* aBoard )
{
    std::vector<EDA_ITEM*> items;

    if( !aBoard )
        return items;

    for( PCB_TRACK* track : aBoard->Tracks() )
        items.push_back( track );

    for( FOOTPRINT* footprint : aBoard->Footprints() )
    {
        items.push_back( footprint );

        for( PAD* pad : footprint->Pads() )
            items.push_back( pad );

        for( PCB_FIELD* field : footprint->GetFields() )
            items.push_back( field );

        for( BOARD_ITEM* graphic : footprint->GraphicalItems() )
            items.push_back( graphic );

        for( ZONE* zone : footprint->Zones() )
            items.push_back( zone );
    }

    for( BOARD_ITEM* drawing : aBoard->Drawings() )
        items.push_back( drawing );

    for( ZONE* zone : aBoard->Zones() )
        items.push_back( zone );

    for( PCB_GROUP* group : aBoard->Groups() )
        items.push_back( group );

    return items;
}
