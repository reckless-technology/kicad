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

#include "pcb_drc_run_box.h"

#include <algorithm>
#include <cmath>

#include <wx/intl.h>

#include <font/text_attributes.h>
#include <gal/graphics_abstraction_layer.h>
#include <geometry/eda_angle.h>
#include <layer_ids.h>
#include <math/util.h>
#include <view/view.h>

namespace
{
constexpr double GLYPH_HEIGHT = 9.5;
constexpr double LINE_HEIGHT_FACTOR = 1.4;
constexpr double CANVAS_MARGIN = 8.0;
constexpr double PANEL_PADDING = 8.0;
constexpr double LINE_GAP = 3.0;
constexpr double CHARACTER_ADVANCE = 0.82;
constexpr int    MINIMUM_CHARACTERS = 56;
constexpr double PANEL_OPACITY = 0.86;
constexpr double BAR_HEIGHT = 10.0;
constexpr double CANCEL_CHARACTERS = 8.0;

double luminance( const KIGFX::COLOR4D& aColor )
{
    return 0.2126 * aColor.r + 0.7152 * aColor.g + 0.0722 * aColor.b;
}
} // namespace


bool PCB_DRC_RUN_BOX::SetState( const DRC_RUN_BOX_STATE& aState )
{
    if( aState == m_state )
        return false;

    m_state = aState;
    return true;
}


bool PCB_DRC_RUN_BOX::SetShown( bool aIsShown )
{
    if( aIsShown == m_isShown )
        return false;

    m_isShown = aIsShown;
    return true;
}


bool PCB_DRC_RUN_BOX::SetBackground( const KIGFX::COLOR4D& aBackground )
{
    if( aBackground == m_background )
        return false;

    m_background = aBackground;
    return true;
}


const BOX2I PCB_DRC_RUN_BOX::ViewBBox() const
{
    BOX2I bbox;
    bbox.SetMaximum();

    return bbox;
}


std::vector<int> PCB_DRC_RUN_BOX::ViewGetLayers() const
{
    return { LAYER_GP_OVERLAY };
}


double PCB_DRC_RUN_BOX::ViewGetLOD( int aLayer [[maybe_unused]], const KIGFX::VIEW* aView [[maybe_unused]] ) const
{
    return m_isShown ? LOD_SHOW : LOD_HIDE;
}


void PCB_DRC_RUN_BOX::ViewDraw( int aLayer [[maybe_unused]], KIGFX::VIEW* aView ) const
{
    if( !m_isShown )
        return;

    KIGFX::GAL* gal = aView->GetGAL();

    const double pixel = std::abs( aView->ToWorld( VECTOR2D( 1.0, 1.0 ), false ).x );
    const double glyph = GLYPH_HEIGHT * pixel;

    const std::vector<wxString> lines = BuildDrcRunBoxLines( m_state );

    int widest = MINIMUM_CHARACTERS;

    for( const wxString& line : lines )
        widest = std::max( widest, static_cast<int>( line.length() ) );

    const double lineHeight = GLYPH_HEIGHT * LINE_HEIGHT_FACTOR;
    const double rowHeight = lineHeight + LINE_GAP;
    const double width = widest * CHARACTER_ADVANCE * GLYPH_HEIGHT + PANEL_PADDING * 2.0;
    const double height = ( lines.size() + 1 ) * rowHeight + PANEL_PADDING * 2.0;

    // Across the top of the canvas, clear of the heads-up display at its left
    const VECTOR2I canvas = gal->GetScreenPixelSize();
    VECTOR2D       origin( std::max( CANVAS_MARGIN, ( canvas.x - width ) / 2.0 ), CANVAS_MARGIN );

    const bool           isDarkCanvas = luminance( m_background ) < 0.5;
    const KIGFX::COLOR4D panelColor = isDarkCanvas ? KIGFX::COLOR4D( 0.0, 0.0, 0.0, PANEL_OPACITY )
                                                   : KIGFX::COLOR4D( 1.0, 1.0, 1.0, PANEL_OPACITY );
    const KIGFX::COLOR4D textColor =
            isDarkCanvas ? KIGFX::COLOR4D( 1.0, 1.0, 1.0, 1.0 ) : KIGFX::COLOR4D( 0.0, 0.0, 0.0, 1.0 );

    auto toWorld = [&]( double aX, double aY )
    {
        return aView->ToWorld( VECTOR2D( aX, aY ) );
    };

    KIGFX::GAL_SCOPED_ATTRS scopedAttributes( *gal, KIGFX::GAL_SCOPED_ATTRS::ALL_ATTRS );

    gal->SetIsFill( true );
    gal->SetIsStroke( true );
    gal->SetLineWidth( static_cast<float>( pixel ) );
    gal->SetFillColor( panelColor );
    gal->SetStrokeColor( textColor.WithAlpha( 0.5 ) );
    gal->DrawRectangle( toWorld( origin.x, origin.y ), toWorld( origin.x + width, origin.y + height ) );

    gal->AdvanceDepth();

    gal->ResetTextAttributes();
    gal->SetGlyphSize( VECTOR2I( KiROUND( glyph ), KiROUND( glyph ) ) );
    gal->SetHorizontalJustify( GR_TEXT_H_ALIGN_LEFT );
    gal->SetVerticalJustify( GR_TEXT_V_ALIGN_TOP );
    gal->SetFontBold( false );
    gal->SetStrokeColor( textColor );
    gal->SetFillColor( textColor );

    double y = origin.y + PANEL_PADDING;
    double x = origin.x + PANEL_PADDING;

    for( const wxString& line : lines )
    {
        const VECTOR2D at = toWorld( x, y );

        gal->BitmapText( line, VECTOR2I( KiROUND( at.x ), KiROUND( at.y ) ), ANGLE_HORIZONTAL );
        y += rowHeight;
    }

    // The bar, with Cancel drawn at its right: an outline in the text color, filled as far as the run has got
    const double cancelWidth = CANCEL_CHARACTERS * CHARACTER_ADVANCE * GLYPH_HEIGHT + PANEL_PADDING;
    const double barRight = origin.x + width - PANEL_PADDING - cancelWidth;
    const double barTop = y + ( lineHeight - BAR_HEIGHT ) / 2.0;
    const double filled = ( barRight - x ) * std::clamp( m_state.fraction, 0.0, 1.0 );

    gal->SetIsFill( false );
    gal->SetStrokeColor( textColor );
    gal->DrawRectangle( toWorld( x, barTop ), toWorld( barRight, barTop + BAR_HEIGHT ) );

    if( filled > 0.0 )
    {
        gal->SetIsFill( true );
        gal->SetFillColor( textColor );
        gal->DrawRectangle( toWorld( x, barTop ), toWorld( x + filled, barTop + BAR_HEIGHT ) );
    }

    gal->SetIsFill( true );
    gal->SetFillColor( textColor );

    const VECTOR2D cancelAt = toWorld( barRight + PANEL_PADDING, y );

    gal->BitmapText( _( "[Cancel]" ), VECTOR2I( KiROUND( cancelAt.x ), KiROUND( cancelAt.y ) ), ANGLE_HORIZONTAL );
    gal->ResetTextAttributes();
}
