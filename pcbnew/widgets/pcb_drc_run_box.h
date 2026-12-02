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

#ifndef PCB_DRC_RUN_BOX_H
#define PCB_DRC_RUN_BOX_H

#include <view/view_item.h>

#include <gal/color4d.h>

#include <widgets/pcb_heads_up_model.h>


/**
 * The box over the canvas that a long on-line design rule check shows (Altium-style note, 5.2): DRC, the violations
 * so far, what is being checked, a progress bar and Cancel.  It is drawn in screen space like the heads-up display and
 * is a drawing only: Cancel is a button that is drawn, and the run is cancelled by the editor, which sees the click.
 */
class PCB_DRC_RUN_BOX : public KIGFX::VIEW_ITEM
{
public:
    PCB_DRC_RUN_BOX() = default;

    /// Say what \a aState says. Returns false, and changes nothing, when it is what the box already says.
    bool SetState( const DRC_RUN_BOX_STATE& aState );

    /// Show or hide the box. Returns whether that changed anything.
    bool SetShown( bool aIsShown );
    bool IsShown() const { return m_isShown; }

    /// The canvas background the box is drawn against. Returns whether that changed anything.
    bool SetBackground( const KIGFX::COLOR4D& aBackground );

    // VIEW_ITEM
    wxString         GetClass() const override { return wxS( "PCB_DRC_RUN_BOX" ); }
    const BOX2I      ViewBBox() const override;
    void             ViewDraw( int aLayer, KIGFX::VIEW* aView ) const override;
    std::vector<int> ViewGetLayers() const override;
    double           ViewGetLOD( int aLayer, const KIGFX::VIEW* aView ) const override;

private:
    DRC_RUN_BOX_STATE m_state;
    bool              m_isShown = false;
    KIGFX::COLOR4D    m_background = KIGFX::COLOR4D( 0.0, 0.0, 0.0, 1.0 );
};

#endif // PCB_DRC_RUN_BOX_H
