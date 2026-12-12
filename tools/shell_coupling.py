#!/usr/bin/env python3
"""Shell Resonance couplings (plugin/dsp/Shell.h; Kris, 2026-11-28, render 68).

For each tom and snare (and the snares' wires-off models) the coupling puts the shell's ring
9 dB under the drum (rms) at setting 0.5: coupling = 0.35 x rms(drum) / rms(shell bank at
coupling 1), from the drum's full-velocity head hit through modalis_render (48 kHz, 3 s,
variation and snare buzz off). The bass drums (3.0), the gong drum and the octobans (2.4) are
set by ear, not by this rule. The copper snare (Kris, 2026-12-12): the rule less 15 dB (its 2 mm copper shell
about 5.5x maple's mass per area: the head moves it about 15 dB less), with copper's modes and Q.

    tools/shell_coupling.py [--render build/tools/modalis_render/modalis_render] [--check]

Prints each drum's coupling by the rule beside Shell.h's. --check: exit 1 if any of Shell.h's
toms and snares is more than 1 dB from the rule. Shell.h keeps the values heard in render 68,
calibrated the same way from slightly different hits: within 0.6 dB of the rule.
"""
import argparse, json, math, os, re, subprocess, sys, tempfile

import numpy as np
from scipy.signal import lfilter

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
RULE = ["snare1", "snare2", "snare4", "snare4_off", "tom1", "tom2", "tom3", "tom4", "tom5", "tom6",
        "snare3", "snare3_off",
        "snarecu", "snarecu_off", "snarecu_lo", "snarecu_lo_off", "snarecu_hi", "snarecu_hi_off"]
COPPER_DB = -15.0


def specs():
    text = open(os.path.join(ROOT, "plugin/dsp/Shell.h")).read()
    out = {}
    for key, d, dep, wall, lugs, c, cu in re.findall(
            r'\{ "(\w+)", ([\d.]+), ([\d.]+), ([\d.]+), (\d+), ([\d.]+)(, true)? \}', text):
        out[key] = (float(d), float(dep), float(wall), int(lugs), float(c), bool(cu))
    return out


def modes(d, dep, wall, lugs, copper=False):
    # Shell.h's modes, coupling 1
    E, rho, nu = (125e9, 8900.0, 0.35) if copper else (6.5e9, 650.0, 0.3)
    cb = math.sqrt(E / (12 * rho * (1 - nu * nu)))
    R, L, h = d * 0.0254 / 2, dep * 0.0254, wall / 1000
    base = cb * h / (2 * math.pi * R * R) / math.sqrt(1 + 0.012 * lugs)
    out = []
    for n in range(2, 11):
        f0 = base * n * (n * n - 1) / math.sqrt(n * n + 1)
        for fac, g in ((1.0, 1.0), (math.sqrt(1 + 24 * (1 - nu) * R * R / (n * n * L * L)), 0.5)):
            f = f0 * fac
            if 120 <= f <= 6000:
                Q = 1 / (0.0015 + 4e-7 * f) if copper else 1 / (0.018 + 4e-6 * f)
                out.append((f, Q, g / math.sqrt(n - 1)))
    return out


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--render", default=os.path.join(ROOT, "build/tools/modalis_render/modalis_render"))
    ap.add_argument("--check", action="store_true")
    a = ap.parse_args()
    sr = 48000
    sp = specs()
    bad = 0
    with tempfile.TemporaryDirectory() as tmp:
        for key in RULE:
            d, dep, wall, lugs, c, cu = sp[key]
            seq = {"sample_rate": sr, "duration": 3.0, "variation": False, "noiseless": False,
                   "restrike_damp": True, "snare_buzz": 0.0, "drums": {key: {}},
                   "events": [[0.05, key, 1.0, "head"]]}
            sj, raw = os.path.join(tmp, "s.json"), os.path.join(tmp, "s.f64")
            json.dump(seq, open(sj, "w"))
            subprocess.run([a.render, "--bake", os.path.join(ROOT, "resources/bake"), "--seq", sj,
                            "--out", os.path.join(tmp, "s.wav"), "--raw", raw], check=True, capture_output=True)
            x = np.fromfile(raw)
            s = np.zeros_like(x)
            for f, Q, g in modes(d, dep, wall, lugs, cu):
                r, w = math.exp(-math.pi * f / (Q * sr)), 2 * math.pi * f / sr
                s += g * lfilter([(1 - r * r) / 2, 0, -(1 - r * r) / 2], [1, -2 * r * math.cos(w), r * r], x)
            k = 0.35 * math.sqrt(np.mean(x ** 2)) / math.sqrt(np.mean(s ** 2)) * (10 ** (COPPER_DB / 20) if cu else 1.0)
            db = 20 * math.log10(c / k) if c > 0 else float("inf")
            ok = abs(db) <= 1.0
            bad += not ok
            print(f"{key:11s} rule {k:5.2f}   Shell.h {c:5.2f}   {db:+.2f} dB  {'ok' if ok else 'FAR'}")
    for key in sp:
        if key not in RULE:
            print(f"{key:11s} by ear      Shell.h {sp[key][4]:5.2f}")
    if a.check and bad:
        print(f"{bad} coupling(s) more than 1 dB from the rule")
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
