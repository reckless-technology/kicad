#!/usr/bin/env python3
"""Draw the Kictium file-type icons: a document page with a folded corner, a small drawing of what the file holds and a
blue badge carrying the file type's letters.

The artwork is original. It shares the Kictium palette with the program icons (tools/reckless/kictium_icons.py): gold
hexagon, blue badge, white lettering and the orange dot. Each type is told apart by its letters and by the shape of its
drawing, never by hue alone, because the owner is colorblind: every drawing is the same dark navy on the same pale page.

The committed output means a build never needs Inkscape; run this script only when the artwork or the list of types
changes. Needs Inkscape 1.x and Pillow. Run from anywhere:

    python3 tools/reckless/kictium_file_icons.py                      # SVG sources and PNGs into resources/kictium/files/
    python3 tools/reckless/kictium_file_icons.py --contact-sheet FILE # also the labeled contact sheet, written to FILE

Output, under resources/kictium/files/:
    svg/kictium-file-<id>.svg         the icon, for 32 px and above (letters as outlines, so no font is needed to render)
    svg/kictium-file-<id>-small.svg   the simplified form for 16 px and 24 px: wider page, no drawing, larger letters
    png/kictium-file-<id>-<size>.png  16, 32, 48 and 128 px
"""

import argparse
import re
import subprocess
import sys
import tempfile
from pathlib import Path

REPO = Path(__file__).resolve().parents[2]
OUTPUT = REPO / "resources" / "kictium" / "files"
SIZES = [16, 32, 48, 128]
SMALL_BELOW = 32

# Palette shared with the program icons.
GOLD_LIGHT, GOLD_DARK = "#F3D27A", "#B8892B"
BLUE_LIGHT, BLUE_DARK = "#3556D6", "#1C2F8F"
INK = "#182766"
ORANGE = "#FF8A1F"
PAGE_LIGHT, PAGE_DARK = "#FFFFFF", "#E4E8F5"

# id, letters, letters at 16 and 24 px (two, so they stay legible), description, extensions
FILE_TYPES = [
    ("project", "PRJ", "PJ", "Project", ".kicad_pro, .pro"),
    ("schematic", "SCH", "SC", "Schematic", ".kicad_sch, .sch"),
    ("pcb", "PCB", "PB", "Printed circuit board", ".kicad_pcb"),
    ("symbol", "SYM", "SY", "Symbol library", ".kicad_sym"),
    ("footprint", "FPT", "FP", "Footprint", ".kicad_mod"),
    ("drawing-sheet", "DWS", "WS", "Drawing sheet", ".kicad_wks"),
    ("design-rules", "DRU", "DR", "Custom design rules", ".kicad_dru"),
    ("project-settings", "PRL", "PL", "Project local settings", ".kicad_prl"),
    ("gerber", "GBR", "GB", "Gerber", ".gbr and the .g* layer files"),
    ("gerber-job", "GBJ", "GJ", "Gerber job", ".gbrjob"),
    ("drill", "DRL", "DL", "Excellon drill", ".drl"),
]

# Drawings, in a 64 x 44 box centered on (64, 46) of the 128 x 128 canvas. All ink, all the same weight.
STROKE = f'fill="none" stroke="{INK}" stroke-width="4" stroke-linecap="round" stroke-linejoin="round"'
SOLID = f'fill="{INK}"'
DRAWINGS = {
    # a root node with two children below it, joined by lines: a project tree
    "project": f'<rect x="52" y="24" width="24" height="12" rx="2" {SOLID}/>'
    f'<path d="M64 36 V48 M40 48 H88 M40 48 V56 M88 48 V56" {STROKE}/>'
    f'<rect x="28" y="54" width="24" height="12" rx="2" {SOLID}/><rect x="76" y="54" width="24" height="12" rx="2" {SOLID}/>',
    # a resistor between two wires
    "schematic": f'<path d="M30 46 H48 L52 34 L60 58 L68 34 L76 58 L80 46 H98" {STROKE}/>'
    f'<circle cx="30" cy="46" r="4" {SOLID}/><circle cx="98" cy="46" r="4" {SOLID}/>',
    # a board outline with a trace and two vias
    "pcb": f'<rect x="32" y="26" width="64" height="40" rx="4" {STROKE}/>'
    f'<path d="M44 56 H62 L72 36 H84" {STROKE}/><circle cx="44" cy="56" r="5" {SOLID}/><circle cx="84" cy="36" r="5" {SOLID}/>',
    # a chip body with pins either side
    "symbol": f'<rect x="46" y="26" width="36" height="40" {STROKE}/>'
    f'<path d="M30 36 H46 M30 56 H46 M82 36 H98 M82 56 H98" {STROKE}/>',
    # two solid pads inside a dashed courtyard
    "footprint": f'<rect x="32" y="30" width="64" height="32" fill="none" stroke="{INK}" stroke-width="3" stroke-dasharray="7 5"/>'
    f'<rect x="40" y="38" width="16" height="16" {SOLID}/><rect x="72" y="38" width="16" height="16" {SOLID}/>',
    # a frame with a title block in its corner
    "drawing-sheet": f'<rect x="30" y="24" width="68" height="44" {STROKE}/>'
    f'<rect x="68" y="50" width="30" height="18" {SOLID}/>',
    # a dimension line with arrow heads, between two edges
    "design-rules": f'<path d="M32 30 V62 M96 30 V62 M32 46 H96" {STROKE}/>'
    f'<path d="M44 38 L32 46 L44 54 M84 38 L96 46 L84 54" {STROKE}/>',
    # two slider tracks with knobs
    "project-settings": f'<path d="M30 34 H98 M30 58 H98" {STROKE}/>'
    f'<circle cx="52" cy="34" r="8" {SOLID}/><circle cx="78" cy="58" r="8" {SOLID}/>',
    # a round flash with a track leaving it: Gerber apertures
    "gerber": f'<circle cx="46" cy="46" r="14" {SOLID}/><path d="M46 46 H96" fill="none" stroke="{INK}" stroke-width="9" stroke-linecap="round"/>',
    # three stacked layer bars: the job's list of layers
    "gerber-job": f'<rect x="32" y="26" width="64" height="9" rx="2" {SOLID}/><rect x="32" y="41" width="64" height="9" rx="2" {SOLID}/>'
    f'<rect x="32" y="56" width="64" height="9" rx="2" {SOLID}/>',
    # drilled holes: rings with a cross-hair
    "drill": f'<circle cx="42" cy="38" r="9" {STROKE}/><circle cx="82" cy="38" r="9" {STROKE}/><circle cx="62" cy="58" r="9" {STROKE}/>'
    f'<path d="M42 33 V43 M37 38 H47 M82 33 V43 M77 38 H87 M62 53 V63 M57 58 H67" {STROKE}/>',
}

DEFS = f"""<defs>
    <linearGradient id="page" x1="0" y1="0" x2="1" y2="1"><stop offset="0" stop-color="{PAGE_LIGHT}"/><stop offset="1" stop-color="{PAGE_DARK}"/></linearGradient>
    <linearGradient id="gold" x1="0" y1="0" x2="1" y2="1"><stop offset="0" stop-color="{GOLD_LIGHT}"/><stop offset="1" stop-color="{GOLD_DARK}"/></linearGradient>
    <linearGradient id="blue" x1="0" y1="0" x2="1" y2="1"><stop offset="0" stop-color="{BLUE_LIGHT}"/><stop offset="1" stop-color="{BLUE_DARK}"/></linearGradient>
  </defs>"""


def full_svg(identifier, letters, description):
    # Page 20..108 wide, 6..122 tall, top-right corner folded; the badge band crosses the lower part of the page.
    return f"""<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 128 128" width="128" height="128" role="img">
  <title>Kictium file icon: {description}</title>
  {DEFS}
  <path d="M20 6 H80 L108 34 V122 H20 Z" fill="url(#page)" stroke="{BLUE_DARK}" stroke-width="4" stroke-linejoin="round"/>
  <path d="M80 6 V34 H108 Z" fill="url(#gold)" stroke="{BLUE_DARK}" stroke-width="4" stroke-linejoin="round"/>
  <g transform="translate(0 8)">{DRAWINGS[identifier]}</g>
  <rect x="20" y="82" width="88" height="40" fill="url(#blue)" stroke="{BLUE_DARK}" stroke-width="4" stroke-linejoin="round"/>
  <circle cx="98" cy="84" r="8" fill="{INK}"/><circle cx="98" cy="84" r="6" fill="{ORANGE}"/>
  <text id="mark" x="60" y="115" text-anchor="middle" font-family="DejaVu Sans Condensed" font-weight="bold" font-size="30" letter-spacing="1" fill="#FFFFFF">{letters}</text>
</svg>
"""


def small_svg(letters, description):
    # No drawing: a wider page, a thick outline, a tall badge and larger two-letter label, as the program icons' small form.
    return f"""<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 128 128" width="128" height="128" role="img">
  <title>Kictium file icon, small sizes: {description}</title>
  {DEFS}
  <path d="M8 4 H82 L120 42 V124 H8 Z" fill="#FFFFFF" stroke="{BLUE_DARK}" stroke-width="8" stroke-linejoin="round"/>
  <path d="M82 4 V42 H120 Z" fill="{GOLD_LIGHT}" stroke="{BLUE_DARK}" stroke-width="8" stroke-linejoin="round"/>
  <rect x="8" y="58" width="112" height="66" fill="{BLUE_DARK}" stroke="{BLUE_DARK}" stroke-width="8" stroke-linejoin="round"/>
  <circle cx="100" cy="30" r="10" fill="{ORANGE}"/>
  <text id="mark" x="64" y="112" text-anchor="middle" font-family="DejaVu Sans Condensed" font-weight="bold" font-size="64" fill="#FFFFFF">{letters}</text>
</svg>
"""


def run_inkscape(arguments):
    environment = {"PATH": "/usr/bin:/bin:/usr/local/bin", "HOME": tempfile.gettempdir(), "DBUS_SESSION_BUS_ADDRESS": ""}
    subprocess.run(["inkscape", *arguments], check=True, capture_output=True, env=environment)


def outline_text(svg_text, destination):
    """Write the SVG with its <text> converted to paths, so rendering needs no font."""
    with tempfile.TemporaryDirectory() as folder:
        source = Path(folder) / "source.svg"
        source.write_text(svg_text)
        run_inkscape(["--export-text-to-path", "--export-plain-svg", "-o", str(destination), str(source)])
    text = destination.read_text()
    # Inkscape adds editor metadata; keep the committed file small and stable.
    text = re.sub(r"<metadata.*?</metadata>", "", text, flags=re.S)
    text = re.sub(r'\s(inkscape|sodipodi):[a-z\-]+="[^"]*"', "", text)
    destination.write_text(text)


def render_png(svg_path, size, destination):
    destination.parent.mkdir(parents=True, exist_ok=True)
    run_inkscape(["--export-type=png", "-w", str(size), "-h", str(size), "-o", str(destination), str(svg_path)])


def contact_sheet(destination):
    from PIL import Image, ImageDraw, ImageFont

    font = ImageFont.truetype("/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf", 14)
    bold = ImageFont.truetype("/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf", 14)
    label_width, gap, row_height = 270, 24, 152
    column = [size + gap for size in SIZES]
    panel_width = sum(column) + gap
    width = label_width + panel_width * 2 + 20
    height = 56 + row_height * len(FILE_TYPES) + 130
    sheet = Image.new("RGB", (width, height), (255, 255, 255))
    draw = ImageDraw.Draw(sheet)
    dark_left = label_width + panel_width
    draw.rectangle((dark_left, 0, width, height), fill=(32, 34, 40))
    draw.text((10, 8), "Kictium file-type icons: draft for approval (#204)", font=bold, fill=(0, 0, 0))
    for origin, name, color in ((label_width, "on light", (0, 0, 0)), (dark_left, "on dark", (235, 235, 235))):
        x = origin + gap // 2
        draw.text((x, 30), name, font=bold, fill=color)
        for size in SIZES:
            x += size + gap
    y = 56
    for identifier, letters, _, description, extensions in FILE_TYPES:
        draw.text((10, y + 40), f"{letters}  {description}", font=bold, fill=(0, 0, 0))
        draw.text((10, y + 62), extensions, font=font, fill=(70, 70, 70))
        for origin, text_color in ((label_width, (90, 90, 90)), (dark_left, (170, 170, 170))):
            x = origin + gap // 2
            for size in SIZES:
                icon = Image.open(OUTPUT / "png" / f"kictium-file-{identifier}-{size}.png").convert("RGBA")
                sheet.paste(icon, (x, y + (128 - size) // 2 + 6), icon)
                draw.text((x, y + 138), f"{size}", font=font, fill=text_color)
                x += size + gap
        y += row_height
    # A magnified copy of the 16 px forms, to judge legibility; nearest-neighbor so the pixels stay visible.
    draw.text((10, y + 4), "16 px forms, magnified 4x", font=bold, fill=(0, 0, 0))
    x = 10
    for identifier, *_ in FILE_TYPES:
        icon = Image.open(OUTPUT / "png" / f"kictium-file-{identifier}-16.png").convert("RGBA")
        big = icon.resize((64, 64), Image.NEAREST)
        sheet.paste(big, (x, y + 24), big)
        x += 72
    sheet.save(destination)


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--contact-sheet", type=Path, help="also write the labeled contact sheet to this PNG file")
    arguments = parser.parse_args()
    (OUTPUT / "svg").mkdir(parents=True, exist_ok=True)
    for identifier, letters, small_letters, description, _ in FILE_TYPES:
        full_path = OUTPUT / "svg" / f"kictium-file-{identifier}.svg"
        small_path = OUTPUT / "svg" / f"kictium-file-{identifier}-small.svg"
        outline_text(full_svg(identifier, letters, description), full_path)
        outline_text(small_svg(small_letters, description), small_path)
        for size in SIZES:
            render_png(small_path if size < SMALL_BELOW else full_path, size, OUTPUT / "png" / f"kictium-file-{identifier}-{size}.png")
    if arguments.contact_sheet:
        arguments.contact_sheet.parent.mkdir(parents=True, exist_ok=True)
        contact_sheet(arguments.contact_sheet)
    return 0


if __name__ == "__main__":
    sys.exit(main())
