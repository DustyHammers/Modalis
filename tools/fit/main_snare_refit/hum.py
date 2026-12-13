"""Spectrum of each file's last 0.5 s (tail of the loudest hit, then quiet): look for mains hum lines."""
import sys, numpy as np, soundfile as sf
for f in sys.argv[1:]:
    x, sr = sf.read(f, always_2d=True); y = x[-int(0.5*sr):, 0]
    S = np.abs(np.fft.rfft(y*np.hanning(len(y)))); fr = np.fft.rfftfreq(len(y), 1/sr)
    def lv(a,b): return 20*np.log10(S[(fr>=a)&(fr<b)].max()+1e-12)
    print(f.split('/')[-1][:30].ljust(30), 'len %.2f s'%(len(x)/sr), ' '.join('%d:%5.1f'%(h, lv(h-2,h+2)-lv(h+8,h+30)) for h in (50,60,100,120,150,180)))
