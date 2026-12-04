# Layer Stack Manager

Open it with **Design > Layer Stack Manager...** or `D` `K` (also `O` `K`). It is Altium's Layer Stack Manager on
KiCad's own stackup data (`BOARD_STACKUP`, what Board Setup > Board Stackup edits). Issue #247, first part.

It is a **quasi-modal dialog**, like the rules editor (`D` `R`) and Board Setup: the PCB editor is disabled while it is
open. Altium opens it as a document tab; pcbnew has no document tabs yet.

## Stackup tab

- **The table** has a row for each layer of the stack from the top of the board: `#`, Name, Material, Type, Weight,
  Thickness, Dk and Df. A dielectric with more than one sublayer has a row for each. Copper's weight is computed from
  its thickness (one ounce is 34.7 micrometers); KiCad stores the thickness only.
- **Rows are shaded by kind**, and the shades differ in luminance, never in hue alone: silkscreen is the lightest,
  then dielectric, solder paste, copper and solder mask, each at least 0.1 apart in relative luminance, with black or
  white text at 4.5:1 or better.
- **Add** puts a dielectric sublayer after the selected dielectric, **Modify...** (or a double-click) edits the selected
  layer, **Delete** removes a dielectric sublayer (a dielectric keeps at least one) or, on an inner copper layer, the
  last pair of inner copper layers. **Features** lists what KiCad's stackup supports: Add and Remove Dielectric Layer,
  Add and Remove Copper Pair (the new dielectric layers copy the values of the one above the bottom copper, so the board
  thickness grows; adjust it with Modify). KiCad changes its copper layer count in pairs, and only at the bottom of the stack.
- **Properties** beside the table give the layer count, the total thickness (what the board's thickness is computed
  from) and the stack symmetry. A stack is symmetric when it mirrors about its middle in kind, type, material,
  thickness, Dk and Df; silkscreen and paste do not take part. When it does not, the first pair that differs is named.
- **OK, Apply and Cancel.** Edits are staged. OK and Apply write them through the function Board Setup's Physical
  Stackup page writes with (`CommitStackupToBoard`), after the copper layer count when it changed, as Board Editor
  Layers does; items on a removed copper layer are listed first and removed after a yes. Cancel discards.

## Via Types tab

KiCad keeps no list of via types in the stackup or the design rules: every via has its own first and last layer. The
tab lists the spans a via can have on the staged stack (a through via, blind vias from either outer layer, buried vias
between inner layers) with Name, First layer, Last layer, µVia (an outer layer to its neighbor), Mirror (the span on the
other side of the board) and how many vias the board has on it, with a drawing of the selected barrel. It is
**read-only**.

## Not done

The **Impedance** tab (profiles, a field solver) is designed with #211 and holds a line saying so. Library compliance,
Altium's Properties panel entry, has no counterpart. Adjust Dielectric Thickness, the stackup clipboard export and the
Board Finish settings stay in Board Setup.
