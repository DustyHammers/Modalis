import glob, numpy as np, soundfile as sf
fs=sorted(glob.glob('wav/*DRY*_v*.wav'))
gap=np.zeros(int(0.25*44100)); seq=[]
order=['KICK_705','KICK_707','KICK_709','SNRE_720','SNRE_722','SNRE_724','SNRE_725','TOM_729','TOM_730','TOM_731','TOM_732','TOM_733','TOM_734','TOM_735','TOM_736','TOM_737','TOM_738','TOM_739']
for o in order:
    for v in (1,4,7):
        f=[x for x in fs if o in x and x.endswith(f'_v{v}.wav')][0]
        x,_=sf.read(f); seq+= [x*[0.35,0.6,0.9][[1,4,7].index(v)], gap]
y=np.concatenate(seq); sf.write('out/01_decoded_originals_DRY_v1-v4-v7.wav',(y*0.9).astype(np.float32),44100,subtype='PCM_24')
print(len(y)/44100)
