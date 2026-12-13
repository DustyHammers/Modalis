import glob, numpy as np, soundfile as sf
import sys; sys.path.insert(0,'.'); from modal import onset
for d in sorted(set(f.split('/')[-1][:-7] for f in glob.glob('wav/*DRY*_v1.wav'))):
    row=[]
    for v in range(1,8):
        x,sr=sf.read(f'wav/{d}_v{v}.wav'); t0=onset(x); s=x[t0:t0+882]*np.hanning(882)
        P=np.abs(np.fft.rfft(s,4096))**2; fr=np.fft.rfftfreq(4096,1/sr)
        row.append((fr*P).sum()/P.sum())
    print(f'{d:26s}', ' '.join('%5.0f'%c for c in row))
