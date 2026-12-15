#!/usr/bin/env python3
"""Generate cohesive 112x112 white-on-transparent PS5-style glyph.png logos
for all HSgod Welcome Hub widgets (matching weather/glyph.png and
payload-monitor/glyph.png).

Usage:
    python3 bridge/tools/gen_widget_glyphs.py
"""
import math
import os
from PIL import Image, ImageDraw

OUT_SIZE = 112
BASE = 128
SS = 4
S = BASE * SS
WHITE = (255, 255, 255, 255)
CLEAR = (0, 0, 0, 0)

HERE = os.path.dirname(os.path.abspath(__file__))
WIDGETS_DIR = os.path.normpath(os.path.join(HERE, "..", "widgets"))


def px(v):
    return int(round(v * SS))


def canvas():
    im = Image.new("RGBA", (S, S), CLEAR)
    return im, ImageDraw.Draw(im)


def punch_canvas():
    m = Image.new("L", (S, S), 0)
    return m, ImageDraw.Draw(m)


def apply_punch(im, mask):
    im.paste(CLEAR, (0, 0), mask)


def rrect(draw, x1, y1, x2, y2, r, fill=WHITE):
    draw.rounded_rectangle([px(x1), px(y1), px(x2), px(y2)], radius=px(r), fill=fill)


def circle(draw, cx, cy, r, fill=WHITE):
    draw.ellipse([px(cx - r), px(cy - r), px(cx + r), px(cy + r)], fill=fill)


def thick_line(draw, x1, y1, x2, y2, w, fill=WHITE):
    draw.line([px(x1), px(y1), px(x2), px(y2)], fill=fill, width=px(w))
    r = w / 2.0
    circle(draw, x1, y1, r, fill=fill)
    circle(draw, x2, y2, r, fill=fill)


def save_glyph(im, widget_id):
    out_dir = os.path.join(WIDGETS_DIR, widget_id)
    os.makedirs(out_dir, exist_ok=True)
    out_path = os.path.join(out_dir, "glyph.png")
    im.resize((OUT_SIZE, OUT_SIZE), Image.LANCZOS).save(out_path, optimize=True)
    print(f"wrote {out_path}")


def draw_playtime_tracker():
    """Bold stopwatch with crown and hands."""
    im, d = canvas()
    # Top crown & stem
    rrect(d, 50, 8, 78, 18, 5)
    rrect(d, 59, 16, 69, 28, 3)
    # Side angled pusher button
    d.polygon([
        (px(95), px(25)), (px(106), px(36)),
        (px(99), px(43)), (px(88), px(32))
    ], fill=WHITE)
    # Outer watch ring
    circle(d, 64, 72, 46)
    m, md = punch_canvas()
    circle(md, 64, 72, 34, fill=255)
    apply_punch(im, m)
    d = ImageDraw.Draw(im)
    # Center hub & clock hands (12:00 and 2:20)
    thick_line(d, 64, 72, 64, 49, 8.5)
    thick_line(d, 64, 72, 83, 81, 8.5)
    circle(d, 64, 72, 6.5)
    return im


def draw_now_playing():
    """Rounded screen/card with bold centered play triangle."""
    im, d = canvas()
    rrect(d, 10, 20, 118, 108, 22)
    m, md = punch_canvas()
    rrect(md, 22, 32, 106, 96, 13, fill=255)
    apply_punch(im, m)
    d = ImageDraw.Draw(im)
    # Clean bold play triangle with gently rounded corners (inscribed circles + tangent hull)
    v1, v2, v3 = (53, 46), (53, 82), (83, 64)
    r = 4.0
    # Draw filled triangle + 3 smooth thick edges of width 2*r
    d.polygon([
        (px(v1[0]), px(v1[1])),
        (px(v2[0]), px(v2[1])),
        (px(v3[0]), px(v3[1])),
    ], fill=WHITE)
    thick_line(d, v1[0], v1[1], v2[0], v2[1], r * 2)
    thick_line(d, v2[0], v2[1], v3[0], v3[1], r * 2)
    thick_line(d, v3[0], v3[1], v1[0], v1[1], r * 2)
    return im


def draw_game_picker():
    """Bold rounded die with 5 punched pips."""
    im, d = canvas()
    rrect(d, 14, 14, 114, 114, 24)
    m, md = punch_canvas()
    for (cx, cy) in [(40, 40), (88, 40), (64, 64), (40, 88), (88, 88)]:
        circle(md, cx, cy, 10.5, fill=255)
    apply_punch(im, m)
    return im


def draw_recent_captures():
    """Rounded photo frame with mountains and sun."""
    im, d = canvas()
    rrect(d, 10, 20, 118, 108, 20)
    m, md = punch_canvas()
    rrect(md, 21, 31, 107, 97, 11, fill=255)
    apply_punch(im, m)
    d = ImageDraw.Draw(im)
    # Sun dot
    circle(d, 44, 50, 9.5)
    # Two clean mountain peaks anchored to bottom inner frame
    d.polygon([
        (px(21), px(97)), (px(50), px(66)), (px(72), px(86)), (px(72), px(97))
    ], fill=WHITE)
    d.polygon([
        (px(55), px(97)), (px(82), px(57)), (px(107), px(90)), (px(107), px(97))
    ], fill=WHITE)
    return im


def draw_upcoming_releases():
    """Sleek diagonal launch rocket with punched window and exhaust."""
    tmp, td = canvas()
    # Side fins overlapping slightly deeper into body so there is zero seam
    td.polygon([(px(49), px(60)), (px(24), px(88)), (px(28), px(98)), (px(54), px(86))], fill=WHITE)
    td.polygon([(px(79), px(60)), (px(104), px(88)), (px(100), px(98)), (px(74), px(86))], fill=WHITE)
    # Rocket body (smooth oval + tapered tail)
    td.ellipse([px(42), px(14), px(86), px(90)], fill=WHITE)
    td.polygon([(px(45), px(66)), (px(83), px(66)), (px(78), px(94)), (px(50), px(94))], fill=WHITE)
    # Exhaust flame drop
    td.polygon([(px(55), px(101)), (px(73), px(101)), (px(64), px(120))], fill=WHITE)
    # Punch circular porthole
    m, md = punch_canvas()
    circle(md, 64, 49, 10.5, fill=255)
    apply_punch(tmp, m)
    return tmp.rotate(-42, resample=Image.BICUBIC, center=(S / 2, S / 2))


def draw_mini_status():
    """Performance gauge arc with bold needle & status pill."""
    im, d = canvas()
    cx, cy = 64, 74
    outer_r, inner_r = 50, 37
    # Draw arc from 140 deg to 400 deg (260 deg sweep over top)
    steps = 120
    pts_outer = []
    pts_inner = []
    for i in range(steps + 1):
        ang = math.radians(145 + (250.0 * i / steps))
        pts_outer.append((px(cx + math.cos(ang) * outer_r), px(cy + math.sin(ang) * outer_r)))
        pts_inner.append((px(cx + math.cos(ang) * inner_r), px(cy + math.sin(ang) * inner_r)))
    d.polygon(pts_outer + list(reversed(pts_inner)), fill=WHITE)
    # Rounded endcaps
    cap_r = (outer_r - inner_r) / 2.0
    mid_r = (outer_r + inner_r) / 2.0
    for deg in (145, 395):
        ang = math.radians(deg)
        circle(d, cx + math.cos(ang) * mid_r, cy + math.sin(ang) * mid_r, cap_r)
    # Needle pointing toward upper-right (~315 deg)
    ang = math.radians(315)
    thick_line(d, cx, cy, cx + math.cos(ang) * 32, cy + math.sin(ang) * 32, 9)
    circle(d, cx, cy, 10)
    # Small horizontal bar beneath hub
    rrect(d, 44, 98, 84, 108, 5)
    return im


def draw_mini_calendar():
    """Calendar frame with top rings, header bar, and crisp day grid."""
    im, d = canvas()
    # Top binding pegs
    rrect(d, 34, 10, 46, 30, 6)
    rrect(d, 82, 10, 94, 30, 6)
    # Main body
    rrect(d, 14, 22, 114, 114, 18)
    # Punch interior below header bar
    m, md = punch_canvas()
    rrect(md, 25, 48, 103, 103, 9, fill=255)
    apply_punch(im, m)
    d = ImageDraw.Draw(im)
    # 3x2 day squares inside
    cols = [33, 57, 81]
    rows = [57, 79]
    for r in rows:
        for c in cols:
            rrect(d, c, r, c + 14, r + 14, 4)
    return im


def main():
    glyphs = {
        "playtime-tracker": draw_playtime_tracker,
        "now-playing": draw_now_playing,
        "game-picker": draw_game_picker,
        "recent-captures": draw_recent_captures,
        "upcoming-releases": draw_upcoming_releases,
        "mini-status": draw_mini_status,
        "mini-calendar": draw_mini_calendar,
    }
    for wid, fn in glyphs.items():
        save_glyph(fn(), wid)


if __name__ == "__main__":
    main()
