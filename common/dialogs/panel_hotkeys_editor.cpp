/*
 * This program source code file is part of KICAD, a free EDA CAD application.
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

#include <advanced_config.h>
#include <confirm.h>
#include <gestfich.h>
#include <hotkeys_basic.h>
#include <kiway_player.h>
#include <panel_hotkeys_editor.h>
#include <wildcards_and_files_ext.h>
#include <tool/action_manager.h>
#include <tool/tool_manager.h>
#include <widgets/button_row_panel.h>
#include <widgets/ui_common.h>
#include <wx/choice.h>
#include <wx/filedlg.h>
#include <wx/sizer.h>
#include <wx/srchctrl.h>
#include <wx/stattext.h>
#include <wx/txtstrm.h>
#include <wx/wfstream.h>

#include <set>
#include <i18n_utility.h>


/**
 * Helper function to add a filter box to a panel, with some
 * sensible defaults for that purpose.
 *
 * @param  aParent          The parent widget/panel
 * @param  aDescriptiveText The text to show when the box is empty.
 * @return                  A newly constructed filter box - the caller owns it
 */
static wxSearchCtrl* CreateTextFilterBox( wxWindow* aParent, const wxString& aDescriptiveText )
{
    wxSearchCtrl* search_widget = new wxSearchCtrl( aParent, wxID_ANY );

    search_widget->ShowSearchButton( false );
    search_widget->ShowCancelButton( true );

    search_widget->SetDescriptiveText( aDescriptiveText );

#ifdef __WXGTK__
    // wxSearchCtrl vertical height is not calculated correctly on some GTK setups
    // See https://gitlab.com/kicad/code/kicad/-/issues/9019
    search_widget->SetMinSize( wxSize( -1, aParent->GetTextExtent( wxT( "qb" ) ).y + 10 ) );
#endif

    return search_widget;
}


PANEL_HOTKEYS_EDITOR::PANEL_HOTKEYS_EDITOR( EDA_BASE_FRAME* aFrame, wxWindow* aWindow, bool readOnly ) :
        RESETTABLE_PANEL( aWindow, wxID_ANY, wxDefaultPosition, wxDefaultSize ),
        m_frame( aFrame ),
        m_hotkeyStore()
{
    wxBoxSizer* mainSizer = new wxBoxSizer( wxVERTICAL );
    wxBoxSizer* bMargins = new wxBoxSizer( wxVERTICAL );

    // The interaction profile selector, above the hotkeys it chooses between
    wxBoxSizer*   profileSizer = new wxBoxSizer( wxHORIZONTAL );
    wxStaticText* profileLabel = new wxStaticText( this, wxID_ANY, _( "Interaction profile:" ) );
    m_profileChoice = new wxChoice( this, wxID_ANY );

    for( INTERACTION_PROFILE_ID profile : INTERACTION_PROFILE::AllProfiles() )
    {
        m_profileChoice->Append( INTERACTION_PROFILE::DisplayName( profile ) );
    }

    m_profileChoice->SetToolTip(
            _PRODUCT( "Which way of reaching {product}'s functions is used. Each profile has its own "
                      "default hotkeys and keeps its own customizations." ) );

    profileSizer->Add( profileLabel, 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, KIUI::GetStdMargin() );
    profileSizer->Add( m_profileChoice, 0, wxALIGN_CENTER_VERTICAL, 0 );
    bMargins->Add( profileSizer, 0, wxEXPAND | wxTOP | wxBOTTOM | wxRIGHT, 5 );

    m_selectedProfile = INTERACTION_PROFILE::Active();

    m_filterSearch = CreateTextFilterBox( this, _( "Type filter text" ) );
    bMargins->Add( m_filterSearch, 0, wxEXPAND | wxTOP | wxRIGHT, 5 );

    m_hotkeyListCtrl = new WIDGET_HOTKEY_LIST( this, m_hotkeyStore, readOnly );
    bMargins->Add( m_hotkeyListCtrl, 1, wxEXPAND | wxTOP | wxRIGHT, 5 );

    m_bottomSizer = new wxBoxSizer( wxHORIZONTAL );
    installButtons( m_bottomSizer );

    bMargins->Add( m_bottomSizer, 0, wxEXPAND, 5 );
    mainSizer->Add( bMargins, 1, wxEXPAND, 0 );

#ifdef __WXGTK__

    // It appears that this may have been fixed in wxWidgets 3.2.3.
#if wxVERSION_NUMBER < 3203

    // Work around a bug that clips the text vertically in the wxSearchCtrl on GTK
    m_filterSearch->SetMinSize(
            wxSize( m_filterSearch->GetSize().x, int( m_filterSearch->GetSize().y * 1.6 ) ) );
#endif

#endif

    SetSizer( mainSizer );
    Layout();
    mainSizer->Fit( this );

    // Connect Events
    m_filterSearch->Bind( wxEVT_COMMAND_TEXT_UPDATED, &PANEL_HOTKEYS_EDITOR::OnFilterSearch, this );
    m_profileChoice->Bind( wxEVT_CHOICE, &PANEL_HOTKEYS_EDITOR::OnProfileChoice, this );
}


PANEL_HOTKEYS_EDITOR::~PANEL_HOTKEYS_EDITOR()
{
    m_filterSearch->Unbind( wxEVT_COMMAND_TEXT_UPDATED, &PANEL_HOTKEYS_EDITOR::OnFilterSearch,
                            this );
    m_profileChoice->Unbind( wxEVT_CHOICE, &PANEL_HOTKEYS_EDITOR::OnProfileChoice, this );
}


void PANEL_HOTKEYS_EDITOR::ResetPanel()
{
    m_hotkeyListCtrl->ResetAllHotkeys( true );
}


void PANEL_HOTKEYS_EDITOR::installButtons( wxSizer* aSizer )
{
    BUTTON_ROW_PANEL::BTN_DEF_LIST l_btn_defs = {
        {
            wxID_RESET,
            _( "Undo All Changes" ),
            _( "Undo all changes made so far in this dialog" ),
            [this]( wxCommandEvent& )
            {
                m_hotkeyListCtrl->ResetAllHotkeys( false );
            }
        },
        {
            wxID_ANY,
            _( "Import Hotkeys..." ),
            _( "Import hotkey definitions from an external file, replacing the current values" ),
            [this]( wxCommandEvent& )
            {
                ImportHotKeys();
            }
        }
    };

    if( ADVANCED_CFG::GetCfg().m_HotkeysDumper )
    {
        // Add hotkeys dumper (does not need translation, it's a dev tool only)
        l_btn_defs.push_back( {
                wxID_ANY, wxT( "Dump Hotkeys" ), wxEmptyString,
                [this]( wxCommandEvent& )
                {
                    dumpHotkeys();
                }
            } );
    }

    const BUTTON_ROW_PANEL::BTN_DEF_LIST r_btn_defs = {
    };

    auto btnPanel = std::make_unique<BUTTON_ROW_PANEL>( this, l_btn_defs, r_btn_defs );

    aSizer->Add( btnPanel.release(), 1, wxEXPAND | wxALL, KIUI::GetStdMargin() );
}


bool PANEL_HOTKEYS_EDITOR::TransferDataToWindow()
{
    // The keys the profile takes are an editor's own, so the defaults are those of the editor this is opened from
    std::string editorScope = m_frame ? ACTION_MANAGER::EditorScopeOf( m_frame->GetFrameType() ) : std::string();

    m_hotkeyStore.SetEditorScope( editorScope );
    m_hotkeyStore.Init( m_actions, true );

    // The store starts from the actions' resolved keys, which are the active profile's
    m_selectedProfile = INTERACTION_PROFILE::Active();

    // The choice lists the profiles in the order of AllProfiles()
    std::vector<INTERACTION_PROFILE_ID> profiles = INTERACTION_PROFILE::AllProfiles();

    for( size_t ii = 0; ii < profiles.size(); ++ii )
    {
        if( profiles[ii] == m_selectedProfile )
            m_profileChoice->SetSelection( static_cast<int>( ii ) );
    }

    if( !m_hotkeyListCtrl->TransferDataToControl() )
        return false;

    // we may have loaded a query from the saved dialog state, so make sure to run it
    if( !m_filterSearch->IsEmpty() )
        m_hotkeyListCtrl->ApplyFilterString( m_filterSearch->GetValue() );

    return true;
}


bool PANEL_HOTKEYS_EDITOR::TransferDataFromWindow()
{
    if( !m_hotkeyListCtrl->TransferDataFromControl() )
        return false;

    // The keys go to the selected profile's own file, and the profile becomes the active one
    // (for a profile other than KiCad's, only what differs from the profile's defaults)
    PROFILE_HOTKEY_LAYER profileLayer = INTERACTION_PROFILE::BuildHotKeyLayer( m_selectedProfile );

    WriteProfileHotKeyConfig(
            m_actions, profileLayer, profileLayer.m_isActive ? ReadLegacyHotkeyMaps() : LEGACY_HOTKEY_MAPS(),
            INTERACTION_PROFILE::UserHotKeyFilePath( m_selectedProfile ), m_hotkeyStore.GetEditorScope() );
    INTERACTION_PROFILE::SetActive( m_selectedProfile );

    return true;
}


void PANEL_HOTKEYS_EDITOR::OnProfileChoice( wxCommandEvent& aEvent )
{
    m_selectedProfile = INTERACTION_PROFILE::AllProfiles().at( aEvent.GetSelection() );

    PROFILE_HOTKEY_MAP userKeys;
    ReadHotKeyConfig( INTERACTION_PROFILE::UserHotKeyFilePath( m_selectedProfile ), userKeys );

    // Edits made for the other profile are dropped: each profile's file holds only what was accepted
    m_hotkeyStore.SetProfile( m_selectedProfile, userKeys );
    m_hotkeyListCtrl->TransferDataToControl();
}


void PANEL_HOTKEYS_EDITOR::OnFilterSearch( wxCommandEvent& aEvent )
{
    const auto searchStr = aEvent.GetString();
    m_hotkeyListCtrl->ApplyFilterString( searchStr );
}


void PANEL_HOTKEYS_EDITOR::ImportHotKeys()
{
    wxString filename = wxFileSelector( _( "Import Hotkeys File:" ), m_frame->GetMruPath(),
                                        wxEmptyString, FILEEXT::HotkeyFileExtension,
                                        FILEEXT::HotkeyFileWildcard(), wxFD_OPEN,
                                        wxGetTopLevelParent( this ) );

    if( filename.IsEmpty() )
        return;

    std::map<std::string, std::pair<int, int>> importedHotKeys;
    ReadHotKeyConfig( filename, importedHotKeys );
    m_frame->SetMruPath( wxFileName( filename ).GetPath() );

    // Overlay the imported hotkeys onto the hotkey store
    std::set<wxString> ignoredReservedKeys;

    for( HOTKEY_SECTION& section: m_hotkeyStore.GetSections() )
    {
        for( HOTKEY& hotkey: section.m_HotKeys )
        {
            auto imported = importedHotKeys.find( hotkey.m_Actions[0]->GetName() );

            if( imported != importedHotKeys.end() )
            {
                auto importKey = [&]( int aKey, int& aDestination )
                {
                    wxString reservedKeyName;

                    if( m_hotkeyListCtrl->IsReservedHotkey( aKey, &reservedKeyName ) )
                        ignoredReservedKeys.insert( reservedKeyName );
                    else
                        aDestination = aKey;
                };

                importKey( imported->second.first, hotkey.m_EditKeycode );
                importKey( imported->second.second, hotkey.m_EditKeycodeAlt );
            }
        }
    }

    if( !ignoredReservedKeys.empty() )
    {
        wxString keyNames;

        for( const wxString& keyName : ignoredReservedKeys )
        {
            if( !keyNames.IsEmpty() )
                keyNames += wxS( ", " );

            keyNames += keyName;
        }

        DisplayErrorMessage( this, wxString::Format( _( "The imported file assigned reserved hotkeys "
                                                        "(%s). These assignments were ignored." ),
                                                     keyNames ) );
    }

    m_hotkeyListCtrl->TransferDataToControl();
}


void PANEL_HOTKEYS_EDITOR::dumpHotkeys()
{
    wxString filename = wxFileSelector( wxT( "Hotkeys File" ), m_frame->GetMruPath(),
                                        wxEmptyString, FILEEXT::TextFileExtension,
                                        FILEEXT::TextFileWildcard(),
                                        wxFD_SAVE, wxGetTopLevelParent( this ) );

    if( filename.IsEmpty() )
        return;

    wxFileName fn( filename );

    wxFFileOutputStream fileStream( fn.GetFullPath(), "w" );
    wxTextOutputStream stream( fileStream );

    if( !fn.IsDirWritable() || ( fn.Exists() && !fn.IsFileWritable() ) )
        return;

    for( HOTKEY_SECTION& section : m_hotkeyStore.GetSections() )
    {
        stream << wxT( "=== " ) << section.m_SectionName << endl << endl;

        stream << wxT( "[width=\"100%\",options=\"header\",cols=\"20%,15%,65%\"]" ) << endl;
        stream << wxT( "|===" ) << endl;
        stream << _( "| Action | Default Hotkey | Description" ) << endl;

        for( HOTKEY& hk : section.m_HotKeys )
        {
            stream << wxT( "| " ) << hk.m_Actions[0]->GetFriendlyName() << endl;

            if( hk.m_EditKeycode > 0 )
            {
                stream << wxT( "  | kbd:[" ) << KeyNameFromKeyCode( hk.m_EditKeycode ) << ']'
                       << endl;
            }
            else
            {
                stream << wxT( "  |" ) << endl;
            }

            stream << wxT( "  | " ) << hk.m_Actions[0]->GetDescription() << endl;
        }

        stream << wxT( "|===" ) << endl << endl;
    }

    stream.Flush();
    fileStream.Close();
}
