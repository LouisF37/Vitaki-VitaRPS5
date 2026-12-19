#!/usr/bin/env python3
"""VitaPlay beta 2 design assets (docs/design/ui-mocks/SPEC.md, "Beta 2 design").

Draws the icons, button symbols, logos, bubble and LiveArea pictures from:
  - the Nerd Font that VitaMoon ships (Font Awesome 4 and Material Design glyphs, the icon style
    of VitaMoon): pass its path with --nerdfont (VitaMoon's assets/nerdfont.ttf);
  - Poppins Regular, already in vita/res/assets/fonts.
Every icon keeps the file name and pixel size of the one it replaces, white on transparent, so
the code that tints and scales them is unchanged. Needs Pillow.

Usage: python3 tools/design/make_assets.py --nerdfont <path/to/nerdfont.ttf>
"""
import argparse
import math
import os

from PIL import Image, ImageDraw, ImageFilter, ImageFont

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
VITA = os.path.join(ROOT, "vita")
POPPINS = os.path.join(VITA, "res", "assets", "fonts", "Poppins-Regular.ttf")
SS = 8  # supersampling factor

# File -> (glyph code point, size in px, share of the canvas the glyph fills)
ICONS = {
    "assets/icon_play.png": (0xF108, 48, 0.86),          # Consoles: desktop (VitaMoon Computers)
    "assets/icon_settings.png": (0xF013, 48, 0.86),      # Settings: cog
    "assets/icons/controller.png": (0xF11B, 48, 0.90),   # Controller: gamepad
    "assets/icons/profile.png": (0xF007, 48, 0.82),      # Profile: user
    "assets/icons/account.png": (0xE253, 38, 0.86),      # id card
    "assets/icons/advanced.png": (0xF592, 38, 0.86),     # flask (the Test options)
    "assets/icons/appearance.png": (0xF8D7, 38, 0.86),   # palette
    "assets/icons/connection.png": (0xF98C, 38, 0.86),   # server network (VitaMoon ICON_NETWORK)
    "assets/icons/controls.png": (0xF11B, 38, 0.90),     # gamepad
    "assets/icons/display.png": (0xF06E, 38, 0.88),      # eye
    "assets/icons/network.png": (0xFAA8, 38, 0.92),      # wifi
    "assets/icons/video.png": (0xF03D, 38, 0.88),        # video camera
    "assets/icons/psn.png": (0xF0C2, 38, 0.88),          # cloud
    "assets/icons/plus.png": (0xF055, 38, 0.84),         # plus in a circle
    "assets/icons/search.png": (0xF002, 38, 0.80),       # search
    "assets/icons/quit.png": (0xF011, 38, 0.82),         # power (Home's Quit, beta 2)
    "assets/icons/page_controller.png": (0xF11B, 32, 0.92),
    "assets/icons/page_gear.png": (0xF013, 32, 0.86),
    "assets/icons/page_globe.png": (0xF0AC, 32, 0.86),
    "assets/icons/page_lan.png": (0xF0E8, 32, 0.86),
    "assets/icons/page_lock.png": (0xF023, 32, 0.80),
    "assets/icons/page_profile.png": (0xF007, 32, 0.80),
    "assets/icons/page_wifi.png": (0xFAA8, 32, 0.92),
    "assets/icons/popup_check.png": (0xF00C, 32, 0.80),
    "assets/icons/popup_warn.png": (0xF071, 32, 0.84),
}

# Button symbols in VitaMoon's colours (theme.h TH_GLYPH_*), outlined.
SYMBOLS = {
    "assets/symbol_ex.png": ("x", (16, 16), (0x9F, 0xD0, 0xFF)),
    "assets/symbol_circle.png": ("o", (16, 16), (0xFF, 0xA9, 0xC0)),
    "assets/symbol_triangle.png": ("t", (18, 16), (0x8F, 0xE8, 0xB4)),
    "assets/symbol_square.png": ("s", (16, 16), (0xF2, 0xB8, 0xE8)),
}

# The mark: a rounded Play triangle crossed by a Waves ribbon, in a 100 x 100 box.
MARK_TRI = [(22, 19), (22, 81), (84, 50)]
MARK_WAVE = [(4, 68), (32, 46), (54, 80), (98, 46)]  # cubic Bezier
OCEAN_ACCENT = (0x6D, 0xB4, 0xFF)


def glyph_image(font_path, cp, px, fill):
    """The glyph @cp centred in a px x px white-on-transparent image, filling @fill of it."""
    big = px * SS
    font = ImageFont.truetype(font_path, int(big * fill * 1.15))
    ch = chr(cp)
    bbox = font.getbbox(ch)
    gw, gh = bbox[2] - bbox[0], bbox[3] - bbox[1]
    scale = big * fill / max(gw, gh)
    font = ImageFont.truetype(font_path, max(8, int(big * fill * 1.15 * scale)))
    bbox = font.getbbox(ch)
    gw, gh = bbox[2] - bbox[0], bbox[3] - bbox[1]
    img = Image.new("L", (big, big), 0)
    ImageDraw.Draw(img).text(((big - gw) / 2 - bbox[0], (big - gh) / 2 - bbox[1]), ch, font=font, fill=255)
    alpha = img.resize((px, px), Image.LANCZOS)
    out = Image.new("RGBA", (px, px), (255, 255, 255, 0))
    out.putalpha(alpha)
    return out


def symbol_image(kind, size, rgb):
    w, h = size
    big = Image.new("L", (w * SS, h * SS), 0)
    d = ImageDraw.Draw(big)
    lw = int(1.8 * SS)
    if kind == "x":
        m = 3.2 * SS
        d.line([(m, m), (w * SS - m, h * SS - m)], fill=255, width=lw)
        d.line([(w * SS - m, m), (m, h * SS - m)], fill=255, width=lw)
        for p in [(m, m), (w * SS - m, h * SS - m), (w * SS - m, m), (m, h * SS - m)]:
            d.ellipse([p[0] - lw / 2, p[1] - lw / 2, p[0] + lw / 2, p[1] + lw / 2], fill=255)
    elif kind == "o":
        r = 5.8 * SS
        cx, cy = w * SS / 2, h * SS / 2
        d.ellipse([cx - r, cy - r, cx + r, cy + r], outline=255, width=lw)
    elif kind == "t":
        pts = [(w * SS / 2, 2.4 * SS), (w * SS - 2.0 * SS, h * SS - 2.8 * SS), (2.0 * SS, h * SS - 2.8 * SS)]
        d.line(pts + [pts[0]], fill=255, width=lw, joint="curve")
        for p in pts:
            d.ellipse([p[0] - lw / 2, p[1] - lw / 2, p[0] + lw / 2, p[1] + lw / 2], fill=255)
    else:
        m = 2.8 * SS
        d.rounded_rectangle([m, m, w * SS - m, h * SS - m], radius=SS, outline=255, width=lw)
    alpha = big.resize((w, h), Image.LANCZOS)
    out = Image.new("RGBA", (w, h), rgb + (0,))
    out.putalpha(alpha)
    return out


def bezier(p, n=64):
    pts = []
    for i in range(n + 1):
        t = i / n
        a = (1 - t) ** 3
        b = 3 * (1 - t) ** 2 * t
        c = 3 * (1 - t) * t ** 2
        e = t ** 3
        pts.append((a * p[0][0] + b * p[1][0] + c * p[2][0] + e * p[3][0],
                    a * p[0][1] + b * p[1][1] + c * p[2][1] + e * p[3][1]))
    return pts


def mark_layers(px):
    """The mark at px x px as two alpha masks: the part above the ribbon and the part below."""
    s = px * SS / 100.0
    tri = Image.new("L", (px * SS, px * SS), 0)
    # Rounded corners of radius r: the triangle shrunk by r towards its incentre, then grown back
    # by r with round joins (its edges drawn 2r wide, a disc at each corner).
    (ax, ay), (bx, by), (cx, cy) = MARK_TRI
    la = math.hypot(bx - cx, by - cy)
    lb = math.hypot(ax - cx, ay - cy)
    lc = math.hypot(ax - bx, ay - by)
    per = la + lb + lc
    ix, iy = (la * ax + lb * bx + lc * cx) / per, (la * ay + lb * by + lc * cy) / per
    area = abs((bx - ax) * (cy - ay) - (cx - ax) * (by - ay)) / 2
    inr = 2 * area / per
    r = 6.0
    k = (inr - r) / inr
    inner = [((ix + (x - ix) * k) * s, (iy + (y - iy) * k) * s) for x, y in MARK_TRI]
    d = ImageDraw.Draw(tri)
    d.polygon(inner, fill=255)
    d.line(inner + [inner[0]], fill=255, width=int(2 * r * s))
    for x, y in inner:
        d.ellipse([x - r * s, y - r * s, x + r * s, y + r * s], fill=255)
    wave = bezier(MARK_WAVE)
    below = Image.new("L", tri.size, 0)
    poly = [(x * s, y * s) for x, y in wave] + [(100 * s, 100 * s), (0, 100 * s)]
    ImageDraw.Draw(below).polygon(poly, fill=255)
    gap = Image.new("L", tri.size, 0)
    ImageDraw.Draw(gap).line([(x * s, y * s) for x, y in wave], fill=255, width=int(7 * s), joint="curve")
    from PIL import ImageChops
    tri = ImageChops.subtract(tri, gap)
    top = ImageChops.subtract(tri, below)
    bottom = ImageChops.multiply(tri, below)
    return top.resize((px, px), Image.LANCZOS), bottom.resize((px, px), Image.LANCZOS)


def mark_rgba(px, top_rgb=(0xF4, 0xF7, 0xFC), bottom_rgb=OCEAN_ACCENT):
    top, bottom = mark_layers(px)
    out = Image.new("RGBA", (px, px), (0, 0, 0, 0))
    out.paste(Image.new("RGBA", (px, px), top_rgb + (255,)), (0, 0), top)
    out.paste(Image.new("RGBA", (px, px), bottom_rgb + (255,)), (0, 0), bottom)
    return out


def white_mask_png(mask):
    out = Image.new("RGBA", mask.size, (255, 255, 255, 0))
    out.putalpha(mask)
    return out


def text_mask(text, size_px, stroke=0):
    font = ImageFont.truetype(POPPINS, size_px)
    bbox = font.getbbox(text, stroke_width=stroke)
    img = Image.new("L", (bbox[2] - bbox[0] + 4, bbox[3] - bbox[1] + 4), 0)
    ImageDraw.Draw(img).text((2 - bbox[0], 2 - bbox[1]), text, font=font, fill=255,
                             stroke_width=stroke, stroke_fill=255)
    return img


def type_logo(text, canvas, row_y, row_h, max_w):
    """A white wordmark whose glyphs fill rows row_y .. row_y + row_h of the canvas (the crop
    ui_type_logo.c draws), left-aligned, at most max_w wide."""
    size = 10
    while True:
        m = text_mask(text, size * SS)
        if m.height - 4 * 1 >= row_h * SS or (m.width / SS) > max_w:
            break
        size += 1
    size -= 1
    m = text_mask(text, size * SS)
    m = m.resize((max(1, m.width // SS), max(1, m.height // SS)), Image.LANCZOS)
    img = Image.new("RGBA", canvas, (255, 255, 255, 0))
    a = Image.new("L", canvas, 0)
    a.paste(m, (0, row_y + (row_h - m.height) // 2))
    img.putalpha(a)
    return img


def waves_background(w, h, top=(0x06, 0x20, 0x4A), mid=(0x0F, 0x45, 0x85), bottom=(0x24, 0x5F, 0x9C),
                     ribbons=((150, 205, 255), (100, 180, 240), (190, 220, 255)), t=26000.0):
    """The Waves menu background (ui_background.c, Ocean) at w x h, as the design mock draws it."""
    img = Image.new("RGBA", (w, h))
    px = img.load()
    for y in range(h):
        k = y / (h - 1)
        if k < 0.55:
            a, b, f = top, mid, k / 0.55
        else:
            a, b, f = mid, bottom, (k - 0.55) / 0.45
        c = tuple(int(a[i] + (b[i] - a[i]) * f) for i in range(3))
        for x in range(w):
            px[x, y] = c + (255,)
    sx, sy = w / 960.0, h / 544.0
    layer = Image.new("RGBA", (w, h), (0, 0, 0, 0))
    for i in range(5):
        k = i / 4.0
        col = ribbons[i % 3]
        amp, sp = 40 + k * 60, 0.00014 + k * 0.00022
        base, al = 310 + i * 28 - k * 20, 0.07 + k * 0.15
        topl, botl = [], []
        for xx in range(-30, 991, 15):
            yc = base + math.sin(xx * 0.0048 + t * sp * 1.3 + i * 1.7) * amp + math.sin(xx * 0.011 - t * sp + i) * amp * 0.28
            th = 34 + k * 34 + math.sin(xx * 0.0038 + i + t * 0.0002) * (16 + k * 20)
            topl.append((xx * sx, (yc - th / 2) * sy))
            botl.append((xx * sx, (yc + th / 2) * sy))
        rib = Image.new("RGBA", (w, h), (0, 0, 0, 0))
        ImageDraw.Draw(rib).polygon(topl + botl[::-1], fill=col + (int(255 * al),))
        layer = Image.alpha_composite(layer, rib)
    return Image.alpha_composite(img, layer)


def save(img, rel):
    path = os.path.join(VITA, rel)
    img.save(path)
    print("wrote", rel, img.size)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--nerdfont", required=True)
    args = ap.parse_args()

    for rel, (cp, px, fill) in ICONS.items():
        save(glyph_image(args.nerdfont, cp, px, fill), rel)
    for rel, (kind, size, rgb) in SYMBOLS.items():
        save(symbol_image(kind, size, rgb), rel)

    # The mark, as two white masks the top bar tints (text colour above, theme accent below).
    top, bottom = mark_layers(64)
    save(white_mask_png(top), "assets/mark_top.png")
    save(white_mask_png(bottom), "assets/mark_bottom.png")

    # Splash and wordmark art: 688 x 297 like the art it replaces (UI_SPLASH_LOGO_*).
    art = Image.new("RGBA", (688, 297), (0, 0, 0, 0))
    mk = mark_rgba(220)
    art.alpha_composite(mk, (8, 38))
    # A little heavier than the top bar's name: the splash builds the logo from particles, one per
    # 9 px cell that is a third covered (ui_splash_particles.c), and thin strokes fill few cells.
    word = text_mask("VitaPlay", 150 * SS, stroke=4 * SS)
    word = word.resize((word.width // SS, word.height // SS), Image.LANCZOS)
    scale = min(1.0, 430 / word.width)
    word = word.resize((int(word.width * scale), int(word.height * scale)), Image.LANCZOS)
    wimg = white_mask_png(word)
    art.alpha_composite(wimg, (240, (297 - word.height) // 2 + 6))
    save(art, "assets/VitaPlay_logo.png")

    # Console type wordmarks in Poppins, in the crop rows ui_type_logo.c reads (no Sony logo).
    save(type_logo("PS5", (132, 49), 8, 36, 132), "assets/PS5_logo.png")
    save(type_logo("PS4", (100, 100), 38, 24, 100), "res/assets/ps4.png")

    # Bubble (sce_sys/icon0.png, 128 x 128): Waves sky with the mark.
    bg = waves_background(256, 256)
    bub = bg.crop((0, 0, 256, 256)).resize((128, 128), Image.LANCZOS)
    m = mark_rgba(80)
    bub.alpha_composite(m, (29, 24))
    save(bub.convert("RGB").quantize(256), "res/icon0.png")

    # LiveArea background (840 x 500) and start gate (280 x 158).
    la = waves_background(840, 500)
    save(la.convert("RGB").quantize(256), "res/livearea/contents/bg.png")
    gate = waves_background(560, 316).resize((280, 158), Image.LANCZOS)
    shade = Image.new("RGBA", gate.size, (2, 5, 14, 90))
    gate = Image.alpha_composite(gate, shade)
    gm = mark_rgba(64)
    gate.alpha_composite(gm, (40, 47))
    gw = text_mask("VitaPlay", 46 * SS)
    gw = gw.resize((gw.width // SS, gw.height // SS), Image.LANCZOS)
    fit = min(1.0, 140.0 / gw.width)
    gw = gw.resize((int(gw.width * fit), int(gw.height * fit)), Image.LANCZOS)
    gate.alpha_composite(white_mask_png(gw), (114, (158 - gw.height) // 2 + 2))
    save(gate.convert("RGB").quantize(256), "res/livearea/contents/startup.png")


if __name__ == "__main__":
    main()
