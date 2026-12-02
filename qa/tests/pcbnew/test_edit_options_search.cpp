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

/**
 * @file
 * Preferences > PCB Editor > Editing Options is found by the settings search through the labels of its controls, the
 * way every other option on a page is, and the "On-line DRC" check box (#290) is one of them.
 */

#include <qa_utils/wx_utils/unit_test_utils.h>

#include <dialogs/panel_edit_options.h>
#include <widgets/paged_dialog.h>
#include <widgets/wx_treebook.h>
#include <base_units.h>
#include <units_provider.h>
#include <wx/checkbox.h>
#include <wx/panel.h>
#include <wx/srchctrl.h>
#include <wx/treectrl.h>


namespace
{
bool canRunDisplayTests( boost::unit_test::test_unit_id )
{
#ifdef __WXMSW__
    // Parked (#391): the module's application object is a wxAppConsole, which wxMSW casts to wxApp when it creates a
    // top-level window, and a wxApp installed per test leaves the Cadstar import tests after it hanging.
    return false;
#else
    return KI_TEST::CanDoDisplayTests();
#endif
}


/// A Preferences dialog of two pages: a bare one, and the PCB editor's Editing Options
class EDIT_OPTIONS_SEARCH_DIALOG : public PAGED_DIALOG
{
public:
    EDIT_OPTIONS_SEARCH_DIALOG() :
            PAGED_DIALOG( nullptr, wxS( "Editing Options search" ), false, false ),
            m_unitsProvider( pcbIUScale, EDA_UNITS::MM )
    {
        SetEvtHandlerEnabled( false );
        m_treebook->AddPage( new wxPanel( m_treebook ), wxS( "General" ) );
        m_treebook->AddPage( new PANEL_EDIT_OPTIONS( m_treebook, &m_unitsProvider, nullptr, false ),
                             wxS( "Editing Options" ) );
        SetEvtHandlerEnabled( true );
    }

    /// Search for the query once every page has been read, and say whether Editing Options matched
    bool EditingOptionsMatch( const wxString& aQuery )
    {
        wxSearchCtrl* search = dynamic_cast<wxSearchCtrl*>( FindWindowByName( wxSearchCtrlNameStr, this ) );
        BOOST_REQUIRE( search );
        search->SetValue( aQuery );

        for( size_t page = 0; page <= m_treebook->GetPageCount(); ++page )
        {
            wxIdleEvent event;
            ProcessWindowEvent( event );

            if( !event.MoreRequested() )
                break;
        }

        return m_treebook->GetTreeCtrl()->IsBold( m_treebook->GetPageTreeItem( 1 ) );
    }

private:
    UNITS_PROVIDER m_unitsProvider;
};
} // namespace


BOOST_AUTO_TEST_SUITE( EditOptionsSearch, *boost::unit_test::precondition( canRunDisplayTests ) )


BOOST_AUTO_TEST_CASE( OnlineDrcIsFoundByItsLabel )
{
    EDIT_OPTIONS_SEARCH_DIALOG* dialog = new EDIT_OPTIONS_SEARCH_DIALOG();

    // The words of "On-line DRC", whole and in part, and a neighbor in the same Miscellaneous group for comparison
    for( const wxString query :
         { wxS( "drc" ), wxS( "on-line" ), wxS( "on-line drc" ), wxS( "DRC on-line" ), wxS( "page limits" ) } )
        BOOST_CHECK_MESSAGE( dialog->EditingOptionsMatch( query ), "the search for '" << query << "' misses the page" );

    BOOST_CHECK( !dialog->EditingOptionsMatch( wxS( "no such option" ) ) );

    dialog->Destroy();
}


BOOST_AUTO_TEST_CASE( OnlineDrcIsAShownCheckBoxOfTheMiscellaneousGroup )
{
    wxPanel*            parent = new wxPanel( nullptr );
    UNITS_PROVIDER      unitsProvider( pcbIUScale, EDA_UNITS::MM );
    PANEL_EDIT_OPTIONS* panel = new PANEL_EDIT_OPTIONS( parent, &unitsProvider, nullptr, false );
    wxCheckBox*         onlineDrc = dynamic_cast<wxCheckBox*>( panel->FindWindowByLabel( wxS( "On-line DRC" ) ) );

    BOOST_REQUIRE( onlineDrc );
    BOOST_CHECK_EQUAL( onlineDrc->GetLabelText(), wxString( wxS( "On-line DRC" ) ) );
    BOOST_CHECK( onlineDrc->IsShown() );
    BOOST_CHECK( !onlineDrc->GetToolTipText().IsEmpty() );

    parent->Destroy();
}


BOOST_AUTO_TEST_SUITE_END()
