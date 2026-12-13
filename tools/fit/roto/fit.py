"""Fit a single-layer modal head model (prototype/engine.py's JSON layer format) from one recorded hit.
Glide f(t) = f_inf (1 + g e^(-t/tau)) estimated on the main mode and removed by time-warping before the
fit; modes by subband ESPRIT on the de-glided signal; amplitudes and phases by least squares; the residual
as the engine's noise bands (1/3 octave from 200 Hz) and a modelled contact transient (burst bands and a
pulse). No recorded audio is kept."""
import numpy as np, json, sys
from scipy.signal import butter, sosfiltfilt, stft
from scipy.optimize import curve_fit
SR = 44100

def onset(y):
    e = np.abs(y); th = 0.05 * e.max()
    return int(np.argmax(e > th))

def track_main(y, t0, fguess):
    """Main mode's frequency over time (STFT peak with parabolic interpolation)."""
    nper = 2048; hop = 128
    f, t, Z = stft(y[t0:], SR, nperseg=nper, noverlap=nper - hop, nfft=8192, boundary=None)
    m = np.abs(Z); out_t, out_f = [], []
    for j in range(m.shape[1]):
        lo, hi = np.searchsorted(f, fguess * 0.85), np.searchsorted(f, fguess * 1.35)
        k = lo + int(np.argmax(m[lo:hi, j]))
        if 1 <= k < len(f) - 1:
            a, b, c = np.log(m[k - 1:k + 2, j] + 1e-12)
            d = 0.5 * (a - c) / (a - 2 * b + c + 1e-12)
            out_t.append(t[j] + nper / 2 / SR - nper / 2 / SR); out_f.append(f[k] + d * (f[1] - f[0]))
    return np.array(out_t), np.array(out_f), m

def fit_glide(tt, ff):
    sel = (tt > 0.012) & (tt < 0.45)
    def g(t, fi, gg, tau): return fi * (1 + gg * np.exp(-t / tau))
    try:
        p, _ = curve_fit(g, tt[sel], ff[sel], p0=[ff[sel][-1], 0.05, 0.06], bounds=([20, 0, 0.005], [5000, 0.6, 0.5]))
    except Exception:
        p = [np.median(ff[sel]), 0.0, 0.06]
    return p

def warp(y, g, tau):
    """remove the glide: resample on the warped time axis u(t) = t + g tau (1 - e^-t/tau) (phase-equivalent)."""
    t = np.arange(len(y)) / SR
    u = t + g * tau * (1 - np.exp(-t / tau))
    # we want z(u_k) = y(t(u_k)) on a uniform u grid
    uk = np.arange(int(u[-1] * SR)) / SR
    return np.interp(uk, u, y)

def esprit(x, fs, order):
    N = len(x); L = N // 2
    H = np.lib.stride_tricks.sliding_window_view(x, L)[:N - L + 1]
    U, s, Vh = np.linalg.svd(H.T, full_matrices=False)
    r = min(order, int(np.sum(s > s[0] * 10 ** (-45 / 20))))
    if r < 1: return np.zeros(0), np.zeros(0)
    Us = U[:, :r]
    Phi = np.linalg.lstsq(Us[:-1], Us[1:], rcond=None)[0]
    z = np.linalg.eigvals(Phi)
    return np.angle(z) * fs / (2 * np.pi), -np.log(np.abs(z) + 1e-12) * fs

def subband_modes(x, fmin=50, fmax=16000):
    edges = np.geomspace(fmin, fmax, 25)
    F, D = [], []
    t = np.arange(len(x)) / SR
    for lo, hi in zip(edges[:-1], edges[1:]):
        fc = 0.5 * (lo + hi); bw = hi - lo
        bb = x * np.exp(-2j * np.pi * fc * t)
        sos = butter(6, 0.6 * bw, fs=SR, output='sos')
        bb = sosfiltfilt(sos, bb.real) + 1j * sosfiltfilt(sos, bb.imag)
        dec = max(1, int(SR / (2.2 * bw)))
        seg = bb[::dec]
        n = min(len(seg), 1200)
        if n < 40: continue
        f, d = esprit(seg[:n], SR / dec, 14)
        f = f + fc
        ok = (f > lo) & (f < hi) & (d > 0.3) & (d < 3000)
        F += list(f[ok]); D += list(d[ok])
    return np.array(F), np.array(D)

def ls_amps(x, F, D, n):
    t = np.arange(n) / SR
    E = np.exp((-D[None, :] + 2j * np.pi * F[None, :]) * t[:, None])
    M = np.concatenate([E.real, -E.imag], 1)   # real signal: a cos + b sin
    # ridge: close modes must not fit as large cancelling pairs (they stop cancelling once decays are matched)
    G = M.T @ M; lam = 1e-3 * np.trace(G) / G.shape[0]
    c = np.linalg.solve(G + lam * np.eye(G.shape[0]), M.T @ x[:n])
    z = c[:len(F)] + 1j * c[len(F):]
    return np.abs(z), np.angle(z)

def synth(F, D, A, P, n, g=0.0, tau=0.06):
    t = np.arange(n) / SR
    u = t + g * tau * (1 - np.exp(-t / tau))
    return np.real((A * np.exp(1j * P))[None, :] * np.exp(-D[None, :] * t[:, None] + 2j * np.pi * F[None, :] * u[:, None])).sum(1)

NOISE_BANDS = [(200 * 2 ** (k / 3), 200 * 2 ** ((k + 1) / 3)) for k in range(19)]
BURST_BANDS = [(180 * 2 ** (k / 3), 180 * 2 ** ((k + 1) / 3)) for k in range(24) if 180 * 2 ** (k / 3) < 19000]

def band_env(r, lo, hi, win):
    sos = butter(2, [lo, min(hi, 20000)], 'band', fs=SR, output='sos')
    b = sosfiltfilt(sos, r)
    e = np.sqrt(np.convolve(b ** 2, np.ones(win) / win, 'same'))
    return e

def fit(path_npy, K=96, f_main_guess=None):
    y = np.load(path_npy)
    t0 = onset(y); y = y[t0:]
    # the main mode: strongest peak below 600 Hz in 30-300 ms
    seg = y[int(0.03 * SR):int(0.3 * SR)]
    S = np.abs(np.fft.rfft(seg * np.hanning(len(seg)), 1 << 18)); fr = np.fft.rfftfreq(1 << 18, 1 / SR)
    m = (fr > 60) & (fr < 600)
    fm = f_main_guess or fr[m][np.argmax(S[m])]
    tt, ff, _ = track_main(y, 0, fm)
    fi, g, tau = fit_glide(tt, ff)
    z = warp(y, g, tau)
    a0 = int(0.0015 * SR)   # fit the modes from 1.5 ms on (the contact transient takes the first ms)
    F, D = subband_modes(z[a0:a0 + int(0.6 * SR)])
    # merge duplicates within 0.3 %
    o = np.argsort(F); F, D = F[o], D[o]
    keep = [0]
    for i in range(1, len(F)):
        if F[i] / F[keep[-1]] - 1 > 0.006: keep.append(i)
    F, D = F[keep], D[keep]
    n = min(len(z) - a0, int(0.8 * SR))
    A, P = ls_amps(z[a0:], F, D, n)
    # back to t = 0 (phase and level at the onset)
    P = P - 2 * np.pi * F * a0 / SR; A = A * np.exp(D * a0 / SR)
    E = A ** 2 / (2 * np.maximum(D, 0.5))
    idx = np.argsort(-E)[:K]; idx = idx[np.argsort(F[idx])]
    F, D, A, P = F[idx], D[idx], A[idx], P[idx]
    A2, P2 = ls_amps(z, F, D, min(len(z), int(0.8 * SR)))   # refit with the kept set only, from the onset
    A, P = A2, P2
    yr = synth(F, D, A, P, len(y), g, tau)
    res = y - yr
    # noise bands from the residual (after 2 ms), the engine's form: rms peak and exp decay from the strike
    noise = []
    for lo, hi in NOISE_BANDS:
        e = band_env(res, lo, hi, int(0.004 * SR))
        a = int(0.002 * SR); seg = e[a:int(0.25 * SR)]
        k = int(np.argmax(seg)); pk = float(seg[k])
        tail = e[a + k:a + k + int(0.15 * SR)]
        tt_ = np.arange(len(tail)) / SR
        ok = tail > pk * 1e-3
        d = float(-np.polyfit(tt_[ok], np.log(tail[ok] + 1e-12), 1)[0]) if ok.sum() > 10 else 30.0
        noise.append(dict(lo=lo, hi=hi, peak_rms=pk, t_peak=(a + k) / SR, decay=max(d, 5.0)))
    # contact transient: the first 15 ms of the residual, minus what the noise bands put there, as burst bands
    burst = []
    for lo, hi in BURST_BANDS:
        e = band_env(res, lo, hi, int(0.0008 * SR))[:int(0.03 * SR)]
        k = int(np.argmax(e)); pk = float(e[k])
        tail = e[k:]; tt_ = np.arange(len(tail)) / SR; ok = tail > pk * 0.05
        d = float(-np.polyfit(tt_[ok], np.log(tail[ok] + 1e-12), 1)[0]) if ok.sum() > 8 else 300.0
        burst.append([pk * 0.6 * (1.0 if np.sqrt(lo * hi) > 800 else 0.3), max(k / SR, 2e-4), min(max(d, 300.0), 2000.0)])
    model = dict(F=F, D=D, A=A, P=P, g=float(g), tau=float(tau), f_inf=float(fi), f_main=float(fm),
                 noise=noise, burst=burst, onset=t0, len=len(y))
    return model, y, yr, res

if __name__ == '__main__':
    for p in sys.argv[1:]:
        m, y, yr, res = fit(p)
        err = 10 * np.log10(np.sum(res[:int(0.5 * SR)] ** 2) / np.sum(y[:int(0.5 * SR)] ** 2))
        print(p, 'modes', len(m['F']), 'f_main %.1f glide g %.3f tau %.3f' % (m['f_main'], m['g'], m['tau']), 'residual %.1f dB' % err)
