import sys, json, numpy as np
sys.path.insert(0, '/home/claude/work/kit79/prototype'); import engine as E
SR = E.SR
def pk(y, a, b, lo=150, hi=330):
    seg = y[int(a*SR):int(b*SR)]; N = 1 << 18
    X = np.abs(np.fft.rfft(seg*np.hanning(len(seg)), N))**2; f = np.fft.rfftfreq(N, 1/SR); m = (f > lo) & (f < hi)
    return f[m][np.argmax(X[m])], np.exp(np.sum(X[m]*np.log(f[m]))/X[m].sum())
def bands(y):
    X = np.abs(np.fft.rfft(y[:int(.5*SR)]*np.hanning(int(.5*SR))))**2; f = np.fft.rfftfreq(int(.5*SR), 1/SR)
    ed = [100, 250, 500, 1000, 2000, 4000, 8000, 16000]
    return np.array([10*np.log10(X[(f>=a)&(f<b)].sum()+1e-20) for a, b in zip(ed[:-1], ed[1:])])
for v in sys.argv[1:]:
    print('==', v)
    for wires, name in (('on', 'SNRE_CM1_copperM_on_shared'), ('off', 'SNRE_CM2_copperM_off_shared')):
        p = f'{v}/models/{name}.json'
        rows = []
        for art in ('head', 'rim', 'side'):
            out = []
            for vel in (127, 100, 70, 40, 20):
                d = E.ModalDrum(p, variation=False); d.strike(vel/127, art); y = d.render(int(.6*SR))
                f1, c1 = pk(y, 0, .15); out.append('%3d:%3.0f/%3.0f %5.1fdB' % (vel, f1, c1, 20*np.log10(np.abs(y).max())))
            rows.append('   %-4s %s' % (art, ' | '.join(out)))
        print(' wires', wires, '(vel: early peak / centre Hz, peak level)'); print('\n'.join(rows))
