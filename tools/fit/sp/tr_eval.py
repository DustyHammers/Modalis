import sys,json,numpy as np; sys.path.insert(0,'/home/claude/work')
import engine as NEW, engine_v9_before_noclick_bdc90c as OLD
from scipy.signal import butter,sosfiltfilt
SR=44100; OB=[(100,400),(400,1000),(1000,2500),(2500,6000),(6000,16000)]
def lv(y,b,a,c): s=sosfiltfilt(butter(3,b,'band',fs=SR,output='sos'),y)[int(a*SR):int(c*SR)]; return 10*np.log10(np.mean(s**2)+1e-20)
def ev(old_p,new_p,art,vels):
    worst=0; rows=[]
    for v in vels:
        a=OLD.ModalDrum(old_p,vel_range_db=24); a.strike(v,art=art); ya=a.render(SR//2)
        db=[];pk=[]
        for seed in range(3):
            b=NEW.ModalDrum(new_p,vel_range_db=24); b.brng=np.random.default_rng(50+seed); b.rng=np.random.default_rng(7); b.strike(v,art=art); yb=b.render(SR//2)
            db.append([lv(yb,bb,0,.02)-lv(ya,bb,0,.02) for bb in OB]+[lv(yb,bb,.02,.08)-lv(ya,bb,.02,.08) for bb in OB]); pk.append(20*np.log10(np.abs(yb[:int(.03*SR)]).max()/np.abs(ya[:int(.03*SR)]).max()))
        d=np.mean(db,0); p=np.mean(pk); worst=max(worst,np.abs(d).max())
        rows.append((v,d,p))
    return worst,rows
if __name__=='__main__':
    old_p,new_p=sys.argv[1],sys.argv[2]; arts=sys.argv[3].split(',') if len(sys.argv)>3 else ['head']
    for art in arts:
        w,rows=ev(old_p,new_p,art,np.round(np.linspace(0.1,1,10),2))
        print(new_p.split('/')[-1][:24],art,'worst band diff %.1f dB'%w)
        for v,d,p in rows: print('   v%.1f 0-20ms %s | 20-80ms %s | peak %+.1f'%(v,' '.join('%+5.1f'%x for x in d[:5]),' '.join('%+4.1f'%x for x in d[5:]),p))
