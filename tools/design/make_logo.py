#!/usr/bin/env python3
"""Draws the logo of the README from the app's own mark and font, for GitHub's light and dark pages:

    python3 tools/design/make_logo.py       # writes docs/assets/vitaplay-logo-dark.svg and -light.svg

The mark is the one make_assets.py draws for the app (a Play triangle crossed by a ribbon); the word is
Poppins, as in the top bar, written as outlines so that no font is needed to show it. Needs fontTools.
"""
import math
import os

from fontTools.pens.svgPathPen import SVGPathPen
from fontTools.pens.transformPen import TransformPen
from fontTools.ttLib import TTFont

ROOT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..")
FONT = os.path.join(ROOT, "vita", "res", "assets", "fonts", "Poppins-Regular.ttf")
OUT = os.path.join(ROOT, "docs", "assets")

# make_assets.py: MARK_TRI, MARK_WAVE, the corner radius and the width of the gap, in a 100 x 100 box.
TRIANGLE = [(22, 19), (22, 81), (84, 50)]
WAVE = "M4 68 C32 46 54 80 98 46"
RADIUS, GAP = 6.0, 7
WORD, SIZE, WORD_X, BASELINE = "VitaPlay", 72, 98, 75
THEMES = {"dark": ("#F4F7FC", "#6DB4FF"), "light": ("#0B1220", "#2F7FE0")}


def shrunk_triangle():
    """The triangle moved in by RADIUS on every side; a round stroke of twice RADIUS grows it back."""
    a, b, c = TRIANGLE
    la, lb, lc = math.dist(b, c), math.dist(a, c), math.dist(a, b)
    per = la + lb + lc
    ix, iy = ((la * a[i] + lb * b[i] + lc * c[i]) / per for i in (0, 1))
    area = abs((b[0] - a[0]) * (c[1] - a[1]) - (c[0] - a[0]) * (b[1] - a[1])) / 2
    k = 1 - RADIUS * per / (2 * area)
    return " ".join("%.2f,%.2f" % (ix + (x - ix) * k, iy + (y - iy) * k) for x, y in TRIANGLE)


def word_path():
    font = TTFont(FONT)
    glyphs, cmap = font.getGlyphSet(), font.getBestCmap()
    scale, x = SIZE / font["head"].unitsPerEm, WORD_X
    pen = SVGPathPen(glyphs, ntos=lambda v: ("%.2f" % v).rstrip("0").rstrip("."))
    for ch in WORD:
        glyph = glyphs[cmap[ord(ch)]]
        glyph.draw(TransformPen(pen, (scale, 0, 0, -scale, x, BASELINE)))
        x += glyph.width * scale
    return pen.getCommands(), x


def main():
    os.makedirs(OUT, exist_ok=True)
    tri, (word, end) = shrunk_triangle(), word_path()
    for theme, (ink, accent) in THEMES.items():
        shape = ('<polygon points="%s" fill="%%s" stroke="%%s" stroke-width="%g" stroke-linejoin="round" '
                 'mask="url(#gap)" clip-path="url(#%%s)"/>' % (tri, 2 * RADIUS))
        svg = f"""<svg xmlns="http://www.w3.org/2000/svg" viewBox="14 8 {math.ceil(end) - 14} 88" role="img" aria-label="VitaPlay">
  <defs>
    <mask id="gap" maskUnits="userSpaceOnUse" x="0" y="0" width="100" height="100">
      <rect width="100" height="100" fill="#fff"/><path d="{WAVE}" fill="none" stroke="#000" stroke-width="{GAP}"/>
    </mask>
    <clipPath id="above"><path d="{WAVE} L98 0 L4 0 Z"/></clipPath>
    <clipPath id="below"><path d="{WAVE} L98 100 L4 100 Z"/></clipPath>
  </defs>
  {shape % (ink, ink, "above")}
  {shape % (accent, accent, "below")}
  <path d="{word}" fill="{ink}"/>
</svg>
"""
        path = os.path.join(OUT, "vitaplay-logo-%s.svg" % theme)
        with open(path, "w", encoding="utf-8") as f:
            f.write(svg)
        print("wrote", os.path.relpath(path, ROOT))


if __name__ == "__main__":
    main()
