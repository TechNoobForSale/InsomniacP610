# Runs the firmware's switch routine for PLL-only clocks (0xdc98) for the GPU on an SRAM image (needs unicorn).
# usage: emu_gpu.py acpm.bin
import struct,sys
from unicorn import *
from unicorn.arm_const import *
D4=0x11d9c+4*0x28
def go(img,frm,to,entry=0xdc98,args=None):
    d=bytearray(img); struct.pack_into('<I',d,D4+0x10,frm)
    u=Uc(UC_ARCH_ARM,UC_MODE_THUMB|UC_MODE_MCLASS); u.mem_map(0,0x20000); u.mem_write(0,bytes(d)); u.mem_map(0x20000000,0x10000); u.mem_map(0xe000e000,0x1000)
    regs={}; log=[]; reads=set(); n=[0]; unk=set()
    def rd(uc,off,size,base):
        a=base+off; v=regs.get(a,0)
        if a not in regs: unk.add(a)
        if a&0xffff in (0x100,0x120,0x140,0x160): v|=1<<29
        return v
    def wr(uc,off,size,val,base): regs[base+off]=val; log.append((hex(base+off),val))
    for b in (0xa0000000,0xa1000000,0xa2000000,0xa4000000): u.mmio_map(b,0x1000000,rd,b,wr,b)
    ops=[struct.unpack_from('<I',d,0x120e8+4*i)[0]&~1 for i in range(12)]
    stub={ops[4]:'setvolt',ops[5]:'getvolt',ops[1]:'mode',0xc518:'print'}; cur={}
    def code(uc,pc,size,_):
        n[0]+=1
        k=stub.get(pc)
        if not k: return
        r0=uc.reg_read(UC_ARM_REG_R0); r1=uc.reg_read(UC_ARM_REG_R1)
        if k=='setvolt': log.append(('VOLT%d'%r0,r1)); cur[r0]=r1
        if k=='mode': log.append(('MODE',r0,r1))
        if k=='getvolt': uc.reg_write(UC_ARM_REG_R0,cur.get(r0,volt0))
        elif k!='print': uc.reg_write(UC_ARM_REG_R0,0)
        uc.reg_write(UC_ARM_REG_PC,uc.reg_read(UC_ARM_REG_LR)|1)
    rv,lv=struct.unpack_from('<H',d,0x12474)[0],d[0x12461]
    rows=[struct.unpack_from('<II',d,0x12400+rv+8*i) for i in range(lv)]
    volt0=next(v for r,v in rows if r<=frm)
    # the PLL starts where the current speed has it
    tab=struct.unpack_from('<H',d,0x12476)[0]; mem=struct.unpack_from('<H',d,0x12472)[0]; ph=struct.unpack_from('<H',d,0x12400+mem)[0]
    i=[r for r,_ in rows].index(next(r for r,_ in rows if r<=frm))
    pms=struct.unpack_from('<I',d,0x12400+ph+8+4*d[0x12400+tab+i])[0]
    regs[0xa1430120]=0x80000010|pms
    u.hook_add(UC_HOOK_CODE,code)
    u.hook_add(UC_HOOK_MEM_READ,lambda uc,acc,a,s,v,_: reads.add(a) if 0x12400<=a<0x13fff else None)
    w=[]; u.hook_add(UC_HOOK_MEM_WRITE,lambda uc,acc,a,s,v,_: w.append((hex(a),s,v)) if a<0x20000 else None)
    u.reg_write(UC_ARM_REG_SP,0x20008000); u.reg_write(UC_ARM_REG_LR,0x1f001)
    for r,v in zip((UC_ARM_REG_R0,UC_ARM_REG_R1,UC_ARM_REG_R2),args or (4,to)): u.reg_write(r,v)
    err=None
    try: u.emu_start(entry|1,0x1f000,count=3000000)
    except UcError as e: err=str(e)
    return dict(err=err,pc=hex(u.reg_read(UC_ARM_REG_PC)),n=n[0],ret=u.reg_read(UC_ARM_REG_R0),log=log,reads=reads,w=w,regs=regs,unk=unk)
if __name__=='__main__':
    s=open(sys.argv[1],'rb').read()
    for f,t in ((949000,1053000),(1053000,949000),(260000,1053000),(1053000,260000)):
        r=go(s,f,t); print(f,'->',t,'error',r['err'],'returned',r['ret']); print('   ',[(a,hex(v)) if not a.startswith('V') else (a,v) for a,v in [x[:2] for x in r['log']]])
