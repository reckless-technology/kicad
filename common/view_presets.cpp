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

#include <view_presets.h>

#include <settings/app_settings.h>
#include <settings/color_settings.h>
#include <settings/common_settings.h>

#include <algorithm>
#include <cmath>


bool ApplyDefaultColorThemeOnce( APP_SETTINGS_BASE& aSettings )
{
    if( aSettings.m_AltiumColorThemeApplied )
        return false;

    aSettings.m_ColorTheme = ViewPresetThemeId( VIEW_PRESET_2D::TRANSPARENT_2D );
    aSettings.m_AltiumColorThemeApplied = true;
    return true;
}


wxString ViewPresetThemeId( VIEW_PRESET_2D aPreset )
{
    return aPreset == VIEW_PRESET_2D::STANDARD_2D ? COLOR_SETTINGS::COLOR_BUILTIN_KICTIUM_STANDARD_2D
                                                  : COLOR_SETTINGS::COLOR_BUILTIN_KICTIUM_TRANSPARENT_2D;
}


wxString ViewPresetName( VIEW_PRESET_2D aPreset )
{
    return aPreset == VIEW_PRESET_2D::STANDARD_2D ? wxString( wxS( "Kictium Standard 2D" ) )
                                                  : wxString( wxS( "Kictium Transparent 2D" ) );
}


BOARD_OPACITY_DEFAULTS ViewPresetOpacities( VIEW_PRESET_2D aPreset )
{
    return aPreset == VIEW_PRESET_2D::STANDARD_2D ? COMMON_SETTINGS::StandardTwoDOpacities()
                                                  : COMMON_SETTINGS::TransparentTwoDOpacities();
}


BOARD_OPACITY_DEFAULTS ApplyViewPreset( APP_SETTINGS_BASE& aSettings, VIEW_PRESET_2D aPreset )
{
    aSettings.m_ColorTheme = ViewPresetThemeId( aPreset );
    return ViewPresetOpacities( aPreset );
}


bool IsViewPresetActive( const APP_SETTINGS_BASE& aSettings, VIEW_PRESET_2D aPreset )
{
    return COLOR_SETTINGS::MigratedThemeId( aSettings.m_ColorTheme ) == ViewPresetThemeId( aPreset );
}


double SteppedDimmingFactor( double aDimmingFactor, int aSteps )
{
    // Whole steps, so that repeated presses never drift off the grid of tenths
    const double stepped = std::round( aDimmingFactor / DIMMING_FACTOR_STEP ) + aSteps;

    return std::clamp( stepped * DIMMING_FACTOR_STEP, 0.0, 1.0 );
}
