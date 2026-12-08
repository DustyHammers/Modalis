"""Makes resources/ui/MODALIS_Background.png, the editor's background artwork (1536 x 1024).

    python3 tools/ui/make_background.py CYMBALIS_BACKGROUND_PNG [OUT_PNG]

It is Cymbalis's background (resources/ui/CYMBALIS_Background_logo.png of Cymbalis: the light and
the vignette) with Cymbalis's title painted out, and no text: since 2026-12-08 (Kris) the editor
draws the title and subtitle itself (MODALIS, MAPLE & BRONZE MODELING; PluginEditor.cpp,
Content::buildTitle), so they can change without a new background. Until then this script drew
TYMPANIS and MAPLE MODELING INSTRUMENT in; the editor draws the new title with the same geometry.
The tabs, the boxes, the DHammers logo and everything else are drawn by the editor too.

Needs numpy, opencv-python and pillow.
"""
import os
import sys

import cv2
import numpy as np
from PIL import Image

HERE = os.path.dirname(os.path.abspath(__file__))
UI = os.path.join(HERE, '..', '..', 'resources', 'ui')


def fill_smooth(img, y0, y1, x0, x1, band=14, feather=8, deg=3):
    """Replaces img[y0:y1, x0:x1] with a polynomial surface (degree deg in x and y) fitted to a
    band around the box, blended in over feather pixels at the box's edges."""
    H, W = img.shape[:2]
    Y0, Y1, X0, X1 = max(0, y0 - band), min(H, y1 + band), max(0, x0 - band), min(W, x1 + band)
    yy, xx = np.mgrid[Y0:Y1, X0:X1]
    ring = ~((yy >= y0) & (yy < y1) & (xx >= x0) & (xx < x1))
    u, v = (xx - X0) / max(1, X1 - X0), (yy - Y0) / max(1, Y1 - Y0)
    terms = [u ** i * v ** j for i in range(deg + 1) for j in range(deg + 1 - i)]
    A = np.stack([t[ring] for t in terms], 1)
    out = img.astype(np.float32).copy()
    full = np.stack(terms, -1)
    for c in range(img.shape[2]):
        coef, *_ = np.linalg.lstsq(A, img[Y0:Y1, X0:X1, c][ring].astype(np.float32), rcond=None)
        out[Y0:Y1, X0:X1, c] = np.where(ring, out[Y0:Y1, X0:X1, c], full @ coef)
    # feather: inside the box near its edge, mix the original back in
    d = np.minimum.reduce([yy - y0, y1 - 1 - yy, xx - x0, x1 - 1 - xx]).astype(np.float32)
    w = np.clip(d / feather, 0, 1)[..., None]
    inside = (~ring)[..., None]
    blend = np.where(inside, w * out[Y0:Y1, X0:X1] + (1 - w) * img[Y0:Y1, X0:X1].astype(np.float32), out[Y0:Y1, X0:X1])
    out[Y0:Y1, X0:X1] = blend
    return np.clip(out, 0, 255).astype(np.uint8)


def main():
    src = sys.argv[1]
    out = sys.argv[2] if len(sys.argv) > 2 else os.path.join(UI, 'MODALIS_Background.png')
    bg = cv2.imread(src)
    # paint out Cymbalis's title and subtitle: each box filled with a smooth surface fitted to the
    # light in a band around it, feathered in (2026-11-27: inpainting only the text left faint
    # smudges that the smaller title no longer covers)
    for y0, y1, x0, x1 in ((80, 150, 40, 440), (170, 218, 0, 480)):
        bg = fill_smooth(bg, y0, y1, x0, x1)
    pil = Image.fromarray(cv2.cvtColor(bg, cv2.COLOR_BGR2RGB))
    pil.save(out, optimize=True)
    print(out)


if __name__ == '__main__':
    main()
