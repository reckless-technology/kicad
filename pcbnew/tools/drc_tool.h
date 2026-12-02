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

#ifndef DRC_TOOL_H
#define DRC_TOOL_H

#include <board_commit.h>
#include <kiid.h>
#include <board.h>
#include <pcb_marker.h>
#include <geometry/seg.h>
#include <geometry/shape_poly_set.h>
#include <memory>
#include <vector>
#include <tools/pcb_tool_base.h>


#define DRC_TOOL_NAME "pcbnew.DRCTool"


class PCB_EDIT_FRAME;
class DIALOG_DRC;
class DRC_ITEM;
class WX_PROGRESS_REPORTER;
class DRC_ENGINE;
class DIALOG_DESIGN_RULE_CHECK;
struct DRC_BATCH_OPTIONS;


class DRC_TOOL : public PCB_TOOL_BASE
{
public:
    DRC_TOOL();
    ~DRC_TOOL();

    /// @copydoc TOOL_INTERACTIVE::Reset()
    void Reset( RESET_REASON aReason ) override;

    /**
     * Opens the DRC dialog.  The dialog is only created if it is not already in existence.
     *
     * @param aParent is the parent window for modal invocations.  If nullptr, the parent will
     * be the PCB_EDIT_FRAME and the dialog will be modeless.
     */
    void ShowDRCDialog( wxWindow* aParent );

    int ShowDRCDialog( const TOOL_EVENT& aEvent );

    /// T D: the Design Rule Checker dialog, which runs the batch check when it is asked to
    int ShowCheckerDialog( const TOOL_EVENT& aEvent );

    /// C C: the batch check with the saved settings, and no dialog
    int CompileDRC( const TOOL_EVENT& aEvent );

    /// T M: delete the violations from the board; waived ones stay
    int ResetErrorMarkers( const TOOL_EVENT& aEvent );

    /// Shift+V: show the Messages panel on the violations
    int BrowseViolations( const TOOL_EVENT& aEvent );

    /**
     * Run the batch check as \a aOptions say, in place of the markers the board has: the markers it finds go to the
     * board, which fills the Messages panel and the overlay, and the Messages panel is shown when it is done.
     */
    void RunBatch( const DRC_BATCH_OPTIONS& aOptions );

    DIALOG_DRC* GetDRCDialog() { return m_drcDialog; }

    /**
     * Check to see if the DRC_TOOL dialog is currently shown
     */
    bool IsDRCDialogShown();

    /**
     * Check to see if the DRC engine is running the tests
     */
    bool IsDRCRunning() const { return m_drcRunning; }

    /**
     * Close and free the DRC dialog.
     */
    void DestroyDRCDialog();

    std::shared_ptr<DRC_ENGINE> GetDRCEngine() { return m_drcEngine; }

    /**
     * Run the DRC tests.
     */
    void RunTests( PROGRESS_REPORTER* aProgressReporter, bool aRefillZones,
                   bool aReportAllTrackErrors, bool aTestFootprints );

    int PrevMarker( const TOOL_EVENT& aEvent );
    int NextMarker( const TOOL_EVENT& aEvent );
    int CrossProbe( const TOOL_EVENT& aEvent );

    /**
     * A more "active" CrossProbe which will open the DRC dialog if it is closed.  Used when
     * double-clicking on a marker.
     */
    void CrossProbe( const PCB_MARKER* aMarker );

    int ExcludeMarker( const TOOL_EVENT& aEvent );

    wxString FixDRCErrorMenuText( const std::shared_ptr<RC_ITEM>& aDRCItem );
    void FixDRCError( const std::shared_ptr<RC_ITEM>& aDRCItem );

private:
    /// Set up handlers for various events.
    void setTransitions() override;

    /**
     * Update needed pointers from the one pointer which is known not to change.
     */
    void updatePointers( bool aDRCWasCancelled );

    EDA_UNITS userUnits() const { return m_editFrame->GetUserUnits(); }

    /// Delete the board's DRC markers (and the waived ones too when \a aIncludeExclusions), view and all
    void deleteMarkers( bool aIncludeExclusions );

    /// Go to the next (\a aStep 1) or previous (-1) violation: show and select it
    void stepMarker( int aStep );

private:
    PCB_EDIT_FRAME*             m_editFrame;
    BOARD*                      m_pcb;
    DIALOG_DRC*                 m_drcDialog;
    bool                        m_drcRunning;
    std::shared_ptr<DRC_ENGINE> m_drcEngine;
    KIID                        m_lastMarkerId; ///< The violation Next and Previous Marker went to last
};


#endif  // DRC_TOOL_H
