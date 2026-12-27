# usage: fit.py acpm.bin   finds t and c in  field = ceil(t * MHz + c)  for each field of the RAM timing words
import struct, math, sys
a=open(sys.argv[1],'rb').read()
F=[2093,2002,1794,1539,1352,1014,845,676,546,419,800]
T=[struct.unpack_from('<18I',a,0x131a0+72*i) for i in range(11)]
def fit(vals):
    """value = max(mn, ceil(t*f + c)); returns all (t,c) that reproduce every step"""
    mn=min(vals); out=[]
    for c10 in range(-40,41):
        c=c10/4
        lo,hi=0,1e9
        for v,f in zip(vals,F):
            hi=min(hi,(v-c)/f)                 # ceil(x)<=v
            if v>mn: lo=max(lo,(v-1-c)/f)       # ceil(x)>=v
        if lo<hi and hi>0: out.append((c,lo,hi))
    return out
def pred(sol,f,mn):
    r=set()
    for c,lo,hi in sol:
        for t in (lo+(hi-lo)*1e-6,(lo+hi)/2,hi):
            r.add(max(mn,math.ceil(t*f+c-1e-9)))
    return min(r),max(r)
tg=[2132,2158,2184,2210,2236,2249]
for w in range(18):
    vals=[t[w] for t in T]
    if len(set(vals))==1: continue
    # split at bits that never change / nibble boundaries
    print('word',w,' '.join('%08x'%v for v in vals))
    for hi,lo in ((31,28),(27,24),(31,24),(23,20),(19,16),(23,16),(15,12),(11,8),(15,8),(7,4),(3,0),(7,0),(16,12),(11,5),(11,4),(17,12),(11,6),(5,0),(27,20)):
        f=[(v>>lo)&((1<<(hi-lo+1))-1) for v in vals]
        if len(set(f))==1: continue
        s=fit(f)
        if s: print('   [%d:%d]'%(hi,lo),f,'fits',len(s),' c %.2f..%.2f t %.4f'%(s[0][0],s[-1][0],s[len(s)//2][2]*1000),'pred',[ '%d-%d'%pred(s,x,min(f)) for x in tg])
