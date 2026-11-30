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


#include "pcb_connecting_copper.h"

#include <board.h>
#include <connectivity/connectivity_data.h>
#include <footprint.h>
#include <pad.h>
#include <pcb_track.h>


std::vector<PCB_TRACK*> ConnectingCopper( BOARD& aBoard, const std::set<const FOOTPRINT*>& aMoving )
{
    std::shared_ptr<CONNECTIVITY_DATA> connectivity = aBoard.GetConnectivity();

    std::vector<PCB_TRACK*> joining;
    std::set<PCB_TRACK*>    visited;

    for( const FOOTPRINT* footprint : aMoving )
    {
        for( PAD* pad : footprint->Pads() )
        {
            for( PCB_TRACK* seed : connectivity->GetConnectedTracks( pad ) )
            {
                if( visited.count( seed ) )
                    continue;

                // The run of copper this one is in, and the footprints whose pads it touches
                std::vector<PCB_TRACK*>     run;
                std::vector<PCB_TRACK*>     pending = { seed };
                std::set<const FOOTPRINT*>  touched;

                visited.insert( seed );

                while( !pending.empty() )
                {
                    PCB_TRACK* track = pending.back();
                    pending.pop_back();
                    run.push_back( track );

                    for( PAD* touching : connectivity->GetConnectedPads( track ) )
                        touched.insert( touching->GetParentFootprint() );

                    for( BOARD_CONNECTED_ITEM* neighbor : connectivity->GetConnectedItems( track, EXCLUDE_ZONES ) )
                    {
                        if( neighbor->Type() != PCB_TRACE_T && neighbor->Type() != PCB_ARC_T
                            && neighbor->Type() != PCB_VIA_T )
                        {
                            continue;
                        }

                        PCB_TRACK* next = static_cast<PCB_TRACK*>( neighbor );

                        if( visited.insert( next ).second )
                            pending.push_back( next );
                    }
                }

                const bool isOnlyMoving = std::all_of( touched.begin(), touched.end(),
                                                       [&]( const FOOTPRINT* aTouched )
                                                       {
                                                           return aMoving.count( aTouched ) > 0;
                                                       } );

                if( isOnlyMoving && touched.size() >= 2 )
                    joining.insert( joining.end(), run.begin(), run.end() );
            }
        }
    }

    return joining;
}
