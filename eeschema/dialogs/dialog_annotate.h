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

#include <array>
#include <functional>
#include <vector>

#include <dialog_shim.h>
#include <sch_annotation_plan.h>

class SCH_EDIT_FRAME;
class wxButton;
class wxCheckBox;
class wxCheckListBox;
class wxChoice;
class wxListCtrl;
class wxRadioButton;
class wxStaticText;
class wxTextCtrl;


/**
 * Altium's Annotate dialog (Tools > Annotation > Annotate Schematics): the processing order with a picture each, the
 * numbering, the sheets to annotate and the proposed change list. Update Changes List fills the list from the
 * options, Reset All and Reset Duplicates and Back Annotate fill it with their changes, and Accept Changes makes the
 * list a change order in the Engineering Change Order dialog.
 */
class DIALOG_ANNOTATE : public DIALOG_SHIM
{
public:
    DIALOG_ANNOTATE( SCH_EDIT_FRAME* aParent, const wxString& aMessage );
    ~DIALOG_ANNOTATE() override;

    /// The options as the dialog shows them.
    SCH_ANNOTATE_OPTIONS ReadOptions() const;

    /// The changes the list shows.
    const std::vector<SCH_ANNOTATION_CHANGE>& GetChanges() const { return m_changes; }

    /// The buttons, for tests.
    void UpdateChangesList();
    void ResetAll();
    void ResetDuplicates();
    void AcceptChanges();

private:
    bool TransferDataToWindow() override;

    void setChanges( std::function<std::vector<SCH_ANNOTATION_CHANGE>()> aPlanner );
    void fillList();
    void backAnnotate();
    void storeOptions();

    static constexpr int ORDER_COUNT = 4;

    SCH_EDIT_FRAME* m_frame;

    std::array<wxRadioButton*, ORDER_COUNT> m_orderButtons;
    wxChoice*                               m_numbering = nullptr;
    wxTextCtrl*                             m_startIndex = nullptr;
    wxCheckBox*                             m_protectLocked = nullptr;
    wxCheckListBox*                         m_sheets = nullptr;
    wxListCtrl*                             m_list = nullptr;
    wxStaticText*                           m_summary = nullptr;
    wxButton*                               m_acceptButton = nullptr;

    std::vector<KIID_PATH> m_sheetPaths;

    std::function<std::vector<SCH_ANNOTATION_CHANGE>()> m_planner;
    std::vector<SCH_ANNOTATION_CHANGE>                  m_changes;
    wxString                                            m_changeTitle;
};
