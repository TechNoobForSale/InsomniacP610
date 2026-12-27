# usage: thumbdis.py acpm.bin start end   disassembles the power firmware (needs capstone)
import sys,struct
from capstone import *
d=open(sys.argv[1],'rb').read()
a=int(sys.argv[2],0) if len(sys.argv)>2 else 0; e=int(sys.argv[3],0) if len(sys.argv)>3 else len(d)
base=int(sys.argv[4],0) if len(sys.argv)>4 else 0
md=Cs(CS_ARCH_ARM,CS_MODE_THUMB|CS_MODE_MCLASS); md.skipdata=True
for i in md.disasm(d[a:e],base+a):
    x=''
    if '[pc' in i.op_str:
        try:
            off=int(i.op_str.split('#')[1].rstrip(']'),0); t=((i.address+4)&~3)+off-base
            x=' ; =0x%08x'%struct.unpack('<I',d[t:t+4])[0]
        except Exception: pass
    print(f'{i.address:05x}: {i.mnemonic:8s} {i.op_str}{x}')
