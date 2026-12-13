import render as R
def rims():
    ev=[]; t=0.3
    for n,_ in R.DRUMS:
        for v in (0.2,0.4,0.6,0.8,1.0):
            ev.append((t,R.tuned(n,0),v,'rim')); t+=0.7
        t+=0.8
    for n,_ in R.DRUMS:
        for a in ('head','rim'):
            ev.append((t,R.tuned(n,0),0.8,a)); t+=0.8
        t+=0.4
    return R.play(ev,t+1.0)
