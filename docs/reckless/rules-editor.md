# Design rules and the design rule check

Kictium edits design rules in one place, the **PCB Rules and Constraints Editor**, and checks a board with the
**Design Rule Checker**. Board Setup no longer has a Design Rules branch: it keeps the stackup, the text and graphics
defaults, the text variables, the net and component classes and the pages that depend on them (see the end of this
page). Issues #246 (the editor) and #290 (the checker).

## The rules editor

Open it with **Design > Rules...** or `D` `R`. The title carries the unit of the editor in brackets, such as
"PCB Rules and Constraints Editor [mil]", and the values follow it. It is a window you size as you like.

- **The tree on the left** lists the rule kinds by category (Electrical, Routing, Mask, Plane, Manufacturing, High
  Speed, Placement), then the rules of each kind. Selecting the top node, a category or a kind fills the table with
  the rules under it. The search box filters the tree by the name of a kind or a rule.
- **The table on the right** has one row for each rule: its name, priority, whether it is enabled, its kind, its
  category, its scope and a summary of its values. A disabled rule is drawn gray and in italics. Click a selected name
  to rename it in place, press `Esc` to put the old name back, and tick the box in the Enabled column to switch a rule
  off without deleting it.
- **Rows that are not in the rules file** are listed too, so the table shows what the board is really checked
  against: the value of each net class, and the board's own default for the kind. Editing one of them edits the net
  class or the board setting it stands for.
- **A rule's page** appears under the table when a rule is selected. It names the rule, takes a comment, and
  chooses what the rule applies to with two scope boxes (All, Net, Net Class, Layer, Net And Layer, Within Area or a
  Custom Query). A custom query is written in KiCad's rule language; **Query Helper...** lists its functions and
  checks the syntax, and **Test Queries** counts the objects a scope matches and selects them on the board when the
  editor closes with OK. Below the scopes is the form for the kind's values.
- **Buttons under the table:** New Rule (needs a kind selected), Delete Rule(s)..., Duplicate Rule and Report..., which
  shows the table as text to copy or save.
- **Buttons at the bottom:** Rules Text... shows the whole rules file as text to edit by hand; Rule Wizard... adds a
  rule step by step (`D` `W` opens it from the board); Priorities... changes the order the rules of one kind are read
  in; Import... takes the rules, limits, defaults and severities of another board; OK, Cancel and Apply close or keep
  your changes. Nothing is written until OK or Apply, and Cancel asks first when something changed.

When two rules apply to the same objects, the one with the higher priority number wins. When a rule asks for less than
the board's minimum of its kind, the minimum is lowered to the smallest enabled rule when you press OK or Apply, and is
never raised.

### Defaults and limits

The last node of the tree, **Defaults and Limits**, holds the settings that rules are read against and that are not
rules themselves. Each is a page in the same window:

| Page | What it sets |
|---|---|
| Board Minimums | the smallest clearance, track width, via and hole sizes, annular ring, edge clearance and the like |
| Solder Mask/Paste | the mask and paste margins and the smallest mask web |
| Pre-defined Sizes | the favorite track widths, via sizes and differential pairs the toolbar and the routing keys step through (`O` `W` opens it) |
| Teardrops | the default teardrop shapes (also reached from the teardrop dialog, `T` `E`) |
| Length-tuning Patterns | the default meander settings of the tuning tools |

## The design rule checker

**Tools > Design Rule Check...** or `T` `D` opens the checker. **Report Options** holds the options of a run (a report
file, whether to create violations, the limit per kind, refilling pours first). **Rules To Check** lists every
check on one row, a page for each category, with three columns:

- **Online** marks the checks meant to run while you edit (the flag is kept in the project);
- **Batch** says whether a run from here performs the check, and unticking it is the same as setting its severity to
  Ignore;
- **Severity** is Error or Warning.

Press **Run Design Rule Check...** to run it, or OK to keep the settings without running. `C` `C` runs the check with
the saved settings and no dialog. The results appear in the Messages panel (`Shift`+`V` shows it when nothing else is
running); a double-click on a row zooms to the violation, and hovering over a violation on the board shows what was
measured and which rule it broke, and the violation's detail window has **Open Rule**, which opens the editor on that
rule.

## Keys

| Keys | Function |
|---|---|
| `D` `R` | the rules editor |
| `D` `W` | the Rule Wizard |
| `O` `W` | the rules editor on Pre-defined Sizes |
| `T` `D` | the Design Rule Checker |
| `C` `C` | run the check with the saved settings |
| `T` `M` | reset the error markers |
| `Shift`+`V` | browse violations (the Messages panel) |
| `D` `K`, `D` `C`, `O` `K`, `C` `O` | Board Setup |

## Where the settings are stored

The file formats are KiCad's, so a stock KiCad reads everything Kictium writes.

- **Rules** are in `<project>.kicad_dru`, beside the project. A rule you disable is written as a comment, which KiCad
  skips and Kictium reads back as a disabled rule.
- **Board minimums, defaults, severities and the pre-defined sizes** are in the project file (`<project>.kicad_pro`),
  with the **net classes** and their values.

## What stayed in Board Setup

Board Setup (`D` `K`) keeps the board stackup, the text and graphics defaults and formatting, the text variables, the
embedded files and a branch **Vias, Zones and Classes** with Microvia Stacks, Zones, Tuning Profiles, Net Classes and
Component Classes. Those pages depend on the stackup and on one another (a zone or a via stack names copper layers; a
net class names a tuning profile, and renaming the profile has to reach the class in the same step), so they stay where
the stackup is. Its **Import Settings from Another Board...** offers the settings that stayed; the rules editor's
Import... offers the rest.
