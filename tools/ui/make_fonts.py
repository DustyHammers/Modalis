"""Makes resources/ui/Jost-Regular.ttf and Jost-Light.ttf, the editor's fonts (Kris, 2026-12-31), from Jost's
variable font (SIL OFL; https://github.com/indestructible-type/Jost, as in Google Fonts: google/fonts
ofl/jost/Jost[wght].ttf, commit d50d12f162ef).

Each is a static instance of the variable font (weight 400 and 300) with its unitsPerEm 1000 -> 1091, so its
capitals (700 units) are 0.6416 em tall, Carlito's (1314 / 2048 em): every size in the editor is an em size
measured with Carlito, and the layout is kept. The outlines are untouched. Jost has no Reserved Font Name.

Usage: python3 tools/ui/make_fonts.py JOST_VARIABLE.ttf [OUT_DIR]   (needs fontTools)"""
import os
import sys

from fontTools.ttLib import TTFont
from fontTools.varLib.instancer import instantiateVariableFont

CARLITO_CAP_EM = 1314 / 2048


def main():
    src = sys.argv[1]
    out = sys.argv[2] if len(sys.argv) > 2 else os.path.join(os.path.dirname(__file__), '..', '..', 'resources', 'ui')
    for weight, style in ((400, 'Regular'), (300, 'Light')):
        font = instantiateVariableFont(TTFont(src), {'wght': weight}, updateFontNames=True)
        font['head'].unitsPerEm = round(font['OS/2'].sCapHeight / CARLITO_CAP_EM)
        font.recalcTimestamp = False   # the variable font's dates kept: the same bytes each run
        path = os.path.join(out, 'Jost-%s.ttf' % style)
        font.save(path)
        print(path, font['head'].unitsPerEm, font['name'].getDebugName(4))


if __name__ == '__main__':
    main()
