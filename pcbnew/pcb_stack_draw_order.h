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

#ifndef PCB_STACK_DRAW_ORDER_H
#define PCB_STACK_DRAW_ORDER_H

#include <vector>

#include <interaction_profile.h>
#include <layer_ids.h>
#include <lseq.h>

/**
 * The draw order that follows the board's layer stack (interaction-profile note, 5.7), as Altium draws it: the overlays
 * and the solder mask over the copper, the active copper layer over the other copper layers, which follow in stack order
 * from the side being viewed. It needs no window: it says which view layers go in which order, and the canvas applies it.
 */

/// The values of the stack draw order setting: it follows the interaction profile, or it is off, or it is on.
enum STACK_DRAW_ORDER_SETTING
{
    STACK_DRAW_ORDER_FOLLOW_PROFILE = -1,
    STACK_DRAW_ORDER_OFF = 0,
    STACK_DRAW_ORDER_ON = 1
};

/**
 * Whether the stack draw order is used. A setting that follows the profile is on in the Altium-style profile and off in
 * stock KiCad. A stored 0 or 1 wins over the profile, and a value that is none of the three counts as following it.
 */
bool IsStackDrawOrderOn( int aSetting, INTERACTION_PROFILE_ID aProfile );

/**
 * The board layers of the draw order, nearest the viewer first, from Altium's shipped Layer Drawing Order (read from
 * Altium 21.7.2 on 2026-11-28): the silkscreen layers, the viewing side's first; the active layer, whatever it is
 * (Altium's Current Layer), unless it is a silkscreen; the other copper layers in stack order from the viewing side (the
 * top down, the bottom up when flipped; Altium lists its signal layers as one entry); the paste layers and then the mask
 * layers, the viewing side's first in each pair; the viewing side's fabrication, courtyard and adhesive layers and the
 * other side's; Edge.Cuts and the margin (Altium's Keep Out); and the mechanical, comment, user and Eco layers.
 *
 * @param aCopperLayerCount the board's copper layer count, 2 or more.
 * @param aActiveLayer the layer being edited.
 * @param aIsFlipped the board is viewed from the bottom.
 */
std::vector<PCB_LAYER_ID> StackLayersNearestFirst( int aCopperLayerCount, PCB_LAYER_ID aActiveLayer, bool aIsFlipped );

/**
 * The view layers that draw with one board layer in the stack, nearest the viewer first: for copper its net names, pad
 * and via copper, clearance, point and zone sub-layers, for a technical layer its zone sub-layer.
 */
std::vector<int> StackLayerGroup( PCB_LAYER_ID aLayer );

/**
 * The view layers of the stack in drawing order, nearest the viewer first, each board layer followed by its sub-layers.
 * The caller gives the slots these take in the view's layer table to them in this order.
 *
Nothing is returned when the setting is off for the profile, so a caller that applies the result applies nothing and
 * the canvas keeps KiCad's fixed order.
 *
 * @param aCopperLayerCount the board's copper layer count.
 * @param aActiveLayer the layer being edited.
 * @param aIsFlipped the board is viewed from the bottom.
 * @param aSetting the stored stack draw order setting.
 * @param aProfile the interaction profile.
 */
std::vector<int> StackDrawOrder( int aCopperLayerCount, PCB_LAYER_ID aActiveLayer, bool aIsFlipped, int aSetting,
                                 INTERACTION_PROFILE_ID aProfile );

#endif // PCB_STACK_DRAW_ORDER_H
