"""Themora's own art (original): the app mark (an open 3DS on an aurora tile), the 48x48 HOME Menu icon,
the flat fallback banner and the logo used by the 3D banner.

  python assets/themora_art.py
"""
import math
from pathlib import Path
import numpy as np
from PIL import Image, ImageDraw, ImageFilter, ImageFont

OUT = Path(__file__).parent
TEAL, VIOLET, PINK = (0x14, 0xb8, 0xa6), (0x7c, 0x3a, 0xed), (0xec, 0x48, 0x99)
NIGHT, NIGHT2 = (0x0f, 0x0b, 0x1e), (0x1e, 0x16, 0x3a)
WHITE = (0xfa, 0xfa, 0xf9)


def font(size, names=("seguibl.ttf", "segoeuib.ttf", "arialbd.ttf")):
    for n in names:
        try:
            return ImageFont.truetype(n, size)
        except OSError:
            pass
    return ImageFont.load_default()


def grad(w, h, stops, angle=135):
    """multi-stop linear gradient; stops = [(t, rgb)]"""
    a = math.radians(angle)
    x = np.linspace(0, 1, w)[None, :]
    y = np.linspace(0, 1, h)[:, None]
    t = (x * math.cos(a) * -1 + y * math.sin(a))
    t = (t - t.min()) / (t.max() - t.min())
    out = np.zeros((h, w, 3))
    for (t0, c0), (t1, c1) in zip(stops, stops[1:]):
        m = (t >= t0) & (t <= t1)
        k = ((t - t0) / max(1e-6, t1 - t0))[..., None]
        out = np.where(m[..., None], np.array(c0) * (1 - k) + np.array(c1) * k, out)
    a = np.full((h, w, 1), 255)
    return Image.fromarray(np.concatenate([out, a], 2).astype(np.uint8), "RGBA")


def rmask(w, h, r):
    m = Image.new("L", (w, h), 0)
    ImageDraw.Draw(m).rounded_rectangle([0, 0, w - 1, h - 1], radius=r, fill=255)
    return m


def sparkle(d, cx, cy, r, fill):
    k = r * 0.22
    d.polygon([(cx, cy - r), (cx + k, cy - k), (cx + r, cy), (cx + k, cy + k), (cx, cy + r), (cx - k, cy + k),
               (cx - r, cy), (cx - k, cy - k)], fill=fill)


def aurora_screen(w, h):
    """the top screen: a night sky with aurora ribbons and stars (a 'theme')"""
    img = grad(w, h, [(0, NIGHT2), (1, NIGHT)], 90)
    rib = Image.new("RGBA", (w, h), (0, 0, 0, 0))
    d = ImageDraw.Draw(rib)
    for i, (col, off, amp) in enumerate(((TEAL, 0.55, 0.16), (VIOLET, 0.42, 0.13), (PINK, 0.68, 0.1))):
        pts = []
        for xi in range(0, w + 1, max(1, w // 40)):
            u = xi / w
            pts.append((xi, h * (off + amp * math.sin(u * 5.5 + i * 1.7))))
        d.line(pts, fill=col + (255,), width=max(2, int(h * 0.16)))
    rib = rib.filter(ImageFilter.GaussianBlur(h * 0.05))
    img = Image.alpha_composite(img, rib)
    d = ImageDraw.Draw(img)
    for sx, sy, r in ((0.12, 0.2, 0.025), (0.33, 0.1, 0.02), (0.86, 0.16, 0.03), (0.6, 0.12, 0.018), (0.92, 0.42, 0.02)):
        d.ellipse([(sx - r) * w, sy * h - r * w, (sx + r) * w, sy * h + r * w], fill=(255, 255, 255, 230))
    return img


def mark(S):
    """the Themora mark: aurora tile with an open white 3DS on it"""
    tile = grad(S, S, [(0, TEAL), (0.55, VIOLET), (1, PINK)], 135)
    # soft light from the top
    gl = Image.new("RGBA", (S, S), (0, 0, 0, 0))
    ImageDraw.Draw(gl).ellipse([-S * 0.2, -S * 0.7, S * 1.2, S * 0.35], fill=(255, 255, 255, 70))
    tile = Image.alpha_composite(tile, gl.filter(ImageFilter.GaussianBlur(S * 0.08)))
    img = Image.new("RGBA", (S, S), (0, 0, 0, 0))
    img.paste(tile, (0, 0), rmask(S, S, int(S * 0.23)))
    u = S / 100
    dev = Image.new("RGBA", (S, S), (0, 0, 0, 0))
    d = ImageDraw.Draw(dev)
    # top half (lid) with the aurora screen
    d.rounded_rectangle([17 * u, 13 * u, 83 * u, 51 * u], radius=7 * u, fill=WHITE + (255,))
    scr = aurora_screen(int(54 * u), int(29 * u))
    dev.paste(scr, (int(23 * u), int(18 * u)), rmask(scr.width, scr.height, int(3 * u)))
    # hinge + bottom half
    d.rounded_rectangle([20 * u, 50.5 * u, 80 * u, 55 * u], radius=2 * u, fill=(0xd9, 0xd4, 0xe8, 255))
    d.rounded_rectangle([17 * u, 54 * u, 83 * u, 88 * u], radius=7 * u, fill=WHITE + (255,))
    d.rounded_rectangle([34 * u, 58 * u, 66 * u, 83 * u], radius=2.5 * u, fill=NIGHT2 + (255,))
    # bottom screen: a little grid of theme cards
    cols = (TEAL, VIOLET, PINK, (0xfb, 0xbf, 0x24))
    for i in range(4):
        cx, cy = 37 * u + (i % 2) * 14 * u, 61 * u + (i // 2) * 11 * u
        d.rounded_rectangle([cx, cy, cx + 12 * u, cy + 9 * u], radius=1.5 * u, fill=cols[i] + (255,))
    # circle pad + buttons
    d.ellipse([21 * u, 61 * u, 29 * u, 69 * u], fill=(0xb4, 0xab, 0xcc, 255))
    for bx, by in ((76, 63), (80, 67.5), (72, 67.5), (76, 72)):
        d.ellipse([(bx - 2.2) * u, (by - 2.2) * u, (bx + 2.2) * u, (by + 2.2) * u], fill=(0xb4, 0xab, 0xcc, 255))
    shadow = dev.getchannel("A").filter(ImageFilter.GaussianBlur(S * 0.03))
    sh = Image.new("RGBA", (S, S), (20, 6, 40, 0))
    sh.putalpha(shadow.point(lambda v: v * 120 // 255))
    img = Image.alpha_composite(img, sh.transform((S, S), Image.AFFINE, (1, 0, 0, 0, 1, -S * 0.02)))
    img = Image.alpha_composite(img, dev)
    d = ImageDraw.Draw(img)
    sparkle(d, 86 * u, 14 * u, 9 * u, (255, 255, 255, 255))
    sparkle(d, 10 * u, 90 * u, 5 * u, (255, 255, 255, 220))
    return img


def make_icon():
    S = 48 * 8
    mark(S).resize((48, 48), Image.LANCZOS).save(OUT / "icon.png")
    mark(512).save(OUT.parent / "docs" / "themora_mark.png")


def make_banner():
    W, H, SS = 256, 128, 4
    img = Image.new("RGBA", (W * SS, H * SS), (0, 0, 0, 0))
    ch = int(H * SS * 0.84)
    top = (H * SS - ch) // 2
    card = grad(W * SS, ch, [(0, NIGHT2), (1, NIGHT)], 135)
    img.paste(card, (0, top), rmask(W * SS, ch, 48))
    m = mark(int(ch * 0.8))
    img.alpha_composite(m, (34, top + (ch - m.height) // 2))
    d = ImageDraw.Draw(img)
    tx = 34 + m.width + 26
    d.text((tx, top + 80), "Themora", font=font(104), fill=WHITE)
    d.text((tx + 6, top + 236), "THEME DOWNLOADER", font=font(36), fill=(0x5e, 0xea, 0xd4))
    img.resize((W, H), Image.LANCZOS).save(OUT / "banner.png")


def make_logo3d():
    """source for the 3D banner's pop-out logo: the mark on top, a gap, the word below"""
    m = mark(900)
    f = font(250)
    word = "THEMORA"
    tw = int(ImageDraw.Draw(m).textlength(word, font=f))
    W = max(900, tw) + 40
    img = Image.new("RGBA", (W, 900 + 140 + 260), (0, 0, 0, 0))
    img.alpha_composite(m, ((W - 900) // 2, 0))
    ImageDraw.Draw(img).text(((W - tw) // 2, 900 + 120), word, font=f, fill=(0x5e, 0xea, 0xd4, 255))
    img.save(OUT / "banner_logo_3d.png")


if __name__ == "__main__":
    make_icon(); make_banner(); make_logo3d()
    print("ok")
