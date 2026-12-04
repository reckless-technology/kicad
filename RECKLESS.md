# KiCad, Reckless build

This is a modified version of [KiCad](https://www.kicad.org), maintained by Reckless Technology
(github.com/reckless-technology/kictium). It is not an official KiCad release and is not endorsed by the KiCad project.

- **Based on:** KiCad's development line (upstream `master`, gitlab.com/kicad/code/kicad), which becomes KiCad 11.
  Files it saves use the KiCad 11 development format, which KiCad 10 cannot open.
- **Modified:** from 2026-11-22. Branch `reckless/main` is upstream `master` plus our changes, rebased onto upstream
  only when we choose to; every change is a separate commit, listed by `git log upstream/master..reckless/main`.
- **License:** unchanged, GNU GPL version 3 or later (see `LICENSE` and `LICENSE.README`), as for KiCad itself.
- **Builds** identify themselves with a `-reckless` suffix in Help > About.
- **Kictium:** the name this build is released under. Every build is Kictium: the programs call themselves Kictium and
  print the Kictium version beside the KiCad base version (there is no branding option, since 2026-11-29). See `NOTICE`
  and `docs/reckless/kictium-release.md`.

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

Kictium is Altium-style only (#133, #208): there is no switch between ways of working, and the KiCad-style branches
are gone. The settings that once followed a choice (a -1) default to their Altium-style value, and the Altium mouse
preset is the default of a new configuration (an existing one that has not had it gets it once at startup, with an info
bar). The design is `docs/reckless/altium-style.md`. Hotkeys resolve in layers: compiled default, then the legacy file,
then the table, then the user's file. The table is `common/interaction/altium.hotkeys`, in the `user.hotkeys` format and
embedded at build time like the color theme, and a key it binds is taken from every action it does not name, so a
single-letter default never fights a table key. There is one user file, `user.altium.hotkeys`, and "Reset to defaults"
in the hotkey editor means the table's defaults. The code is `include/hotkey_defaults.h` and `common/hotkey_defaults.cpp`
(the layer), `include/view_presets.h` (the 2D view presets and the dimming step), `include/slow_click.h` and
`include/camera_drag_mode.h`. The Altium-style table holds the roots of the key sequences and the direct keys of tables 6.2 and 6.4 for the actions that
exist (step 3, #136; what is left out is listed at the top of the file). A key is taken in the scope of the action that
binds it: a `common.` action takes it in every editor, an `eeschema.` or `pcbnew.` one in its editor only, so the two
editors can give a key different meanings. Menus are data (step 2, #135): `MENU_DEF`
(`include/menu_def.h`, `common/interaction/menu_def.cpp`) is a declarative tree of labels with `&` mnemonics, actions,
submenus, separators and named slots, with no wx widgets in it, so the key-sequence engine of step 3 can read the
same tree. `BuildMenuBar()` and `BuildActionMenu()` turn a tree into menus, and `BuildConditionalMenu()` into one
whose entries follow the selection (for step 14's right-click menus). The schematic's and the PCB editor's trees are
`SchMenuBar()` (`eeschema/interaction/sch_menus.cpp`) and `PcbAltiumMenuBar()`
(`pcbnew/interaction/pcb_menus_altium.cpp`), from tables 6.1 and 6.3 of the note, each with a short list of deliberate
omissions that the tests use. Each editor's `doReCreateMenuBar()` builds its bar from its tree (`createMenuBar()`).

Key sequences (step 3, #136; `include/key_sequence.h`, `common/interaction/key_sequence.cpp`,
`common/tool/key_sequence_controller.cpp`). A sequence is a path of mnemonics through the same trees, so the menu bar and
the keys cannot drift: `P` `V` `N` is Place, Directives, No Connect Flag. `KEY_SEQUENCE` is the state machine (no wx
widgets, no timer; it is tested without a GUI) and `KEY_SEQUENCE_CONTROLLER`, which the tool manager makes when the first
root runs, owns the hint timer, the status bar and the popup. The roots are real `AS_GLOBAL` actions that the default
table binds to their letters: `common.Sequence.place`, `.edit`, `.move`, `.select`, `.deselect`, `.align`, `.jump`,
`.view`, `.project`, `.design`, `.tools`, `.reports`, `.options` and `.file` in both editors, `eeschema.Sequence.zoom`
(`Z`) and `pcbnew.Sequence.route` (`U`) and `.nets` (`N`). A root runs `TOOL_MANAGER::BeginKeySequence()`; a pending
sequence reads the next key at the top of `TOOL_MANAGER::DispatchHotKey()` before any hotkey does (`Esc` arrives there
as a cancel event, and a mouse button abandons the sequence), so a root with no key never creates the
controller. An action of the active tool keeps its letter inside a command
through the ordinary rule that a context action beats a global one. `MENU_DEF` has two additions for the engine: an
entry can be `KeyOnly()` (the menu builders skip it: the second way to type an action, or a popup such as `Z`) and a leaf
can `ByKey()` run another action than its menu entry (View > Zoom In zooms about the window center, `V` `I` about the
cursor). After `input.key_sequence_hint_delay_ms` (300, 0 for at once; set in Preferences > Common > Editing, "Key
sequence popup delay", 0 to 2000 ms in steps of 50, and read at each key, so a change applies in every open editor
without a restart; the file accepts up to 5000)
without the next key the popup of the pending menu is shown at the cursor, built by the menu bar's own builder, and its
native mnemonics take over (the engine has consumed the keys typed so far, so none is lost while it maps); a sequence
completed before the delay shows nothing. The keys typed so far show in the status bar's tool field (`P ›`). On macOS
the popup carries the letters as accelerator text (`MENU_DEF::WithLetterHints()`, compiled for `__WXMAC__` only and
not run there).

Polygon pours (#298; `pcbnew/zone_pour_state.{h,cpp}`, `pcbnew/tools/zone_filler_tool.cpp`, `pcbnew/tools/drawing_tool.cpp`).
KiCad's zone filler stays underneath; a polygon pour is a copper zone that is not a rule area, a teardrop area or a
footprint's. `P` `G` (Place > Polygon Pour, `DRAWING_TOOL::DrawZone`) starts at once with no dialog, taking the settings
of the last pour placed in the session (the board's defaults before the first), a unique name ("Polygon Pour", "Polygon
Pour_1") and the highlighted or selected net. The heads-up display names the corner mode ("Placing Polygon Pour: Line
90/45", `Line 90` or `Line Any Angle`, from the angle snap), a right-click closes the shape and placement stays active,
a right-click with no shape under way ends it, and one Ctrl+Z removes the whole pour (one commit). `T` `G` is Tools >
Polygon Pours with live counts in its captions (`MENU_DEF::WithCaption`, re-evaluated each time the menu is built or
opened, `ACTION_MENU::SetDynamicItem`): Repour All (`A`), Repour Selected (`R`), Repour Modified (`O`), Polygon Manager
(`M`), Shelve (`H`) and Restore (`E`), each greyed when it has nothing to act on. **Modified** is the zone's own needs-refill
flag (set by any change of outline or settings, cleared by a fill) or a pour that has no fill at all; **Shelve** unfills
every pour and hides it, outline included (the painter and the selection tool skip a shelved zone, and the filler never
fills one), **Restore** shows them again unfilled, so they are modified until repoured; both are one undo step. The
shelved state is not in the board file, which has no place for it and keeps every pour, unfilled, with its outline: it is
the ids of the shelved pours in the project's local settings (`board.shelved_pours` in the `.kicad_prl`), applied when
the board is opened. A modified pour is drawn as a light diagonal pattern over a faint tint in its layer color, so it
differs from a poured one by pattern and luminance, never by hue alone. The Polygon Manager (`DIALOG_ZONE_MANAGER`)
lists Area, Shelved and Modified beside Name, Net and Layers, and has Shelve and Restore buttons. Keys taken: none (the
roots `T` and `G` already existed; `O` and `E` are new second-level mnemonics inside Tools > Polygon Pours).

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

### macOS: the Python environment comes before configuring

The `qa_cli` suite runs the interpreter CMake found when the tree was configured, recorded in the cache as
`PYTHON_EXECUTABLE`, and `ctest` invokes that exact path. What is on `PATH` when the tests run makes no difference.
So create the Python environment the suite needs *before* configuring, as the `macos` CI job does:

```
python3 -m venv <venv>
<venv>/bin/pip install -r qa/tests/requirements.txt pytest-xdist
export PATH="<venv>/bin:$PATH"
```

Configure after that. A tree configured first picks up the system or Homebrew interpreter instead, and `qa_cli` then
fails in hundredths of a second with `No module named pytest`, however the environment is set up afterwards. The way
back from that is to reconfigure with `-DPYTHON_EXECUTABLE=<venv>/bin/python3`.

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

## CI

`.github/workflows/ci.yml` (#207) builds and tests on GitHub's hosted runners; there is no self-hosted machine.

| Job | Runs on | Builds | Tests | Runs when |
|---|---|---|---|---|
| `linux` | Ubuntu 24.04 | clang 20, `-DKICAD_WERROR`, `-g1`, ccache | every ctest test except the UI suite, then the UI smoke suite under Xvfb | every pull request and every push to `reckless/main` |
| `windows` | Windows Server 2025 | MSVC `/W4 /WX`, vcpkg (binary archives cached), ccache | non-blocking until green | push to `reckless/main` and by hand |
| `macos` | macOS 15, arm64 | Apple clang, Homebrew, ccache | all | push to `reckless/main` and by hand |

The `macos` job pins the deployment target (`MACOS_MIN_VERSION`, so `CMAKE_OSX_DEPLOYMENT_TARGET`) to 15.0, the oldest macOS Apple still supports, instead of the runner's own version (#354); the reason is in the comment in `ci.yml`.

Policy (the owner's decisions of 2026-11-30):

- **A pull request runs `linux` only.** `windows` and `macos` run on `reckless/main`, so a platform break shows up after
  the merge. Windows and macOS work is deferred; the Windows tests do not block.
- **The UI smoke suite gates `linux`.** Its pictures match on the runner because the dependencies action installs
  `adwaita-icon-theme` and `librsvg2-common` (GTK Recommends, skipped by `--no-install-recommends`; without them the
  runner had no icon theme and no SVG loader). A `checks` job (#263: wxLogDebug and wxASSERT-on-null guards,
  formatting of the pull request's changed lines with clang-format 22.1.8, and Linux metadata validation) runs beside
  `linux`; its metadata step is report-only, and a report-only step does not block.
- **A push run on `reckless/main` is never cancelled once it runs**, so it finishes and saves the caches. The
  concurrency group holds one running and one pending run, though: a newer push replaces a pending one, which ends as
  `cancelled` without starting a job (run 46381682307, for `0a158b5725`, was replaced by the run for `255a935cbf`
  at the second it was queued). Merging commits in quick succession therefore skips the intermediate runs.
- **Caches are saved only by `reckless/main`.** A cache saved by a pull request is visible to that branch alone, so
  pull requests restore what the last push saved and never save their own. Each push run prunes the cache entries it
  supersedes (`.github/scripts/prune-caches.sh`).
- **apt is retried.** Every Linux job's `apt-get` calls pass `-o Acquire::Retries=5` and 60-second HTTP timeouts,
  because a run failed in "Install dependencies" after 23 minutes on 503s from the Ubuntu security mirror (run
  46425132873). The downloaded `.deb` files are not cached: the cache budget below is already over its limit, and the
  dependency download is about a minute when the mirrors answer.
- **Weekly analysis** (`.github/workflows/weekly.yml`): CodeQL, a build with the newest GCC, AddressSanitizer with
  UndefinedBehaviorSanitizer, ThreadSanitizer, and valgrind memcheck. Saturday 03:17 UTC and by hand. All of it is
  report-only; none of it gates a pull request or saves a shared cache.

Cache budget: the repository's Actions cache is capped at 10 GB, and GitHub evicts the oldest entries when it is
exceeded. The entries are one ccache for each of Linux (1 GB cap), macOS (1 GB cap) and Windows (3 GB cap), the vcpkg
archives for Windows (about 0.7 GB), and the small nng and wxWidgets/ngspice entries for macOS. The Linux and macOS
objects are compiled with `-g1`, about a tenth of `-g`'s size (103 MB against 9 MB of objects over 24 sampled
translation units): at the old 3 GB cap and `-g` the ccache evicted itself and hit 1.45 % of the time. On 2026-11-30
the active total was 10.4 GB, over the budget, because caches saved by pull-request runs before this policy took
effect were still there (2.8 GB each for Linux and macOS); the Linux entry saved by `reckless/main` was no longer
listed.

Measured, hosted runners, 2026-11-30, `linux` job, cold ccache (no cache found for the key or its prefix):

| Run | Commit | Build step | Test step | UI suite | Whole job |
|---|---|---|---|---|---|
| 46363304589 (pull request) | 9740bb377e | 131 min | 5 min | 5 min | 143 min |
| 46382529246 (pull request) | 3e0324c9a7 | 71 min | 3 min | 5 min | 80 min |
| 46362196885 (`reckless/main`, 3 GB cap, `-g`) | adc131b7fe | 86 min | 3 min | 4 min | 96 min |
| 46394929503 (pull request) | 3544051a3b | 127 min | 5 min | 7 min | 139 min |
| 46394753729 (`reckless/main`, first run with the 1 GB `-g1` cache; no cache found) | 255a935cbf | 92 min | 4 min | 6 min | 103 min |

Warm, `linux` job, restored from the `reckless/main` entry saved by run 46394753729:

| Run | Build step | Test step | UI suite | Whole job | ccache |
|---|---|---|---|---|---|
| 46429586387 (pull request, 2026-11-30) | 38 min | 3 min | 8 min | 54 min | 1557 of 3614 calls hit (43 %), cache full at 1.0 of 1.0 GB |

The first five rows missed the cache (cold), and their spread (71 to 131 min) is the runner's, not the code's. The warm
row is the one that matters for pull requests: 54 minutes against 71 to 143 cold. But **a 1 GB ccache is not enough**:
it was full on restore and only 43 % of calls hit, although that pull request changed no source file, so the objects that
missed had been evicted from the cache (the 933 MB `-g1` entry holds less than the build writes). The size to try next
is 2 GB, which fits the budget once the stale pull-request entries are gone; not changed here.
`macos` on 2026-11-30 (run 46362196885): build 120 min cold, tests 8 min; the next `reckless/main` run (46394753729) built for 142 min and failed, as did its `windows` job, so macOS and Windows on `reckless/main` were red that day. `windows` (same run): dependencies and
configure 102 min with a cold vcpkg cache.

## Commits

Every commit in `reckless/main` is authored and committed by one identity, Jonny Reckless
<jonny@recklesstechnology.com>. Set it in each clone (`git config user.name` and `user.email`) and turn the hooks on
once per clone with `git config core.hooksPath .githooks`. Two drop-ins check the identity:
`.githooks/pre-commit.d/10-reckless-identity` refuses a commit whose author or committer is anyone else, and
`.githooks/pre-push.d/10-reckless-identity` refuses a push carrying such a commit, which catches a rebase or
cherry-pick, since those run no pre-commit hook. Commits already on a remote-tracking branch, upstream KiCad's among
them, are not checked.

Export to Altium Designer (#273): `File > Export > Altium Designer Project...` in the project manager and both editors, and `Library as Altium...` in the symbol and footprint editors; `kictium-cli {sch,pcb,project} export altium`. What is written, the known losses and the tests are in `docs/reckless/altium-export.md`; nothing has yet been opened in Altium Designer.
