import sys
def vlq(d,i):
    v=0
    while True:
        b=d[i]; i+=1; v=(v<<7)|(b&0x7f)
        if not b&0x80: return v,i
def events(path):
    d=open(path,'rb').read()
    assert d[:4]==b'MThd'
    i=14; out=[]
    while i<len(d):
        tag=d[i:i+4]; ln=int.from_bytes(d[i+4:i+8],'big'); j=i+8; end=j+ln
        run=None
        while j<end:
            dt,j=vlq(d,j); st=d[j]
            if st==0xF0 or st==0xF7:
                j+=1; l,j=vlq(d,j); out.append(('sysex',dt,d[j:j+l])); j+=l
            elif st==0xFF:
                t=d[j+1]; j+=2; l,j=vlq(d,j); out.append(('meta',dt,t,d[j:j+l])); j+=l
            else:
                if st&0x80: run=st; j+=1
                n=1 if (run&0xF0) in (0xC0,0xD0) else 2
                out.append(('ev',dt,run,d[j:j+n])); j+=n
        i=end
    return out
if __name__=='__main__':
    for e in events(sys.argv[1]):
        if e[0]=='sysex': print('sysex dt',e[1],'len',len(e[2]),e[2][:24].hex(' '),'...',e[2][-6:].hex(' '))
        else: print(e[:3], e[-1][:16].hex(' ') if isinstance(e[-1],bytes) else '')
