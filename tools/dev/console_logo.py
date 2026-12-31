#!/usr/bin/env python3
"""Draws vita/assets/logo_ps5.png and logo_ps4.png: the console's type on Home's tile.

Poppins' figures stand taller than its capitals and its 5 sits closer to the S than the S to the P,
so text drawn by the font never looks straight. Here the three glyphs are placed by their ink: the
same height for the three, 3 px from P to S, 4 px from S to the figure (its open side looks
narrower). White with the shape in alpha; the app tints it and draws it pixel for pixel.

Needs fonttools, cairocffi, numpy and Pillow. Run from the repository's root.
"""
import cairocffi as cairo
import numpy as np
from fontTools.pens.basePen import BasePen
from fontTools.pens.boundsPen import BoundsPen
from fontTools.ttLib import TTFont
from PIL import Image

FONT = 'vita/res/assets/fonts/Poppins-Regular.ttf'
CAP_PX, EM_PX, GAP_LETTERS, GAP_FIGURE = 28, 40, 3, {'5': 4, '4': 4}
MARGIN, OVER = 2, 4


class Pen(BasePen):
    def __init__(self, glyphs, ctx):
        super().__init__(glyphs)
        self.ctx = ctx

    def _moveTo(self, p):
        self.ctx.move_to(*p)

    def _lineTo(self, p):
        self.ctx.line_to(*p)

    def _curveToOne(self, a, b, c):
        self.ctx.curve_to(*a, *b, *c)

    def _closePath(self):
        self.ctx.close_path()


def draw(figure, path):
    font = TTFont(FONT)
    glyphs, names = font.getGlyphSet(), font.getBestCmap()
    scale = EM_PX / font['head'].unitsPerEm
    items, x = [], float(MARGIN)
    for char in 'PS' + figure:
        glyph = glyphs[names[ord(char)]]
        pen = BoundsPen(glyphs)
        glyph.draw(pen)
        left, bottom, right, top = pen.bounds
        if items:
            x += GAP_LETTERS if char == 'S' else GAP_FIGURE[figure]
        items.append((glyph, x, left, bottom, CAP_PX / (top - bottom)))
        x += (right - left) * scale
    width, height = int(np.ceil(x)) + MARGIN, CAP_PX + 2 * MARGIN
    width += width % 2
    # In the middle of the picture, to the pixel: the edge of the P stays sharp.
    shift = round((width - (x - MARGIN)) / 2) - MARGIN
    items = [(glyph, at + shift, *rest) for glyph, at, *rest in items]
    surface = cairo.ImageSurface(cairo.FORMAT_A8, width * OVER, height * OVER)
    ctx = cairo.Context(surface)
    ctx.scale(OVER, OVER)
    ctx.set_antialias(cairo.ANTIALIAS_BEST)
    for glyph, at, left, bottom, tall in items:
        ctx.save()
        ctx.translate(at, MARGIN + CAP_PX)
        ctx.scale(scale, -tall)
        ctx.translate(-left, -bottom)
        glyph.draw(Pen(glyphs, ctx))
        ctx.fill()
        ctx.restore()
    alpha = np.frombuffer(surface.get_data(), np.uint8).reshape(height * OVER, -1)[:, :width * OVER]
    alpha = alpha.reshape(height, OVER, width, OVER).mean((1, 3)).round().astype(np.uint8)
    rgba = np.full((height, width, 4), 255, np.uint8)
    rgba[..., 3] = alpha
    Image.fromarray(rgba).save(path)
    print(path, width, height)


if __name__ == '__main__':
    draw('5', 'vita/assets/logo_ps5.png')
    draw('4', 'vita/assets/logo_ps4.png')
