"""The LUGS window mockups (2026-12-23; not approved yet, docs/LUGS.md), drawn over the editor's own TUNING page.

The window opens from a LUGS  > button at the end of the TUNING page's LUG DETUNE row, below the TUNE and LUG DETUNE rows
(the rows it covers dimmed). An earlier version opened it from a LUGS button in the left column, in the drum's place on
the DRUM page; replaced the same day by this one (the per-lug settings belong with Tuning).

Input: the snapshot tool's TUNING page for Tom 3 (1536 x 1024):
    build/.../modalis_snapshot SNAP_DIR          (writes SNAP_DIR/tuning-tom3.png among the rest)
    python3 docs/ui/lugs_mockup.py SNAP_DIR OUT_DIR
Needs cairocffi, Pillow, numpy and the Carlito font installed (resources/ui/Carlito-Regular.ttf).
Writes LUGS_in_tuning_1_closed.png (the button), _2_open_A.png (turns as numbers on the drawing, arrows on the one
selected), _3_open_B.png (turns in boxes), _4_bottom_A.png (the BOTTOM HEAD tab). The example: the 5 o'clock lug
2 turns down, the 11 o'clock 1 up; the pitch readout's -9 cents is what tools/fit/lugs/perlug.py gives for that on the
13" (the bottom tab's +3 cents is a placeholder: the prototype doesn't turn bottom-head lugs yet). The shading is a
sketch of which lugs are off (a lobe from each lug's rim), not the prototype's stress field."""
import math, os, sys, numpy as np, cairocffi as cairo
from PIL import Image

BG, WIN, BORDER, LIT = (15, 14, 15), (18, 17, 16), (83, 71, 57), (118, 98, 76)
TEXT, DIM, CREAM, CHROME = (167, 167, 164), (105, 94, 82), (205, 195, 175), (175, 175, 172)
WX0, WY0, WX1, WY1 = 600, 262, 1340, 862
CX, CY, R = 970, 562, 150
CLOCK6, CLOCK8 = [1, 3, 5, 7, 9, 11], [0.75, 2.25, 3.75, 5.25, 6.75, 8.25, 9.75, 11.25]


def rgb(c, a=1.0): return (c[0] / 255, c[1] / 255, c[2] / 255, a)


def text(ctx, s, x, y, size=14.5, col=TEXT, track=2.6, align='left'):
    ctx.select_font_face('Carlito', cairo.FONT_SLANT_NORMAL, cairo.FONT_WEIGHT_NORMAL); ctx.set_font_size(size)
    w = sum(ctx.text_extents(ch)[4] + track for ch in s) - track
    x0 = x - w / 2 if align == 'center' else (x - w if align == 'right' else x)
    ctx.set_source_rgba(*rgb(col))
    for ch in s:
        ctx.move_to(x0, y); ctx.show_text(ch); x0 += ctx.text_extents(ch)[4] + track
    return w


def box(ctx, x0, y0, x1, y1, col=BORDER, fill=None, lw=1.5):
    if fill: ctx.set_source_rgba(*rgb(fill)); ctx.rectangle(x0, y0, x1 - x0, y1 - y0); ctx.fill()
    ctx.set_source_rgba(*rgb(col)); ctx.set_line_width(lw); ctx.rectangle(x0 + .5, y0 + .5, x1 - x0, y1 - y0); ctx.stroke()


def pos(clock, r):
    th = clock / 12 * 2 * math.pi
    return CX + r * math.sin(th), CY - r * math.cos(th)


def tension_shading(img, turns, clocks):
    """where the head is tighter or slacker than even: each lug's turns as a lobe from its rim toward the centre"""
    ang = np.asarray(clocks) / 12 * 2 * np.pi
    H, W = img.shape[:2]; yy, xx = np.mgrid[0:H, 0:W]
    dx, dy = (xx - CX) / R, -(yy - CY) / R; r = np.hypot(dx, dy); th = np.arctan2(dx, dy)
    d = np.zeros_like(r)
    for t, a in zip(turns, ang):
        if t: d += t * np.exp(-(np.angle(np.exp(1j * (th - a))) / 0.55) ** 2) * r ** 1.6
    d = np.clip(d / 1.6, -1, 1); inside = r < 0.985
    out = img.astype(float)
    warm = np.array([165, 122, 74]); dark = np.array([70, 84, 100])
    a_w = np.where(inside & (d > 0), 0.7 * d, 0)[..., None]; a_d = np.where(inside & (d < 0), 0.7 * -d, 0)[..., None]
    out = out * (1 - a_w) + warm * a_w; out = out * (1 - a_d) + dark * a_d
    return out.clip(0, 255).astype(np.uint8)


def head(ctx, clocks, stick=True):
    ctx.new_path(); ctx.set_line_width(1.0)
    for i in range(1, 9):                                   # the head's mesh: rings and spokes, as the DRUM page draws it
        ctx.set_source_rgba(*rgb(CREAM, 0.16)); ctx.new_sub_path(); ctx.arc(CX, CY, R * i / 9, 0, 2 * math.pi); ctx.stroke()
    for k in range(36):
        a = k / 36 * 2 * math.pi
        ctx.move_to(CX + R * 0.111 * math.cos(a), CY + R * 0.111 * math.sin(a)); ctx.line_to(CX + R * math.cos(a), CY + R * math.sin(a))
        ctx.set_source_rgba(*rgb(CREAM, 0.11)); ctx.stroke()
    ctx.set_source_rgba(*rgb(CREAM, 0.55)); ctx.set_line_width(1.4); ctx.new_sub_path(); ctx.arc(CX, CY, R, 0, 2 * math.pi); ctx.stroke()
    for rr, a in ((R + 7, 0.75), (R + 13, 0.55)):         # the hoop
        ctx.set_source_rgba(*rgb(CHROME, a)); ctx.set_line_width(1.3); ctx.new_sub_path(); ctx.arc(CX, CY, rr, 0, 2 * math.pi); ctx.stroke()
    if stick:
        x, y = pos(6, 0.35 * R)
        ctx.set_source_rgba(*rgb(LIT, 0.95)); ctx.set_line_width(1.6)
        ctx.new_sub_path(); ctx.arc(x, y, 6, 0, 2 * math.pi); ctx.stroke(); ctx.new_sub_path(); ctx.arc(x, y, 1.8, 0, 2 * math.pi); ctx.fill()
        text(ctx, 'STICK', x, y + 22, size=11, col=DIM, track=2.0, align='center')


def lug(ctx, clock, sel):
    x, y = pos(clock, R + 24); th = clock / 12 * 2 * math.pi
    ctx.save(); ctx.translate(x, y); ctx.rotate(th)
    ctx.set_source_rgba(*rgb(LIT if sel else CHROME, 1.0 if sel else 0.8)); ctx.set_line_width(1.4)
    ctx.rectangle(-6, -8, 12, 16); ctx.stroke()            # the rod's head (a square-ish claw seen from above)
    ctx.move_to(0, 8); ctx.line_to(0, 15); ctx.stroke()     # the rod toward the hoop
    ctx.restore()


def fmt(t): return '0' if t == 0 else ('%+d' % t).replace('-', '\u2212')


def window(ctx, title_tab, pitch):
    box(ctx, WX0, WY0, WX1, WY1, BORDER)
    text(ctx, 'LUGS', WX0 + 34, WY0 + 41, size=16, track=3.2)
    box(ctx, WX1 - 127, WY0 + 27, WX1 - 71, WY0 + 46, LIT); text(ctx, 'EVEN', WX1 - 99, WY0 + 41, size=11, col=TEXT, track=1.6, align='center')
    ctx.set_source_rgba(*rgb(TEXT)); ctx.set_line_width(1.6)
    ctx.move_to(WX1 - 47, WY0 + 29); ctx.line_to(WX1 - 33, WY0 + 43); ctx.move_to(WX1 - 33, WY0 + 29); ctx.line_to(WX1 - 47, WY0 + 43); ctx.stroke()
    # TOP HEAD / BOTTOM HEAD tabs
    xs = {'TOP HEAD': WX0 + 84, 'BOTTOM HEAD': WX0 + 220}
    for t, x in xs.items():
        w = text(ctx, t, x, WY0 + 88, size=13.5, col=TEXT if t == title_tab else DIM, track=2.4)
        if t == title_tab: ctx.set_source_rgba(*rgb(LIT)); ctx.set_line_width(2); ctx.move_to(x, WY0 + 100); ctx.line_to(x + w, WY0 + 100); ctx.stroke()
    text(ctx, 'LUG TURNS', WX1 - 34, WY0 + 88, size=11, col=DIM, track=1.8, align='right')
    # pitch readout (as the VELOCITY SENSITIVITY row)
    text(ctx, 'PITCH FROM LUGS', WX0 + 34, WY0 + 562, size=13.5, track=2.4)
    box(ctx, WX0 + 270, WY0 + 545, WX0 + 370, WY0 + 569, BORDER); text(ctx, pitch, WX0 + 320, WY0 + 562, size=13.5, col=TEXT, track=1.2, align='center')
    # legend
    for i, (lab, c) in enumerate((('TIGHT', (165, 122, 74)), ('SLACK', (70, 84, 100)))):
        x = WX1 - 180 + i * 84
        box(ctx, x, WY0 + 551, x + 14, WY0 + 565, BORDER, fill=c, lw=1.0); text(ctx, lab, x + 22, WY0 + 563, size=11, col=DIM, track=1.8)


def lugs_button(ctx, base, lit):
    box(ctx, 1410, 212, 1490, 237, LIT if lit else BORDER, fill=tuple(base[224, 1450]))
    text(ctx, 'LUGS  <' if lit else 'LUGS  >', 1450, 229, size=12, col=TEXT, track=2.2, align='center')


def dim_rest(img):
    """the TUNING rows the window covers, dimmed around it"""
    out = img.copy(); y0, y1, x0, x1 = 252, 940, 440, 1500
    region = out[y0:y1, x0:x1].astype(np.float32) * 0.35
    out[y0:y1, x0:x1] = region.astype(np.uint8)
    return out


def surface(img):
    surf = cairo.ImageSurface(cairo.FORMAT_RGB24, img.shape[1], img.shape[0])
    buf = np.ndarray((img.shape[0], surf.get_stride() // 4, 4), np.uint8, surf.get_data())
    buf[:, :img.shape[1], 2], buf[:, :img.shape[1], 1], buf[:, :img.shape[1], 0] = img[..., 0], img[..., 1], img[..., 2]
    surf.mark_dirty(); ctx = cairo.Context(surf); ctx.set_antialias(cairo.ANTIALIAS_BEST)
    return surf, ctx


SNAP, OUT = sys.argv[1], sys.argv[2]
BASE = os.path.join(SNAP, 'tuning-tom3.png')


def make_closed(out):
    base = np.array(Image.open(BASE).convert('RGB'))
    surf, ctx = surface(base.copy()); lugs_button(ctx, base, False); surf.write_to_png(out)


def make(out, variant, tab='TOP HEAD'):
    base = np.array(Image.open(BASE).convert('RGB'))
    img = dim_rest(base); img[WY0:WY1 + 1, WX0:WX1 + 1] = WIN
    clocks = CLOCK6
    turns = [0, 0, -2, 0, 0, 1] if tab == 'TOP HEAD' else [0, 0, 0, 1, 0, 0]
    sel = 2 if tab == 'TOP HEAD' else 3
    img = tension_shading(img, turns, clocks)
    surf, ctx = surface(img)
    window(ctx, tab, '\u22129 cents' if tab == 'TOP HEAD' else '+3 cents')
    lugs_button(ctx, base, True)
    head(ctx, clocks, stick=(tab == 'TOP HEAD'))
    for i, c in enumerate(clocks):
        lug(ctx, c, i == sel)
        x, y = pos(c, R + 62)
        if variant == 'A':
            col = LIT if i == sel else (TEXT if turns[i] else DIM)
            text(ctx, fmt(turns[i]), x, y + 6, size=17 if i == sel else 15, col=col, track=0.5, align='center')
            if i == sel:   # drag up / down, or the arrows: one turn a step
                ctx.set_source_rgba(*rgb(LIT))
                for sgn in (-1, 1):
                    ty = y + sgn * 16 + 1
                    ctx.move_to(x - 6, ty); ctx.line_to(x + 6, ty); ctx.line_to(x, ty + sgn * 8); ctx.close_path(); ctx.fill()
        else:
            bx0, by0 = x - 28, y - 13
            box(ctx, bx0, by0, bx0 + 56, by0 + 26, LIT if i == sel else BORDER)
            text(ctx, fmt(turns[i]), x, y + 5, size=14.5, col=TEXT if turns[i] or i == sel else DIM, track=0.5, align='center')
    surf.write_to_png(out)


os.makedirs(OUT, exist_ok=True)
make_closed(os.path.join(OUT, 'LUGS_in_tuning_1_closed.png'))
make(os.path.join(OUT, 'LUGS_in_tuning_2_open_A.png'), 'A')
make(os.path.join(OUT, 'LUGS_in_tuning_3_open_B.png'), 'B')
make(os.path.join(OUT, 'LUGS_in_tuning_4_bottom_A.png'), 'A', tab='BOTTOM HEAD')
print('done')
