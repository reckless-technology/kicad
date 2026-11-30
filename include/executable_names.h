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

/**
 * KiCad executable names
 * @file executable_names.h
 */

#ifndef INCLUDE__EXECUTABLE_NAMES_H_
#define INCLUDE__EXECUTABLE_NAMES_H_

#include <kicommon.h>
#include <wx/string.h>

/*
 * The programs are named for the product. A Kictium build (KICTIUM_BRANDING) installs "kictium", "kictium-cli" and the
 * editors as "kictium-eeschema" and so on, so that nothing in its package has the name of a program in a KiCad package
 * (docs/reckless/kictium-release.md, decision 2). CMake gives the same names to the files it builds, and to the kiface
 * modules (KIFACE_PREFIX, in config.h).
 *
 * KICAD_PROGRAM_PREFIX is what a program's name starts with. Every program but the project manager, whose name is just
 * the product's, is the prefix and the stock name.
 */
#if defined( KICTIUM_BRANDING )
#define KICAD_PROGRAM_PREFIX "kictium-"
#define KICAD_MANAGER_PROGRAM "kictium"
#define KICAD_CLI_PROGRAM "kictium-cli"
#else
#define KICAD_PROGRAM_PREFIX ""
#define KICAD_MANAGER_PROGRAM "kicad"
#define KICAD_CLI_PROGRAM "kicad-cli"
#endif

extern KICOMMON_API const wxString KICAD_EXE;
extern KICOMMON_API const wxString KICAD_CLI_EXE;
extern KICOMMON_API const wxString CVPCB_EXE;
extern KICOMMON_API const wxString PCBNEW_EXE;
extern KICOMMON_API const wxString EESCHEMA_EXE;
extern KICOMMON_API const wxString GERBVIEW_EXE;
extern KICOMMON_API const wxString PCB_CALCULATOR_EXE;
extern KICOMMON_API const wxString PL_EDITOR_EXE;

/**
 * Give the stock (KiCad) name of a program, from its name in this build.
 *
 * "kictium-eeschema" gives "eeschema", "kictium" gives "kicad" and "kictium-cli" gives "kicad-cli". A name that is not
 * one of this build's program names, including a stock name in a build that does not rename them, is returned as it
 * is. The code that decides what a program is (its settings, its launcher, its place in a build tree) goes by the stock
 * names, which are the names of the sources and of the build directories.
 *
 * @param aProgramName is a program name without a directory or an extension, in any case.
 */
KICOMMON_API wxString GetStockProgramName( const wxString& aProgramName );

#endif  // INCLUDE__EXECUTABLE_NAMES_H_
