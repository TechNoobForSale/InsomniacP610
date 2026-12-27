# usage: tim.py ect.bin acpm.bin   RAM parameters per speed, and where the same words sit in the SRAM
import struct,sys
e=open(sys.argv[1],'rb').read(); a=open(sys.argv[2],'rb').read()
u=lambda o:struct.unpack_from('<I',e,o)[0]
b=0x47dc
keys={}
for i in range(u(b+8)):
    p=b+12+12*i; keys[u(p)]=u(p+8)
L="2093 2002 1794 1539 1352 1014 845 676 546 419 -".split()
print('params: levels',L)
for k,off in keys.items():
    o=b+off; mode,n,l=u(o),u(o+4),u(o+8)
    print(f"\nkey {k:x} mode {mode} params {n} levels {l}")
    if n*l<=0: continue
    for r in range(min(n,20)):
        row=[u(o+12+4*(r*l+c)) for c in range(l)] if mode!=2 else [struct.unpack_from('<Q',e,o+12+8*(r*l+c))[0] for c in range(l)]
        hits=[]
        for v in set(row[:3]):
            if v>0xffff:
                q=a.find(struct.pack('<I',v&0xffffffff)); 
                if q>=0: hits.append(f"{v:x}@{q:x}")
        print('  ',r,' '.join('%x'%x for x in row[:24]), ('   SRAM: '+','.join(hits)) if hits else '')
