# Kictium icon source

The Kictium application icon (chosen 2026-11-28, issue #182).

- `kictium.svg`: the master artwork. Its shadows use `feDropShadow`, which Inkscape and most icon tools cannot
  render (they draw a blank square).
- `kictium-svg11.svg`: the same artwork, with each shadow written as an SVG 1.1 filter chain (blur, offset, flood,
  composite, merge). Render the icon sizes from this file.
- `kictium-reference.jpg`: a 2000 px browser render of the master, showing the intended look.

Nothing in the build uses these yet; #182 replaces the application, launcher, splash and installer icons with
renders of this artwork at the Kictium rename.
