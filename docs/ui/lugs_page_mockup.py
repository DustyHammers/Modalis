"""The LUGS page mockups (2026-12-25; not approved yet): the LUGS window grown to fill the whole area the TUNING page
takes (x 440-1500, y 100-940), in its place while it is open. Drawn over the snapshot tool's TUNING page.

Input: the snapshot tool's heads mode (tuning-tom3.png, faceon-tom3-250.png: Tom 3 straight on, drawn by the plugin
as every page draws it, its own die-cast hoop and head grid) and the editor's background:
    build/.../ModalisSnapshot SNAP_DIR heads
    python3 lugs_page_mockup.py SNAP_DIR BACKGROUND.png OUT_DIR
Writes LUGS_page_A.png (turns as numbers on the drawing, arrows on the one selected), LUGS_page_B.png (turns in
boxes). The example as the window's: the 5 o'clock lug 2 turns down, the 11 o'clock 1 up, -9 cents."""
import math, os, sys, numpy as np, cairocffi as cairo
from PIL import Image

HEADER, BORDER, LIT = (20, 19, 19), (83, 71, 57), (118, 98, 76)
TEXT, DIM, CHROME = (167, 167, 164), (105, 94, 82), (175, 175, 172)
AX0, AY0, AX1, AY1 = 440, 100, 1500, 940          # the TUNING page's area
CX, CY, R = 970, 528, 250                         # the head
FX, FY = -294, -278                               # the face-on drawing's top left about the head's centre
CLOCK6 = [1, 3, 5, 7, 9, 11]
NUM_R = R + 84                                    # the turns, outside the hoop's ears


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
    """where the head is tighter or slacker than even: each lug's turns as a lobe from its rim toward the centre
    (a sketch, as the window's mockups)"""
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


def paste_faceon(img, face):
    out = img.astype(np.float32); h, w = face.shape[:2]; x0, y0 = CX + FX, CY + FY
    a = face[..., 3:4] / 255.0
    out[y0:y0 + h, x0:x0 + w] = face[..., :3] * a + out[y0:y0 + h, x0:x0 + w] * (1 - a)
    return out.clip(0, 255).astype(np.uint8)


def surface(img):
    surf = cairo.ImageSurface(cairo.FORMAT_RGB24, img.shape[1], img.shape[0])
    buf = np.ndarray((img.shape[0], surf.get_stride() // 4, 4), np.uint8, surf.get_data())
    buf[:, :img.shape[1], 2], buf[:, :img.shape[1], 1], buf[:, :img.shape[1], 0] = img[..., 0], img[..., 1], img[..., 2]
    surf.mark_dirty(); ctx = cairo.Context(surf); ctx.set_antialias(cairo.ANTIALIAS_BEST)
    return surf, ctx


def fmt(t): return '0' if t == 0 else ('%+d' % t).replace('-', '\u2212')


def page(ctx, tab, pitch):
    # the header bar, as the TUNING page's TOM 3 bar: the drum and LUGS; EVEN and the X (back to the TUNING rows)
    ctx.set_source_rgba(*rgb(HEADER)); ctx.rectangle(AX0, AY0, AX1 - AX0, 33); ctx.fill()
    ctx.set_source_rgba(*rgb(LIT)); ctx.rectangle(AX0, AY0 + 33, AX1 - AX0, 2); ctx.fill()
    text(ctx, 'TOM 3   \u00b7   LUGS', AX0 + 18, AY0 + 21, size=15.5, track=3.0)
    box(ctx, AX1 - 140, AY0 + 7, AX1 - 80, AY0 + 27, LIT); text(ctx, 'EVEN', AX1 - 110, AY0 + 22, size=11, col=TEXT, track=1.6, align='center')
    ctx.set_source_rgba(*rgb(TEXT)); ctx.set_line_width(1.6)
    ctx.move_to(AX1 - 46, AY0 + 10); ctx.line_to(AX1 - 32, AY0 + 24); ctx.move_to(AX1 - 32, AY0 + 10); ctx.line_to(AX1 - 46, AY0 + 24); ctx.stroke()
    # TOP HEAD / BOTTOM HEAD
    xs = {'TOP HEAD': AX0 + 19, 'BOTTOM HEAD': AX0 + 155}
    for t, x in xs.items():
        w = text(ctx, t, x, AY0 + 77, size=13.5, col=TEXT if t == tab else DIM, track=2.4)
        if t == tab: ctx.set_source_rgba(*rgb(LIT)); ctx.set_line_width(2); ctx.move_to(x, AY0 + 89); ctx.line_to(x + w, AY0 + 89); ctx.stroke()
    text(ctx, 'LUG TURNS', AX1 - 20, AY0 + 77, size=11, col=DIM, track=1.8, align='right')
    # the pitch, and the shading's legend
    text(ctx, 'PITCH FROM LUGS', AX0 + 19, AY1 - 31, size=13.5, track=2.4)
    box(ctx, AX0 + 255, AY1 - 48, AX0 + 355, AY1 - 24, BORDER); text(ctx, pitch, AX0 + 305, AY1 - 31, size=13.5, col=TEXT, track=1.2, align='center')
    for i, (lab, c) in enumerate((('TIGHT', (165, 122, 74)), ('SLACK', (70, 84, 100)))):
        x = AX1 - 168 + i * 84
        box(ctx, x, AY1 - 44, x + 14, AY1 - 30, BORDER, fill=c, lw=1.0); text(ctx, lab, x + 22, AY1 - 32, size=11, col=DIM, track=1.8)


def stick(ctx):
    x, y = pos(6, 0.35 * R)
    ctx.set_source_rgba(*rgb(LIT, 0.95)); ctx.set_line_width(1.6)
    ctx.new_sub_path(); ctx.arc(x, y, 7, 0, 2 * math.pi); ctx.stroke(); ctx.new_sub_path(); ctx.arc(x, y, 2, 0, 2 * math.pi); ctx.fill()
    text(ctx, 'STICK', x, y + 25, size=11, col=DIM, track=2.0, align='center')


def selected_ear(ctx, clock):
    x, y = pos(clock, R + 25)
    ctx.set_source_rgba(*rgb(LIT, 1.0)); ctx.set_line_width(1.8)
    ctx.new_sub_path(); ctx.arc(x, y, 19, 0, 2 * math.pi); ctx.stroke()


def make(out, variant, snap, background):
    shot = np.array(Image.open(os.path.join(snap, 'tuning-tom3.png')).convert('RGB'))
    bg = np.array(Image.open(background).convert('RGB'))
    face = np.asarray(Image.open(os.path.join(snap, 'faceon-tom3-250.png')).convert('RGBA')).astype(np.float32)
    img = shot.copy(); img[AY0:AY1, AX0:AX1] = bg[AY0:AY1, AX0:AX1]     # the TUNING rows gone, the page's own background
    turns, sel = [0, 0, -2, 0, 0, 1], 2
    img = tension_shading(img, turns, CLOCK6)
    img = paste_faceon(img, face)
    surf, ctx = surface(img)
    page(ctx, 'TOP HEAD', '\u22129 cents')
    stick(ctx)
    selected_ear(ctx, CLOCK6[sel])
    for i, c in enumerate(CLOCK6):
        x, y = pos(c, NUM_R)
        if variant == 'A':
            col = LIT if i == sel else (TEXT if turns[i] else DIM)
            text(ctx, fmt(turns[i]), x, y + 7, size=19 if i == sel else 17, col=col, track=0.5, align='center')
            if i == sel:   # drag up / down, or the arrows: one turn a step
                ctx.set_source_rgba(*rgb(LIT))
                for sgn in (-1, 1):
                    ty = y + sgn * 19 + 1
                    ctx.move_to(x - 7, ty); ctx.line_to(x + 7, ty); ctx.line_to(x, ty + sgn * 9); ctx.close_path(); ctx.fill()
        else:
            box(ctx, x - 30, y - 14, x + 30, y + 14, LIT if i == sel else BORDER)
            text(ctx, fmt(turns[i]), x, y + 6, size=15.5, col=TEXT if turns[i] or i == sel else DIM, track=0.5, align='center')
    surf.write_to_png(out)


if __name__ == '__main__':
    SNAP, BACKGROUND, OUT = sys.argv[1], sys.argv[2], sys.argv[3]
    os.makedirs(OUT, exist_ok=True)
    make(os.path.join(OUT, 'LUGS_page_A.png'), 'A', SNAP, BACKGROUND)
    make(os.path.join(OUT, 'LUGS_page_B.png'), 'B', SNAP, BACKGROUND)
    print('done')
