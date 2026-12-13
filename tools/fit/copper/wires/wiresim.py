"""The copper wires-on prototype: the wires-off model's head (engine modes) coupled to N strands (libwires.so); the rest
of the wires-off model (its noise, transient, pulses) from the engine; the strands' slaps radiated through the 19 band
filters. Parameters in P (dict)."""
import sys, ctypes, json, numpy as np
sys.path.insert(0, '/home/claude/work/kit79/prototype'); import engine as E
from scipy.signal import butter, sosfilt
SR = E.SR
lib = ctypes.CDLL(__file__.rsplit('/', 1)[0] + '/libwires.so')
D_ = np.ctypeslib.ndpointer(dtype=np.float64, flags='C_CONTIGUOUS')
lib.sim.argtypes = [ctypes.c_int, ctypes.c_int, D_, D_, D_, D_, D_, D_, D_, ctypes.c_int, D_, D_, D_, D_,
                    ctypes.c_double, ctypes.c_double, ctypes.c_double, ctypes.c_double, ctypes.c_int, ctypes.c_double,
                    D_, D_, D_, D_, D_, D_, D_, D_, ctypes.c_int]
DEF = dict(imp_ms=0.5, N=20, mu=0.5, width=0.25, shape_hf=0.5, fw=110.0, fw_spread=0.25, zeta=0.03, s=0.25, gap=0.02, p0=0.004, alpha=1.5, lam=3e-4, Gh=0.02, Uref=1.0,
           S=8, seed=7, rad_db=0.0, rad_tilt=0.0, fref=211.0)
_U = {}
def unit_disp(model, art='head'):
    """the head's displacement scale: the hardest hit's peak |u| over 50 ms is Uref (mm)"""
    key = (model, art)
    if key not in _U:
        d = E.ModalDrum(model, variation=False); d.strike(1.0, art)
        w = 2 * np.pi * d.F; wr = 2 * np.pi * 211.0; c = (wr / w) ** 2
        t = np.arange(int(0.05 * SR)) / SR
        z = d.z[:, None] * np.exp((-d.D[:, None] + 1j * w[:, None]) * t[None, :])
        _U[key] = 1.0 / np.abs((c[:, None] * z.real).sum(0)).max()
    return _U[key]
def render(model, vel, P=None, art='head', n=None, bands=None, parts=False):
    P = {**DEF, **(P or {})}; n = n or int(1.0 * SR)
    d = E.ModalDrum(model, variation=False); d.strike(vel, art)
    F, D, z0 = d.F * d.tune, d.D * d._dmul(d.F), d.z.copy()
    if P.get('lossless'): D = D * 0
    p = np.exp((-D + 2j * np.pi * F) / SR); w = 2 * np.pi * F; wr = 2 * np.pi * P['fref']
    U = unit_disp(model, 'head') * P['Uref']   # one displacement scale for the drum, every articulation
    cdisp = np.ascontiguousarray(U * (wr / w) ** 2)
    rng = np.random.default_rng(P['seed']); N = int(P['N'])
    # modal mass per mode: the strands' total mass / mu (mu: the wires against the fundamental's modal mass)
    mh = N * 1.0 / P['mu']
    cfi = np.ascontiguousarray(-w / (mh * U * wr ** 2 * SR))
    # each strand's shape factor per mode: the fundamental's cluster alike for all (J0 across the set's width); the
    # others a cosine across the head at the mode's wavenumber, random phase, smaller for higher modes (a strand
    # averages them along its length)
    yj = np.linspace(-P['width'], P['width'], N); fm = P['fref']
    kap = 2.405 * F / fm; ph = rng.uniform(0, 2 * np.pi, len(F))
    from scipy.special import j0
    clus = (F > 0.75 * fm) & (F < 1.25 * fm)
    sig = np.sqrt(2) * np.cos(np.outer(yj, kap) + ph[None, :]) * np.minimum(1.0, (fm / F) ** P['shape_hf'])[None, :]
    sig[:, clus] = j0(2.405 * np.abs(yj))[:, None]
    sig = np.ascontiguousarray(sig)
    Aj = np.ascontiguousarray((sig ** 2 * (cdisp * w * np.abs(cfi))[None, :]).sum(1))
    wf = np.ascontiguousarray(P['fw'] * np.exp(rng.normal(0, P['fw_spread'], N)))
    ze = np.full(N, float(P['zeta'])); s = np.full(N, float(P['s'])); g = np.ascontiguousarray(rng.normal(0, P['gap'], N))
    om = 2 * np.pi * P['fw']; Kc = P['Kc'] if P.get('Kc') else om ** 2 * P['s'] / P['p0'] ** P['alpha']
    zr, zi = np.ascontiguousarray(z0.real.copy()), np.ascontiguousarray(z0.imag.copy())
    head, fs, sep, uo, imp = (np.zeros(n) for _ in range(5))
    if P['mu'] > 0:
        hp = np.sqrt(p)
        lib.sim(n, len(F), np.ascontiguousarray(p.real), np.ascontiguousarray(p.imag), zr, zi, cdisp, cfi, sig, N, wf, ze, s, g,
                Kc, P['alpha'], P['lam'], 1.0, int(P['S']), float(SR), head, fs, sep, uo, Aj,
                np.ascontiguousarray(hp.real), np.ascontiguousarray(hp.imag), imp, int(P['imp_ms'] * 1e-3 * SR * int(P['S'])))
    else:
        t_ = np.arange(n); head = np.real(z0[None, :] * p[None, :] ** t_[:, None]).sum(1) if n * len(F) < 3e7 else None
    d.z[:] = 0; rest = d.render(n)                       # the wires-off model's noise, transient, pulses
    # the slaps radiated: the contact force's change, through the 19 band filters (the model's own bands)
    jerk = np.diff(imp, prepend=0.0); rad = np.zeros(n)
    L = json.load(open(model))['articulations'][art]['layers'][0]['noise']
    gains = bands if bands is not None else np.ones(len(L))
    radb = []
    for b, gb in zip(L, gains):
        if b['hi'] < 1000: radb.append(None); continue
        sos = butter(2, [b['lo'], min(b['hi'], 0.45 * SR)], 'bandpass', fs=SR, output='sos')
        rb = sosfilt(sos, jerk) * 10 ** (P['rad_db'] / 20) * 1e-6; radb.append(rb); rad += gb * rb
    y = head + rest + rad
    if parts:
        Emode = 0.5 * mh * float(np.sum((w * U * (wr / w) ** 2) ** 2 * (zr ** 2 + zi ** 2)))
        E0 = 0.5 * mh * float(np.sum((w * U * (wr / w) ** 2) ** 2 * np.abs(z0) ** 2))
        return y, dict(radb=radb, E0=E0, Eend=Emode, head=head, rest=rest, rad=rad, force=fs, sep=sep, u=uo)
    return y
