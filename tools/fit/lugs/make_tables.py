"""Writes plugin/dsp/LugTables.h, the per-lug model's constants for the C++ engine (plugin/dsp/Lugs.*), from this
prototype (perlug.py), so the two agree:
  - kQT: the calibration (perlug.calibrate: one lug on a 10-lug head opens the (1,1) pair by 2 %);
  - kZeros: the ideal membrane's modes (m, n, j_mn) up to 12.5 x the fundamental, by frequency (perlug.table);
  - kPatterns: LUG DETUNE's random lug turns per model and lug count, top and bottom (perlug.random_turns at 1 turn),
    for the drums on lugs (numpy's generator, so the plugin plays the patterns the prototype rendered).
Usage, from the repo root: python3 tools/fit/lugs/make_tables.py"""
import os, sys
HERE = os.path.dirname(os.path.abspath(__file__)); sys.path.insert(0, HERE)
import perlug

ROOT = os.path.join(HERE, '..', '..', '..')
# the toms' models (the redone stereo toms and their mono versions) and the lug counts they're drawn with
# (plugin/ui/DrumModel.cpp drumLook: 10"-14" 6, 15", 16" and 18" 8, the 8" (Tom 1's 10" model) 4)
MODELS = [('TOM_970_Tom10in', 6), ('TOM_970_Tom10in', 4), ('TOM_971_Tom12in', 6), ('TOM_972_Tom13in', 6),
          ('TOM_973_Tom14in', 6), ('TOM_974_Tom15in', 8), ('TOM_975_Floor16in', 8), ('TOM_976_Floor18in', 8)]
MODELS += [(m + '_monotuned', n) for m, n in MODELS]
# the snares' wires-on models (their wires-off models share their tones and the patterns; Kris, 2026-12-25), the lug
# counts they're drawn with: the Snare (its shared bank), the Popcorn Snare and the piccolo 8, the copper 10
MODELS += [('SNRE_993_Main_on_shared', 8), ('SNRE_725_SPsnare4_shared', 8), ('SNRE_724_SPsnare3_shared', 8),
           ('SNRE_960_Copper14x7', 10)]
# the single-headed drums (Kris, 2026-12-26; their top heads only): the gong drum 8, the octobans 4, as drawn
MODELS += [('TOM_735_Gong22_stereo', 8)] + [('TOM_73%d_SPoctoban%d_DRY7S' % (5 + i, i), 4) for i in range(1, 5)]
# the roto-toms (Kris, 2026-12-28; one head each): 5, 6 and 6 rods, as drawn
MODELS += [('TOM_950_Roto_8tom', 5), ('TOM_951_Roto_10tom', 6), ('TOM_952_Roto_12tom', 6)]
# the derived roto-tom sizes (2026-12-29): the 6" (the 8"'s model) 4 rods, the 14" and 16" (the 12"'s) 8
MODELS += [('TOM_950_Roto_8tom', 4), ('TOM_952_Roto_12tom', 8)]


def main():
    qt = perlug.calibrate()
    zeros = perlug.table(12.5)
    out = ['// LugTables.h: the per-lug model\'s constants (plugin/dsp/Lugs.h), written by tools/fit/lugs/make_tables.py from',
           '// the prototype (tools/fit/lugs/perlug.py). Do not edit by hand.', '#pragma once', '', 'namespace tympanis::lugs', '{', '',
           '// tension change per calibration quarter turn (perlug.calibrate)',
           'constexpr double kQT = %.17g;' % qt, '',
           '// the ideal membrane\'s modes up to 12.5 x the fundamental: m, n, j_mn, by frequency (perlug.table)',
           'struct Zero { int m, n; double j; };', 'constexpr int kNumZeros = %d;' % len(zeros), 'constexpr Zero kZeros[kNumZeros] = {']
    for m, n, j in zeros: out.append('    { %d, %d, %.17g },' % (m, n, j))
    out += ['};', '',
            '// LUG DETUNE\'s random lug turns at 1 turn (perlug.random_turns): per model and lug count, the top and bottom heads',
            'struct Pattern { const char* model; int lugs; double top[10], bottom[10]; };',
            'constexpr int kNumPatterns = %d;' % len(MODELS), 'constexpr Pattern kPatterns[kNumPatterns] = {']
    for model, n in MODELS:
        t = perlug.random_turns(model, n, 1.0, 1.0, 'top') + [0.0] * (10 - n)
        b = perlug.random_turns(model, n, 1.0, 1.0, 'bottom') + [0.0] * (10 - n)
        out.append('    { "%s", %d, { %s }, { %s } },' % (model, n, ', '.join('%.17g' % x for x in t), ', '.join('%.17g' % x for x in b)))
    out += ['};', '', '} // namespace tympanis::lugs', '']
    p = os.path.join(ROOT, 'plugin', 'dsp', 'LugTables.h')
    open(p, 'w').write('\n'.join(out))
    print('wrote', p, 'QT', qt, 'zeros', len(zeros))


if __name__ == '__main__':
    main()
