# usage: ect.py ect.bin   lists the blocks of the bootloader's parameter table
import struct,sys
e=open(sys.argv[1],'rb').read()
u=lambda o:struct.unpack_from('<I',e,o)[0]
def st(o):
    l=u(o)+1; s=e[o+4:o+4+l-1].decode('latin1'); return s,o+4+((l+3)&~3)
print(e[:4],e[4:8],'total',u(8),'n',u(12))
o=16; blk={}
for i in range(u(12)):
    s,o=st(o); blk[s]=u(o); o+=4
print({k:hex(v) for k,v in blk.items()}, 'nonzero end',len(e.rstrip(b"\0")))
for name in ('TIMING','GEN','DVFS','PLL','ASV','VOLTAGE','MIFTHERM','FRAGMENT','RCC','MINLOCK','NEWTIME'):
    if name not in blk: continue
    b=blk[name]; print('\n==',name,hex(b),'pv',u(b),'ver',e[b+4:b+8],'n',u(b+8))
    p=b+12
    if name in('TIMING','NEWTIME'):
        for i in range(u(b+8)):
            k=struct.unpack_from('<Q',e,p)[0]; off=u(p+8); p+=12
            a=b+off; print('  key',hex(k),'off',hex(off),'nparam/lvl', [u(a+4*j) for j in range(6)])
    else:
        for i in range(u(b+8)):
            s,p=st(p); off=u(p); p+=4; print('  ',s,hex(off),[u(b+off+4*j) for j in range(5)])
