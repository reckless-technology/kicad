# Kictium icon source

The Kictium application icon (chosen 2026-11-28, issue #182).

- `kictium.svg`: the master artwork. Its shadows use `feDropShadow`, which Inkscape and most icon tools cannot
  render (they draw a blank square).
- `kictium-svg11.svg`: the same artwork, with each shadow written as an SVG 1.1 filter chain (blur, offset, flood,
  composite, merge). Render the icon sizes from this file.
- `kictium-reference.jpg`: a 2000 px browser render of the master, showing the intended look.

- `kictium-small.svg`: the simplified form used below 32 px (hexagon, badge, a bolder Kt and the dot; no traces,
  bevels or shadows).
- `png/`, `windows/`, `macos/`: the renders the build uses, made by `tools/reckless/kictium_icons.py` and committed so a
  build needs no Inkscape. Regenerate with `python3 tools/reckless/kictium_icons.py` (Inkscape 1.x and Pillow).

With `KICTIUM_BRANDING` on, the project manager's icon is Kictium's on every platform: the hicolor PNGs and scalable
SVG (installed as `kicad`, the name the launcher asks for), `windows/kictium-kicad.ico` through `resources/msw/kicad.rc`,
`macos/kictium-kicad.icns` through the bundle's `Info.plist`, and the in-app icon, About-box logo and splash through
the image archive (`cmake/BuildSteps/KictiumBitmaps.cmake` lays the Kictium renders over `icon_kicad*` and `splash*` in
a staged copy, so the KiCad files stay in the tree). With it off, every KiCad icon is used as before. The editors'
icons are still KiCad's.
