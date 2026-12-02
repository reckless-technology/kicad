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

#include <map>
#include <memory>
#include <optional>
#include <vector>

#include <dialog_shim.h>
#include <drc/rule_editor/drc_rule_kinds.h>
#include <drc/rule_editor/drc_rule_view.h>
#include <drc/rule_editor/drc_rule_wizard.h>

class BOARD_ITEM;
class DRC_RULE_DOCUMENT;
struct DRC_RULE_REFERENCE;
class PANEL_RULE_PAGE;
class PCB_EDIT_FRAME;
class WX_GRID;
class wxBoxSizer;
class wxButton;
class wxGridEvent;
class wxPanel;
class wxSearchCtrl;
class wxSplitterWindow;
class wxStaticText;
class wxTreeCtrl;
class wxTreeEvent;
class wxTreeItemId;


/**
 * The PCB Rules and Constraints Editor (`D` `R`), as Altium's Design > Rules (design section 4.1).
 *
 * A tree of the rule kinds and their rules on the left, a table of rules on the right, and New, Delete and Duplicate
 * under the table. A rule selected in the tree shows its page under the table (#PANEL_RULE_PAGE): scopes, the kind's
 * constraint form and Test Queries. It works on a staged copy of the rules (a #DRC_RULE_DOCUMENT) and writes the
 * board's rules file on OK or Apply. A page's edits reach the document when the person leaves the page or applies.
 */
class DIALOG_PCB_RULES : public DIALOG_SHIM
{
public:
    DIALOG_PCB_RULES( PCB_EDIT_FRAME* aParentFrame );
    ~DIALOG_PCB_RULES() override;

    /// The title, with the unit in brackets: "PCB Rules and Constraints Editor [mil]"
    static wxString TitleFor( EDA_UNITS aUnits );

    /**
     * Add the rule the Rule Wizard collected, at its priority, and select it. The rule is staged like any edit: it
     * reaches the rules file on OK or Apply.
     */
    bool AddRuleFromWizard( const DRC_WIZARD_RULE& aRule );

    /// Write the rules file and compile the rules, as Apply does. False, with the error shown, when it cannot be saved.
    bool SaveRules();

    /**
     * Select the rule a violation or a report named, as its row in the tree: a rule of the file by its name, a net
     * class or a default by its kind.
     *
     * @return false when no row is that rule (it was removed, or it never was one), and the selection is unchanged.
     */
    bool ShowRule( const DRC_RULE_REFERENCE& aReference );

    /// The board items the last Test Queries matched, to be selected when the editor closes with OK
    const std::vector<BOARD_ITEM*>& GetMatchedItems() const { return m_matchedItems; }

private:
    /// What a tree node stands for
    enum class NODE_TYPE
    {
        ROOT,
        CATEGORY,
        KIND,
        RULE
    };

    /// The identity of a tree node, kept across a rebuild of the tree
    struct NODE_KEY
    {
        NODE_TYPE           m_type = NODE_TYPE::ROOT;
        DRC_RULE_CATEGORY   m_category = DRC_RULE_CATEGORY::ELECTRICAL;
        DRC_RULE_KIND_ID    m_kind = DRC_RULE_KIND_ID::CLEARANCE;
        wxString            m_ruleName;
        DRC_RULE_ROW_SOURCE m_source = DRC_RULE_ROW_SOURCE::DOCUMENT_RULE;

        bool operator==( const NODE_KEY& aOther ) const;
    };

    class TREE_NODE;

    bool TransferDataFromWindow() override;
    void OnCharHook( wxKeyEvent& aEvent ) override;

    void     rebuildTree( const std::optional<NODE_KEY>& aSelect = std::nullopt );
    void     addKindNode( const wxTreeItemId& aParent, const DRC_RULE_KIND& aKind, const wxString& aFilter );
    bool     kindMatches( const DRC_RULE_KIND& aKind, const wxString& aFilter ) const;
    void     selectNode( const NODE_KEY& aKey );
    void     collectExpanded( const wxTreeItemId& aItem, std::vector<NODE_KEY>& aKeys ) const;
    bool     findNode( const wxTreeItemId& aFrom, const NODE_KEY& aKey, wxTreeItemId& aFound ) const;
    NODE_KEY selectedKey() const;

    /// Fill the table with the rows the selected node stands for, and show the page of a selected rule
    void fillTable();

    /// The table's rows only
    void fillRows();

    /// The page of the selected rule, or none
    void showPage();

    /**
     * Write the page's edits to the document. Returns false, with the problem in the message line, when the page holds
     * something that cannot be written; nothing is written then.
     */
    bool commitPage();

    /// Change a net class or default value through the view, remembering what it was so Cancel can put it back
    void applyValueEdit( const NODE_KEY& aKey, size_t aValueIndex, int aValue );
    void revertValueEdits();
    bool hasChanges() const;

    void formatRow( int aGridRow, int aViewRow );
    void updateButtons();

    /// Build the rows again after the document changed, and show them
    void documentChanged( const NODE_KEY& aSelectAfter );

    /// The document's index of a table row, or -1 for a row that is not a document rule
    int documentIndexOfGridRow( int aGridRow ) const;

    void applyEnabled( int aGridRow, bool aEnabled );
    void applyName( int aGridRow, const wxString& aName );
    void applyPriority( int aGridRow, int aPriority );

    void onSearch( wxCommandEvent& aEvent );
    void onTreeSelection( wxTreeEvent& aEvent );
    void onTreeSelecting( wxTreeEvent& aEvent );
    void onCellDoubleClick( wxGridEvent& aEvent );
    void onCellLeftClick( wxGridEvent& aEvent );
    void onCellChanged( wxGridEvent& aEvent );
    void onKeyDown( wxKeyEvent& aEvent );
    void onNewRule( wxCommandEvent& aEvent );
    void onDeleteRules( wxCommandEvent& aEvent );
    void onDuplicateRule( wxCommandEvent& aEvent );
    void onApply( wxCommandEvent& aEvent );
    void onReport();
    void onRulesText();
    void onCancel( wxCommandEvent& aEvent );
    void onClose( wxCloseEvent& aEvent );

    /// Write the rules file and compile the rules. @return false, with the error shown, when it could not be saved.
    bool saveRules();

    void setMessage( const wxString& aMessage );

    PCB_EDIT_FRAME*                    m_frame;
    std::unique_ptr<DRC_RULE_DOCUMENT> m_document;
    std::unique_ptr<DRC_RULE_VIEW>     m_view;

    wxSearchCtrl* m_search;
    wxTreeCtrl*   m_tree;
    WX_GRID*      m_grid;
    wxStaticText* m_message;
    wxPanel*         m_pageHost;
    wxBoxSizer*      m_pageSizer;
    PANEL_RULE_PAGE* m_page;
    wxButton*     m_newButton;
    wxButton*     m_deleteButton;
    wxButton*     m_duplicateButton;
    wxButton*     m_reportButton;
    wxButton*     m_rulesTextButton;
    wxButton*     m_wizardButton;
    wxButton*     m_prioritiesButton;

    /// The view rows the table shows, in order
    std::vector<int> m_tableRows;

    /// A value of a net class or the board that the editor changed, and what it was
    struct VALUE_EDIT
    {
        DRC_RULE_KIND_ID    m_kind;
        DRC_RULE_ROW_SOURCE m_source;
        wxString            m_name;
        size_t              m_valueIndex;
        int                 m_original;
    };

    std::vector<VALUE_EDIT>  m_valueEdits;
    std::vector<BOARD_ITEM*> m_matchedItems;

    bool m_isRebuilding;
};
