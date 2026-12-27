# usage: emu_ram.py acpm.bin [more images]   (needs unicorn)
# Runs the firmware's RAM switch routine (0xe49c) on an SRAM image and logs its register writes
import sys, struct
from unicorn import *
from unicorn.arm_const import *
def run(img, frm, to, verbose=False):
    d=open(img,'rb').read()
    u=Uc(UC_ARCH_ARM, UC_MODE_THUMB|UC_MODE_MCLASS)
    u.mem_map(0,0x20000); u.mem_write(0,d)
    u.mem_map(0x20000000,0x10000)          # our own stack
    regs={}; log=[]; volts=[]
    def rd(uc,off,size,base):
        a=base+off; v=regs.get(a,0)
        if a in (0xa0400120,0xa0500120,0xa2100100,0xa2100120,0xa2100140): v|=1<<29   # PLL locked
        return v
    def wr(uc,off,size,val,base):
        a=base+off
        regs[a]=val; log.append((a,val))
    for base in (0xa0000000,0xa1000000,0xa2000000,0xa4000000):
        u.mmio_map(base,0x1000000,rd,base,wr,base)
    u.mem_map(0xe000e000,0x1000)
    # stubs: power chip access and console are not part of this question
    ops=[struct.unpack_from('<I',d,0x120e8+4*i)[0]&~1 for i in range(12)]
    stub={ops[4]:'setvolt',ops[5]:'getvolt',ops[1]:'mode',0xc518:'print'}
    n=[0]
    def code(uc,pc,size,_):
        n[0]+=1
        if pc in stub:
            k=stub[pc]
            if k=='setvolt': volts.append((uc.reg_read(UC_ARM_REG_R0),uc.reg_read(UC_ARM_REG_R1))); log.append(('V%d'%volts[-1][0],volts[-1][1])); cur[volts[-1][0]]=volts[-1][1]
            if k=='getvolt': uc.reg_write(UC_ARM_REG_R0,cur.get(uc.reg_read(UC_ARM_REG_R0),700000))
            elif k!='print': uc.reg_write(UC_ARM_REG_R0,0)
            uc.reg_write(UC_ARM_REG_PC,uc.reg_read(UC_ARM_REG_LR)|1)
    cur={}
    u.hook_add(UC_HOOK_CODE,code)
    u.reg_write(UC_ARM_REG_SP,0x20008000); u.reg_write(UC_ARM_REG_LR,0x1f001)
    u.reg_write(UC_ARM_REG_R0,frm); u.reg_write(UC_ARM_REG_R1,to); u.reg_write(UC_ARM_REG_R2,0x11d9c)
    # signature: (domain, current rate, target rate) or another order -> found by trying
    return u,log,volts,cur,n,regs
def go(img,args):
    u,log,volts,cur,n,regs=run(img,0,0)
    for r,v in zip((UC_ARM_REG_R0,UC_ARM_REG_R1,UC_ARM_REG_R2),args): u.reg_write(r,v)
    err=None
    try: u.emu_start(0xe49c|1,0x1f000,timeout=20*UC_SECOND_SCALE,count=3000000)
    except UcError as e: err=str(e)
    pc=u.reg_read(UC_ARM_REG_PC)
    return dict(err=err,pc=hex(pc),steps=n[0],ret=u.reg_read(UC_ARM_REG_R0),log=log,volts=volts,sram=bytes(u.mem_read(0,0x15000)),regs=regs)
if __name__=='__main__':
    dom=0x11d9c
    for img in sys.argv[1:]:
        r=go(img,(dom,1539000,2093000)); print(img,r['err'],'pc',r['pc'],'steps',r['steps'],'ret',r['ret'],'writes',len(r['log']),r['volts'])
