# usage: fvmap.py acpm.bin   prints the speed/voltage/PLL table of every clock
import struct,sys
d=open(sys.argv[1],'rb').read(); B=0x12400
names="MIF INT CPUCL0 CPUCL1 G3D INTCAM CAM DISP AUD CP 10".split()
def H(o,f): return struct.unpack_from('<'+f,d,B+o)
# header: 6B,H,B,B,2B,3H,H,H,H = 6+2+4+6+6=24
for i in range(10):
    t=H(i*24,'BBBBBBHBBBBHHHHHH')
    typ,lv,mem,pll,mux,div,gear,init,gate,r0,r1,b0,b1,b2,om,orv,ot=t
    if not lv or lv>32: print(i,t); continue
    print(f"\n[{i}] type {typ} lv {lv} members {mem} pll {pll} mux {mux} div {div} gear {gear} init {init} gate {gate} rsv {r0:x},{r1:x} blk {b0:x} {b1:x} {b2:x} o_members {om:x} o_rv {orv:x} o_tab {ot:x}")
    print("   rv:",[H(orv+8*k,'II') for k in range(lv)])
    ms=H(om,'%dH'%mem); print("   members:",[hex(x) for x in ms])
    for k in range(pll):
        a,lock,plv=H(ms[k],'IHH'); pms=H(ms[k]+8,'%dI'%plv)
        print(f"   pll addr {a:x} lock {lock:x} lv {plv} pms",[f"{(p>>16)&0x3ff}/{(p>>8)&0x3f}/{p&7}" for p in pms],[hex(p) for p in pms][:3])
    for k in range(pll,mem):
        if 0 < ms[k] < 0x2bf0: print("   m",k,[hex(x) for x in H(ms[k],'4I')])
    for l in range(lv): print("   L%d"%l,list(d[B+ot+l*mem:B+ot+l*mem+mem]))
