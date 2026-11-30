# KiCad, Reckless build

This is a modified version of [KiCad](https://www.kicad.org), maintained by Reckless Technology
(github.com/reckless-technology/kicad). It is not an official KiCad release and is not endorsed by the KiCad project.

- **Based on:** KiCad's development line (upstream `master`, gitlab.com/kicad/code/kicad), which becomes KiCad 11.
  Files it saves use the KiCad 11 development format, which KiCad 10 cannot open.
- **Modified:** from 2026-11-22. Branch `reckless/main` is upstream `master` plus our changes, rebased onto upstream
  only when we choose to; every change is a separate commit, listed by `git log upstream/master..reckless/main`.
- **License:** unchanged, GNU GPL version 3 or later (see `LICENSE` and `LICENSE.README`), as for KiCad itself.
- **Builds** identify themselves with a `-reckless` suffix in Help > About.
- **Kictium:** the name this build will be released under. The CMake option `KICTIUM_BRANDING` (on by default since
  2026-11-29) makes the programs call themselves Kictium and print the Kictium version beside the KiCad one;
  `-DKICTIUM_BRANDING=OFF` gives the stock KiCad-named build. See `NOTICE` and `docs/reckless/kictium-release.md`.

## What we change and why

Fixes first: the Altium importer faults we met converting our own designs, each also reported upstream
(gitlab.com/kicad/code/kicad issues #26126-#26133). Each fix starts on its own `fix/*` branch from `reckless/main`
and lands as one commit. We don't offer the changes back to KiCad unless KiCad asks for them.

House fonts (#47): our installed build uses Noto Serif for menus, dialogs and panels, and Monaspace Xenon for
fixed-width text (the custom rules editor, text-variable fields, the scripting console). Two mechanisms, both behind
the `KICAD_HOUSE_FONTS` option, on when `KICAD_VERSION_EXTRA` is `reckless` and off otherwise, so a build without it is
stock KiCad:
- Fixed-width: on Linux the desktop entries start each program through `env` with `FONTCONFIG_FILE` pointing at
  `share/kicad/fonts/fonts.conf`, which includes the system configuration and maps `monospace` to Monaspace Xenon, so
  only KiCad's processes see it. Starting a program by hand from a shell skips the entries.
- Proportional: with wxGTK, `PGM_BASE::InitPgm()` calls `KIPLATFORM::UI::SetInterfaceFontFamily( "Noto Serif" )`
  before any window exists, whatever started the program. It swaps only the family in the desktop's `gtk-font-name`,
  keeping its size, at application priority, which holds over the desktop's XSETTINGS font. If Noto Serif is not
  installed the desktop font is left alone.

Bundled (#127): the house build carries Noto Serif and Monaspace Xenon (Regular and Bold, with their OFL texts, from
`resources/fonts/house/`, whose README names the source commit) and installs them in KiCad's data directory
(`share/kicad/fonts/house`; `Contents/SharedSupport/fonts/house` in the macOS bundle), on all three platforms. The
first use of `Fontconfig()` adds that directory to the process's own fontconfig (`FcConfigAppFontAddDir`, in
`FONTCONFIG::AddApplicationFontDirectory`), so `FindFont( "Noto Serif" )` and `FindFont( "Monaspace Xenon" )` succeed
with nothing installed on the system, whatever started the program, and the schematic default (#48) and the overlay font
(#50) find the faces. The Linux `FONTCONFIG_FILE` launcher entry is now needed only for the `monospace` alias. The
interface font on Windows and macOS is the platform sessions' part: `KIPLATFORM::UI::RegisterPrivateFonts()` and
`SetInterfaceFontFamily()` are called on every platform and are empty on wxMSW and wxOSX until they add it.

Schematic text defaults to Noto Serif (#48): `appearance.default_font` ships as Noto Serif when fontconfig lists that
family, and as the KiCad stroke font otherwise. New text carries no font of its own, so it follows the setting when
drawn. The choice is made when the settings object is built, because fontconfig answers a missing family with some other
font, never the stroke font. No migration touches the key: a file that names a font keeps it. Text saved with no face of
its own, which includes every pin's name and number and most fields, follows the setting too, so existing schematics
draw and plot in Noto Serif; the preference set back to "KiCad Font" restores the stroke font.

PCB text has a default font face too (#49), set per layer class in Board Setup > Text & Graphics Defaults beside size,
thickness and italic, stored in `BOARD_DESIGN_SETTINGS` (`defaults.silk_text_font`, `copper`, `fab` and `other`, in the
`.kicad_pro`). It has three states: **not set**, the empty string, which is the default and what an absent key reads as
(shown as "(not set)" in the grid); an explicit "KiCad Font", the stroke font; or a face. Not set leaves everything as it
was: `StyleFromSettings()` keeps the face an existing item has, so restyling a footprint's fields, the netlist update and
the global edit dialog never strip a face, and the drawing tools give new items no font. An explicit "KiCad Font" or a
face is applied by `StyleFromSettings()` and by the text, text box and dimension tools. A board with "Embed fonts" on
embeds the fonts its items use, and `BOARD::GetFonts()` now includes footprint fields and text as well as board
drawings.

The footprint editor's own defaults have the same setting (#85), with the same three states and the same grid column, in
Preferences > Footprint Editor > Defaults, stored in the footprint editor settings (`design_settings.silk_text_font`,
`copper`, `fab` and `others`). A new footprint's reference, value and default text items take it, as do fields added
in the footprint properties and text drawn in the footprint editor. Not set leaves them in the stroke font, as before.

Editor overlay text is in the house font too (#50): pad numbers and net names on pads, tracks and vias, drawn by the
OpenGL and Vulkan canvases from a built-in bitmap font (a multichannel signed distance field atlas). The house build
compiles that atlas from Monaspace Xenon Regular (`common/gal/opengl/bitmap_font_xenon_*.c`, OFL text beside them)
instead of upstream's Ubuntu Mono, which a build without `KICAD_HOUSE_FONTS` keeps byte for byte. It has upstream's
1235 codepoints and encoding; the 548 Xenon lacks (Greek Extended, most of Latin Extended-B, some Cyrillic, private-use
symbols) keep Ubuntu Mono's glyphs, centered in Xenon's advance. `tools/gal_bitmap_font/make_house_atlas.py` rebuilds
it, and its README names the tool, the font and the command. The measure tool's labels, which need a drop shadow the
bitmap font cannot draw, use Xenon Bold as outlines in the house build when Xenon is installed.

`appearance.overlay_font` in `kicad_common.json` ("Overlay font" in Preferences > Common) can put the overlay text in
any other installed face instead, drawn as outline glyphs, which costs more: on the demos/video board a full repaint
of every item took about six times as long. It ships as "KiCad Font", the built-in font. The schematic's bitmap
stand-in for selected text too small to read always keeps the built-in font.

The canvases have a Reckless color theme (#65, piece 1), a built-in theme named "Reckless" beside KiCad Default and
KiCad Classic, for the schematic, symbol, PCB and footprint editors, gerbview and the 3D viewer. It is dark, on the
near-black plate of the Reckless apps, with cream ink for text and amber for selection and highlight in the schematic
editors. Every layer color was chosen by its WCAG contrast against the canvas, so that layers differ by lightness first
and hue second: `tools/reckless/reckless_color_theme.py` holds the look's colors, each cited to its source, and a
contrast ratio per item; it writes `common/settings/reckless_color_theme.json` and prints the contrast table, and
`--check` (the `reckless_color_theme_is_current` test) fails when the two drift apart. The file is built into kicommon
and holds no parameters once loaded, so a settings reload or reset never changes it. The `KICAD_HOUSE_THEME` option, on
when `KICAD_VERSION_EXTRA` is `reckless`, makes it the theme a new configuration starts in, and the 3D viewer's "user"
theme is made from it; a color print starts in KiCad Default, since paper is white. An existing configuration keeps
the theme it names. To go back to upstream's look, pick KiCad Default in Preferences > Colors in each editor. In the
PCB and footprint editors, selection and net highlight are not theme colors: KiCad brightens the item's own color and
dims the rest, so they are not amber there.

The icons have a third set, "Reckless" (#65, piece 3), beside Light and Dark in Preferences > Common > Icon theme
(`appearance.icon_theme`, `ICON_THEME::RECKLESS`, `BITMAP_INFO::THEME::RECKLESS`). It is KiCad's own dark set recolored
by `tools/reckless/reckless_icon_recolor.py`, never by hand: the script writes `resources/bitmaps_png/sources/reckless/`
(709 SVGs, 6.2 MB, one for each dark one) and CMake's `THEMES` list makes the PNGs from them the way it does for Light and Dark
(`MAINTAIN_PNGS`, Inkscape, zopflipng), named `*_reckless_<size>.png` (2725 files, 2.6 MiB, one for each dark PNG the icon table names). The rule changes color values only: a gray
becomes cream's hue at a monotonic luminance map (the dark set's glyph color `#ded3dd` becomes the look's cream
`#e8dcc8`), the blue accent becomes amber at the same luminance, a yellow highlight becomes amber, and green and gold
keep their hue and luminance. The pink red that means delete or error is moved darker, `#f2647e` becoming `#cb3f5e`,
so that it is at least 2.1:1 below amber by luminance and 3.1:1 above the panel (3.64:1 on `#1b1a1d`), because
luminance, not hue, is how these icons are told apart. Where a rule would merge two colors that stood apart in one
icon, the script tries the variants named in `VARIANTS` for that icon, and `generate --check` (the
`reckless_icon_set_is_current` test) fails when a file is not what the script makes. KiCad's own application icons
(`icon_*.svg`) are copied unchanged: they are its branding and carry no Reckless mark. The set is the default for a new
configuration under `KICAD_HOUSE_THEME`; Light, Dark and Automatic keep their meaning and an existing configuration
keeps the choice it names. An upstream build keeps the Reckless PNGs out of `images.tar.gz`, hides the Reckless
choice, and is otherwise unchanged; the committed Light and Dark SVGs and PNGs are untouched.

The Altium-style interaction profile (#133, step 1 is #134) is a setting, `input.interaction_profile` in
`kicad_common.json`, with two values: `kicad`, stock KiCad ("KiCad" in Preferences), and `altium` ("Altium-style"). A
selector at the top of Preferences > Hotkeys chooses it, and changing it re-applies hotkeys in every open frame (the
`INTERACTION_PROFILE_CHANGED` flag of `CommonSettingsChanged`; `TOOLS_HOLDER::InteractionProfileChanged()` is the
empty hook where step 2 rebuilds menus). The design is `docs/reckless/interaction-profile.md`. Hotkeys resolve in
layers: compiled default, then the legacy file, then the profile's table, then the user's file. The table is
`common/interaction/altium.hotkeys`, in the `user.hotkeys` format and embedded at build time like the color theme, and a
key it binds is taken from every action it does not name, so a stock single-letter default never fights a profile key.
Each profile has its own user file, `user.hotkeys` for `kicad` and `user.altium.hotkeys` for `altium`, so switching
never destroys a customization, and "Reset to defaults" in the hotkey editor means the selected profile's defaults.
With `kicad` the resolved hotkeys are exactly the compiled defaults and no code path changes. The code is in
`common/interaction/` and `include/interaction_profile.h`; the active profile is read from the common settings through
`Pgm()`, never from a static, because `common` is linked into every module and a static there is one copy for each. The
Altium-style table holds the roots of the key sequences and the direct keys of tables 6.2 and 6.4 for the actions that
exist (step 3, #136; what is left out is listed at the top of the file). A key is taken in the scope of the action that
binds it: a `common.` action takes it in every editor, an `eeschema.` or `pcbnew.` one in its editor only, so the two
editors can give a key different meanings. The `KICAD_HOUSE_INTERACTION` option only chooses which profile a new
configuration starts with: on when `KICAD_VERSION_EXTRA` is `reckless`, like the other house options, so a new
configuration, and one that predates the setting, starts in `altium`; an existing configuration keeps the profile it
names. Menus are data (step 2, #135): `MENU_DEF`
(`include/menu_def.h`, `common/interaction/menu_def.cpp`) is a declarative tree of labels with `&` mnemonics, actions,
submenus, separators and named slots, with no wx widgets in it, so the key-sequence engine of step 3 can read the
same tree. `BuildMenuBar()` and `BuildActionMenu()` turn a tree into menus, and `BuildConditionalMenu()` into one
whose entries follow the selection (for step 14's right-click menus). The schematic's and the PCB editor's trees are
`SchAltiumMenuBar()` (`eeschema/interaction/sch_menus_altium.cpp`) and `PcbAltiumMenuBar()`
(`pcbnew/interaction/pcb_menus_altium.cpp`), from tables 6.1 and 6.3 of the note, each with a short list of deliberate
omissions that the tests use. With the profile `altium`, each editor's `doReCreateMenuBar()` builds its bar from its
tree (`createInteractionProfileMenuBar()`) and returns; with `kicad` the stock code runs unchanged. Switching profile
rebuilds the bar because `CommonSettingsChanged()` already does.

Key sequences (step 3, #136; `include/key_sequence.h`, `common/interaction/key_sequence.cpp`,
`common/tool/key_sequence_controller.cpp`). A sequence is a path of mnemonics through the same trees, so the menu bar and
the keys cannot drift: `P` `V` `N` is Place, Directives, No Connect Flag. `KEY_SEQUENCE` is the state machine (no wx
widgets, no timer; it is tested without a GUI) and `KEY_SEQUENCE_CONTROLLER`, which the tool manager makes when the first
root runs, owns the hint timer, the status bar and the popup. The roots are real `AS_GLOBAL` actions that the profile
table binds to their letters: `common.Sequence.place`, `.edit`, `.move`, `.select`, `.deselect`, `.align`, `.jump`,
`.view`, `.project`, `.design`, `.tools`, `.reports`, `.options` and `.file` in both editors, `eeschema.Sequence.zoom`
(`Z`) and `pcbnew.Sequence.route` (`U`) and `.nets` (`N`). A root runs `TOOL_MANAGER::BeginKeySequence()`; a pending
sequence reads the next key at the top of `TOOL_MANAGER::DispatchHotKey()` before any hotkey does (`Esc` arrives there
as a cancel event, and a mouse button abandons the sequence), so with the stock profile, where no root has a key, no
controller exists and dispatch is the stock path. An action of the active tool keeps its letter inside a command
through the ordinary rule that a context action beats a global one. `MENU_DEF` has two additions for the engine: an
entry can be `KeyOnly()` (the menu builders skip it: the second way to type an action, or a popup such as `Z`) and a leaf
can `ByKey()` run another action than its menu entry (View > Zoom In zooms about the window center, `V` `I` about the
cursor). After `input.key_sequence_hint_delay_ms` (300, 0 for at once; in `kicad_common.json`, no preferences page yet)
without the next key the popup of the pending menu is shown at the cursor, built by the menu bar's own builder, and its
native mnemonics take over (the engine has consumed the keys typed so far, so none is lost while it maps); a sequence
completed before the delay shows nothing. The keys typed so far show in the status bar's tool field (`P ›`). On macOS
the popup carries the letters as accelerator text (`MENU_DEF::WithLetterHints()`, compiled for `__WXMAC__` only and
not run there).

## Keeping up with upstream

`reckless/main` is rebased onto upstream `master` only when Jonny asks for it, never on a schedule, so a rebase never
lands in the middle of fixes in progress (#24). When it is:

1. `git fetch upstream master`. If `reckless/main` already sits on it, there's nothing to do.
2. Tag the current head `pre-rebase/YYYY-MM-DD` and push the tag. A rebase rewrites every commit of ours, and the
   tag keeps the old SHAs reachable for anything that cites them.
3. Rebase on a branch `rebase/YYYY-MM-DD`. If a conflict can't be resolved mechanically, abort, open a `bug` issue
   naming the files and commits, and stop. Nothing is pushed.
4. Build with clang-20 and run the Altium import suites (`qa_eeschema` and `qa_pcbnew`, `Altium*`). Compare the
   warning count with the previous build.
5. `git push --force-with-lease=reckless/main:<old head> origin rebase/YYYY-MM-DD:reckless/main`, then rebase any
   open `fix/*` branches onto the new `reckless/main`.
6. Install. Comment on the rebase's issue with the old and new upstream base, the number of our commits and the test results.

## Building

As for KiCad (dev-docs.kicad.org, "Building on Linux"), with clang-20. We configure with
`-DCMAKE_BUILD_TYPE=RelWithDebInfo -DCMAKE_INSTALL_PREFIX=/opt/kicad-reckless -DKICAD_VERSION_EXTRA=reckless
-DCMAKE_C_COMPILER=clang-20 -DCMAKE_CXX_COMPILER=clang++-20 -DKICAD_BUILD_PNS_DEBUG_TOOL=ON
-DKICAD_BUILD_PEGTL_DEBUG_TOOL=ON` and set `CMAKE_INSTALL_RPATH` to the prefix's `lib` and
`lib/kicad/plugins/3d`, so the programs run without wrapper scripts.

The experimental Vulkan render engine (`common/rhi/`, "RHI Vulkan (Experimental)" in Preferences > Common >
Graphics) is only compiled when the Vulkan headers and `glslc` are present (Ubuntu: `libvulkan-dev`, `glslc`). We
build it in (#40); OpenGL stays the default canvas, and the engine loads the system Vulkan library only when selected.
Overlay items drawn at one depth, as the measure tool draws its label and the shadow behind it, keep the order the
OpenGL canvas gives them, nearer first and the one drawn first on top (#122): `GAL_MODERN::assignSlicesByOrder` gives
each range beyond the retained layers a slice of its own, where they had all clamped to one and the last drawn won.

### Warnings are errors

`KICAD_WERROR` (cmake/Warnings.cmake) makes every compiler warning in KiCad's own code an error, through CMake's
`COMPILE_WARNING_AS_ERROR` target property (CMake 3.24 or newer), so configure-time feature checks are not affected.
It is ON by default with Clang and MSVC and OFF with other compilers; `-DKICAD_WERROR=OFF` turns it off. Code under
`thirdparty/` keeps its own flags. The warnings are upstream's set (`-Wall` and the extras in `cmake/Warnings.cmake`)
plus `-Wextra` and `-Wpedantic` (#6), applied once at the top level to all of KiCad's own C, C++ and Objective-C++
(#46), so `qa/`, `3d-viewer/`, `pcb_calculator/` and the libraries are checked too. A warning is fixed at its cause,
not silenced with a pragma or a `-Wno-` flag. Upstream changes can introduce a warning when `reckless/main` is
rebased: fix it in that rebase.

MSVC builds KiCad's own C++ at `/W4 /permissive-` (#43). Upstream's `/Wall` and its list of 37 `/wd` exceptions are
gone, and there is one exception left, `/wd4251`. C4251 ("needs to have dll-interface") warns when an exported class
has a member or base of a type that is not exported, such as a standard-library container. It matters only when
modules are built with different toolsets or C runtimes. Every KiCad module is built in one configure, with one
toolset and the dynamic CRT, which is where Microsoft documents C4251 as safe to ignore. The one pragma is a `#pragma
warning( disable : 4324 )` between `push` and `pop` around `qa/tests/common/test_ki_any.cpp`'s `X3`, whose
over-alignment is what that test tests.

The opt-in tools are inside the checks too (#78). `KICAD_BUILD_PNS_DEBUG_TOOL` (`pns_debug_tool` and the
`qa_pns_regressions` test) and `KICAD_BUILD_PEGTL_DEBUG_TOOL` stay OFF in CMakeLists.txt, as upstream has them, and our
Linux build turns them on with `-DKICAD_BUILD_PNS_DEBUG_TOOL=ON -DKICAD_BUILD_PEGTL_DEBUG_TOOL=ON`, so a warning in
their code fails that build like any other, on MSVC as well as clang.

## Commits

Every commit in `reckless/main` is authored and committed by one identity, Jonny Reckless
<jonny@recklesstechnology.com>. Set it in each clone (`git config user.name` and `user.email`) and turn the hooks on
once per clone with `git config core.hooksPath .githooks`. Two drop-ins check the identity:
`.githooks/pre-commit.d/10-reckless-identity` refuses a commit whose author or committer is anyone else, and
`.githooks/pre-push.d/10-reckless-identity` refuses a push carrying such a commit, which catches a rebase or
cherry-pick, since those run no pre-commit hook. Commits already on a remote-tracking branch, upstream KiCad's among
them, are not checked.

Export to Altium Designer (#273): `File > Export > Altium Designer Project...` in the project manager and both editors, and `Library as Altium...` in the symbol and footprint editors; `kictium-cli {sch,pcb,project} export altium`. What is written, the known losses and the tests are in `docs/reckless/altium-export.md`; nothing has yet been opened in Altium Designer.
