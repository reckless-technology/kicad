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

#ifndef DRC_RULE_VIEW_H
#define DRC_RULE_VIEW_H

#include <optional>
#include <vector>

#include <eda_units.h>
#include <wx/string.h>

#include <drc/drc_constraint_types.h>

#include "drc_rule_kinds.h"

class BOARD;
class BOARD_DESIGN_SETTINGS;
class DRC_RULE_DOCUMENT;
struct DRC_RE_LOADED_PANEL_ENTRY;


/// What an Altium scope choice a side of a rule's condition amounts to
enum class DRC_SCOPE_CHOICE
{
    ALL,
    NET,
    NET_CLASS,
    LAYER,
    NET_AND_LAYER,
    CUSTOM_QUERY
};


/**
 * One side of a rule's scope: the first object (KiCad's `A`) or the second (`B`).
 *
 * The recognized shapes are held as values, anything else as verbatim terms. The first object's layer is not part of
 * the condition (it is the rule's layer clause), the second object's is `B.existsOnLayer()`.
 */
struct DRC_RULE_SCOPE
{
    std::optional<wxString> m_netName;
    std::optional<wxString> m_netClass;
    std::optional<wxString> m_layer;
    std::vector<wxString>   m_customTerms; ///< Terms of the condition no shape recognizes, verbatim

    bool operator==( const DRC_RULE_SCOPE& aOther ) const = default;

    /// The scope choice that shows this side. Combinations the choices have no name for are a Custom Query.
    DRC_SCOPE_CHOICE Choice() const;

    /**
     * The text the tables show: `All`, `InNet('GND')`, `InNetClass('HV')`, `OnLayer('F.Cu')`, `InNet('GND') And
     * OnLayer('F.Cu')`, or the expression of a Custom Query.
     *
     * @param aIsSecond is true for the second object, whose layer is a term of the condition.
     */
    wxString Text( bool aIsSecond = false ) const;

    /// The terms of the condition this side stands for, canonically spelled, in the order Compose() joins them
    std::vector<wxString> ConditionTerms( bool aIsSecond ) const;

    bool IsAll() const { return Choice() == DRC_SCOPE_CHOICE::ALL; }
};


/**
 * A rule's condition seen as two scopes (design section 3.4), and back.
 */
struct DRC_RULE_SCOPES
{
    DRC_RULE_SCOPE m_first;
    DRC_RULE_SCOPE m_second;

    /// True when the condition cannot be split: it is shown whole in #m_fullQuery and the two scopes are empty
    bool     m_isFullQuery = false;
    wxString m_fullQuery;

    bool operator==( const DRC_RULE_SCOPES& aOther ) const = default;

    /**
     * Split a condition at its top-level `&&`. A top-level `||`, or a term that mentions both `A` and `B`, makes it a
     * Full Query.
     *
     * @param aCondition is the rule's condition text, possibly empty.
     * @param aFirstLayer is the layer clause of the rule (a layer name or "inner" or "outer"), or empty.
     */
    static DRC_RULE_SCOPES Split( const wxString& aCondition, const wxString& aFirstLayer = wxEmptyString );

    /**
     * The condition the scopes stand for, in the canonical spelling: net, net class, layer, then the verbatim terms,
     * first object before second, joined by ` && `. The first object's layer is left out; it is the layer clause.
     */
    static wxString Compose( const DRC_RULE_SCOPES& aScopes );

    /**
     * Join the scopes back into a condition. When the scopes are what Split() gives for aOriginal, the answer is
     * aOriginal itself, byte for byte; otherwise it is Compose().
     */
    static wxString Join( const DRC_RULE_SCOPES& aScopes, const wxString& aOriginal,
                          const wxString& aFirstLayer = wxEmptyString );
};


/// Where a row's values live
enum class DRC_RULE_ROW_SOURCE
{
    DOCUMENT_RULE, ///< An entry of the rules document (the `.kicad_dru`)
    NET_CLASS,     ///< A value of a net class
    BOARD_DEFAULT, ///< A board setting, or the default net class
    FIXED          ///< A row the engine always has, with nothing to edit
};


/// One value of a net class or default row, in internal units
struct DRC_RULE_ROW_VALUE
{
    wxString m_attribute;
    int      m_value = 0;
    size_t   m_carrierIndex = 0; ///< Which value of its source this is; SetValue() takes the index in the row
};


/**
 * A row of the editor's tables: a rule of the document, a net class value or a board default, presented alike.
 */
struct DRC_RULE_ROW
{
    DRC_RULE_KIND_ID    m_kind = DRC_RULE_KIND_ID::CUSTOM;
    DRC_RULE_ROW_SOURCE m_source = DRC_RULE_ROW_SOURCE::DOCUMENT_RULE;

    wxString m_name;
    wxString m_comment;

    /// 1 is the rule that wins; the numbers run over the kind's rows in the order the engine reads them
    int m_priority = 0;

    DRC_RULE_SCOPES m_scopes;
    wxString        m_firstScopeText;
    wxString        m_secondScopeText; ///< Empty for a unary kind

    /// The constraint text of a rule, or the values of a net class or default row
    wxString m_attributeSummary;

    /// Index in DRC_RULE_DOCUMENT::Entries() for a document rule, else -1
    int m_documentIndex = -1;

    /// The net class a net class row writes to
    wxString m_netClassName;

    std::vector<DRC_RULE_ROW_VALUE> m_values;

    /// "Value of net class HV", or an empty string for a rule of the document
    wxString m_sourceNote;

    /// A net class, default or fixed row cannot be deleted, disabled, renamed or re-scoped
    bool CanBeRemoved() const { return m_source == DRC_RULE_ROW_SOURCE::DOCUMENT_RULE; }
};


/// A board minimum that a rule below it would make a lie (design decision 11), and what it is lowered to
struct DRC_FLOOR_CHANGE
{
    wxString m_name;    ///< "Minimum clearance" or "Minimum hole clearance"
    int      m_current; ///< The board's minimum, in internal units
    int      m_lowered; ///< The smallest value of an enabled rule of the kind, below m_current
};


/**
 * The rows the editor shows, built from the rules document, the net classes and the board's defaults, with no GUI.
 *
 * Within a kind the rows are the document's rules (the last in the file has priority 1), then the net class rows, then
 * the default row, which is the order the engine reads them in. Editing a net class or default value writes the class
 * or the board settings; the document is never touched by it.
 */
class DRC_RULE_VIEW
{
public:
    DRC_RULE_VIEW( BOARD* aBoard, DRC_RULE_DOCUMENT* aDocument );

    /// Build the rows again, after the document, the net classes or the settings changed
    void Rebuild();

    /// The units the attribute summaries are written in. The default is millimeters.
    void SetUnits( EDA_UNITS aUnits );

    /**
     * The smallest `min` a rule's text gives to one constraint, or nothing when it sets none.
     *
     * @param aRuleText is the text of one rule, as the rules file holds it.
     */
    static std::optional<int> MinimumOf( const wxString& aRuleText, DRC_CONSTRAINT_T aConstraint );

    /**
     * The board minimums that an enabled rule of the document undercuts (clearance and hole clearance), each with the
     * value it would be lowered to. A minimum is never raised.
     */
    std::vector<DRC_FLOOR_CHANGE> FloorChanges( const BOARD_DESIGN_SETTINGS& aSettings ) const;

    /// Lower the board minimums that FloorChanges() lists. Returns what was changed.
    std::vector<DRC_FLOOR_CHANGE> ApplyFloors( BOARD_DESIGN_SETTINGS& aSettings ) const;

    const std::vector<DRC_RULE_ROW>& Rows() const { return m_rows; }

    /// Indices into Rows() of the rows of one kind, in priority order
    std::vector<int> RowsOfKind( DRC_RULE_KIND_ID aKind ) const;

    /**
     * Write one value of a net class or default row to its source. Returns false for any other row, an unknown
     * attribute or a value no larger than zero.
     */
    bool SetValue( int aRow, size_t aAttribute, int aValue );

private:
    void addDocumentRows();
    void addCarrierRows();
    void numberPriorities();

    DRC_RULE_KIND_ID classify( DRC_RULE_KIND_ID aBase, const DRC_RE_LOADED_PANEL_ENTRY& aEntry ) const;

    BOARD*             m_board;
    DRC_RULE_DOCUMENT* m_document;
    EDA_UNITS          m_units = EDA_UNITS::MM;

    std::vector<DRC_RULE_ROW> m_rows;
};

#endif // DRC_RULE_VIEW_H
