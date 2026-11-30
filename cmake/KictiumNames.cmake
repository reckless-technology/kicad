# The names a package is installed under: programs, kiface modules, install directories and bundles.
#
# Off, every name is the stock KiCad one. On (KICTIUM_BRANDING), nothing a Kictium package installs can have the name of
# something an installed KiCad package installs, so the two can be installed side by side
# (docs/reckless/kictium-release.md, sections 2.2 to 2.5 and decisions 2 and 5).
#
# Variables set here:
#
#   KICAD_INSTALL_NAME        the directory name under share/, lib/ and doc: "kicad" or "kictium"
#   KICAD_APP_ID              the application identifier: "com.recklesstechnology.kictium" (reverse domain, then name)
#   KICAD_PROGRAM_PREFIX      what every program but the manager starts with: "" or "kictium-"
#   KICAD_PROGRAM_KICAD       the project manager: "kicad" or "kictium"
#   KICAD_PROGRAM_CLI         "kicad-cli" or "kictium-cli"
#   KICAD_PROGRAM_EESCHEMA, _PCBNEW, _GERBVIEW, _PL_EDITOR, _PCB_CALCULATOR, _CVPCB
#                             the editors, with the prefix; the CMake targets keep their names
#   KICAD_KIFACE_PREFIX       the start of a kiface module's file name: "_" or "_kictium-"
#   KICAD_DISPLAY_NAME        the product name in a launcher's Name: "KiCad" or "Kictium"
#   KICAD_BUNDLE_ID_BASE      what an editor's macOS bundle identifier starts with: "org.kicad" or the app id
#   KICAD_BUNDLE_TITLE_PREFIX what an editor's bundle display name starts with: "" or "Kictium "
#   KICAD_COPYRIGHT           the copyright line of a bundle or a Windows resource: extended, never replaced
#   KICAD_BUNDLE_NAME         the macOS bundle name, "KiCad" or "Kictium"
#
# The CMake targets keep their names (kicad, eeschema, pcbnew, ...): only what is built and installed is renamed.

if( KICTIUM_BRANDING )
    set( KICAD_INSTALL_NAME "kictium" )
    set( KICAD_APP_ID "com.recklesstechnology.kictium" )
    set( KICAD_PROGRAM_PREFIX "kictium-" )
    set( KICAD_PROGRAM_KICAD "kictium" )
    set( KICAD_PROGRAM_CLI "kictium-cli" )
    set( KICAD_KIFACE_PREFIX "_kictium-" )
    set( KICAD_BUNDLE_NAME "Kictium" )
    set( KICAD_DISPLAY_NAME "Kictium" )
    set( KICAD_BUNDLE_ID_BASE "${KICAD_APP_ID}" )
    set( KICAD_BUNDLE_TITLE_PREFIX "Kictium " )
    set( KICAD_COPYRIGHT "Copyright The KiCad Developers and Reckless Technology" )
else()
    set( KICAD_INSTALL_NAME "kicad" )
    set( KICAD_APP_ID "org.kicad.kicad" )
    set( KICAD_PROGRAM_PREFIX "" )
    set( KICAD_PROGRAM_KICAD "kicad" )
    set( KICAD_PROGRAM_CLI "kicad-cli" )
    set( KICAD_KIFACE_PREFIX "_" )
    set( KICAD_BUNDLE_NAME "KiCad" )
    set( KICAD_DISPLAY_NAME "KiCad" )
    set( KICAD_BUNDLE_ID_BASE "org.kicad" )
    set( KICAD_BUNDLE_TITLE_PREFIX "" )
    set( KICAD_COPYRIGHT "Copyright The KiCad Developers" )
endif()

set( KICAD_PROGRAM_EESCHEMA "${KICAD_PROGRAM_PREFIX}eeschema" )
set( KICAD_PROGRAM_PCBNEW "${KICAD_PROGRAM_PREFIX}pcbnew" )
set( KICAD_PROGRAM_GERBVIEW "${KICAD_PROGRAM_PREFIX}gerbview" )
set( KICAD_PROGRAM_PL_EDITOR "${KICAD_PROGRAM_PREFIX}pl_editor" )
set( KICAD_PROGRAM_PCB_CALCULATOR "${KICAD_PROGRAM_PREFIX}pcb_calculator" )
set( KICAD_PROGRAM_CVPCB "${KICAD_PROGRAM_PREFIX}cvpcb" )
