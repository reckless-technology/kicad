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

#include <optional>
#include <vector>

#include <dialog_shim.h>
#include <kiid.h>

#include <drc/drc_violation_index.h>

class PCB_EDIT_FRAME;
class PCB_MARKER;
class wxButton;
class wxListBox;
class wxTextCtrl;


/// What the Violations right-click menu asks the detail box to show: the markers, and which of them to open on
struct VIOLATION_DETAIL_REQUEST
{
    std::vector<KIID> m_markerIds;
    size_t            m_first = 0;
};


/**
 * The detail box of a violation (design 5.6): the rule that decided it, its kind, what was measured and what was
 * required, the objects and their layers, and Open Rule, which closes the box and says which rule the rules editor is to
 * show. Given several violations it lists them above the detail, and a pick in the list changes the detail.
 */
class DIALOG_VIOLATION_DETAIL : public DIALOG_SHIM
{
public:
    /// The id of the Open Rule button, which also ends the dialog with it
    static constexpr int ID_OPEN_RULE = wxID_HIGHEST + 4100;

    DIALOG_VIOLATION_DETAIL( PCB_EDIT_FRAME* aFrame, const VIOLATION_DETAIL_REQUEST& aRequest );

    /// The rule to open when the box was closed with Open Rule
    const std::optional<DRC_RULE_REFERENCE>& GetRuleToOpen() const { return m_ruleToOpen; }

    /// The text of the detail now shown, one line per row
    wxString GetDetailText() const;

private:
    void showViolation( size_t aIndex );
    void onList( wxCommandEvent& aEvent );
    void onOpenRule( wxCommandEvent& aEvent );

    /// The marker with this id, or nullptr when it is gone
    PCB_MARKER* findMarker( const KIID& aId ) const;

    PCB_EDIT_FRAME*                   m_frame;
    std::vector<KIID>                 m_markerIds;
    size_t                            m_shown;
    wxListBox*                        m_list;
    wxTextCtrl*                       m_detail;
    wxButton*                         m_openRuleButton;
    std::optional<DRC_RULE_REFERENCE> m_ruleToOpen;
    std::optional<DRC_RULE_REFERENCE> m_shownRule;
};
