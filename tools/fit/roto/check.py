import numpy as np, sys
sys.path.insert(0, '/home/claude/work/roto/tools')
import fit as F_
SR=44100
def report(y, yr):
    res=y-yr
    out=[]
    for a,b in [(0,.005),(.005,.03),(.03,.1),(.1,.3),(.3,.8)]:
        A,B=int(a*SR),int(b*SR)
        e=np.sum(y[A:B]**2)+1e-20; r=np.sum(res[A:B]**2)
        out.append('%g-%gms %.1f'%(a*1000,b*1000,10*np.log10(r/e)))
    return ', '.join(out)
if __name__=='__main__':
    for p in sys.argv[1:]:
        m,y,yr,res=F_.fit(p)
        print(p.split('.')[0], 'f %.0f g %.3f tau %.3f | '%(m['f_main'],m['g'],m['tau'])+report(y,yr))
