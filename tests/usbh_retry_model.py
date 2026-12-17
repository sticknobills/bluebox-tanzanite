"""USB controller port: the 1.5.5 interrupt code, stock and patched, run in Unicorn against a small model of the
host channel registers. Usage: python3 tests/usbh_retry_model.py STOCK.BIN PATCHED.BIN
Model limits: FS bus times are nominal; time = 1.5 cycles an instruction at 200 MHz [estimated]; the host task is
replaced by its own rule (a refused send is sent again at once). It shows the retry logic, not the unit's real load."""
import sys
from unicorn import *
from unicorn.arm_const import *
B=0x40080000; H=0x30020000; STOP=0x08000000; IRQ,SUB,NOTE,SOFCB,DISC=0x081057d6-2,0x081110f4,0x0810596c,0x08105948,0x08105960
STAT='TXERR NAK'
class M:
    def __init__(s,path,dev):
        s.dev=dev; u=s.u=Uc(UC_ARCH_ARM,UC_MODE_THUMB|UC_MODE_MCLASS)
        img=open(path,'rb').read(); u.mem_map(0x08000000,0x200000); u.mem_write(0x08040000,img)
        for a,n in ((0x30000000,0x50000),(0x20000000,0x10000),(0x38800000,0x1000),(0x58024000,0x1000),(B,0x10000),(0xe000e000,0x1000)): u.mem_map(a,n)
        s.h=int.from_bytes(img[0x081057e0-0x08040000:][:4],'little'); s.n=0; s.t=0.; s.notes=0; s.irqs=0; s.ev={}; s.rx=0; s.oktx=0; s.resub=[]
        u.hook_add(UC_HOOK_CODE,s.code); u.hook_add(UC_HOOK_MEM_WRITE,s.wr,begin=B,end=B+0xffff); u.hook_add(UC_HOOK_MEM_READ,s.rd,begin=B,end=B+0xffff)
        s.w(s.h,B); s.w(s.h+8,16); s.w(s.h+0xc,1); s.w(B+0x18,0x23000008); s.w(B+0x2c,0x080200); s.w(B+0x410,0x080200); s.w(B+0x440,5)
        s.q=[]
    def w(s,a,v): s.u.mem_write(a,(v&0xffffffff).to_bytes(4,'little'))
    def r(s,a): return int.from_bytes(s.u.mem_read(a,4),'little')
    def b(s,a): return s.u.mem_read(a,1)[0]
    def code(s,u,a,n,_):
        s.n+=1
        if a in (NOTE,SOFCB,DISC):
            if a==NOTE:
                s.notes+=1; c=u.reg_read(UC_ARM_REG_R1)&255; urb=s.b(s.h+0x28*c+0x5c)
                s.q.append((c,urb))
            u.reg_write(UC_ARM_REG_PC,u.reg_read(UC_ARM_REG_LR))
    def rd(s,u,k,a,n,v,_):
        o=a-B
        if o==0x414: s.w(a,sum(1<<c for c in range(16) if s.r(B+0x508+32*c)&s.r(B+0x50c+32*c)))
        if o==0x14: s.gint()
    def gint(s):
        ha=any(s.r(B+0x508+32*c)&s.r(B+0x50c+32*c) for c in range(16))
        g=(8 if s.sof else 0)|(0x2000000 if ha else 0)|1; s.w(B+0x14,g); return g
    sof=False
    def wr(s,u,k,a,n,v,_):
        o=a-B
        if o==0x14:
            if v&8: s.sof=False
        elif 0x500<=o<0x700:
            c=(o-0x500)//32; reg=(o-0x500)%32
            if reg==8: s.clr=(a,s.r(a)&~v); s.later.append(s.clr)
            if reg==0 and v&0x80000000:
                if v&0x40000000: s.ev[c]=(s.now()+.2,'halt')
                else: s.ev[c]=(s.now()+(6 if s.dev=='dead' else 5),'xact')
    later=[]
    def now(s): return s.t+s.n*1.5/200
    def call(s,pc,*a,stack=()):
        u=s.u; u.reg_write(UC_ARM_REG_SP,0x2000f000)
        for i,v in enumerate(stack): s.w(0x2000f000+4*i,v)
        for i,v in enumerate(a): u.reg_write((UC_ARM_REG_R0,UC_ARM_REG_R1,UC_ARM_REG_R2,UC_ARM_REG_R3)[i],v)
        u.reg_write(UC_ARM_REG_LR,STOP|1); s.n=0; s.later=[]; pc|=1
        # single steps so that write-1-to-clear registers take effect after the store
        while (pc&~1)!=STOP:
            u.emu_start(pc,STOP,count=1); 
            for x,v in s.later: s.w(x,v)
            s.later=[]; pc=u.reg_read(UC_ARM_REG_PC)|1
        s.t+=s.n*1.5/200; s.busy+=s.n*1.5/200; s.n=0
    busy=0.
    def submit(s,c,out):
        s.call(SUB,s.h,c,0 if out else 1,2,stack=(1,0x30030000,4 if out else 64,0))
    def complete(s):
        for c,(t,k) in list(s.ev.items()):
            if t>s.t: continue
            del s.ev[c]; I=B+0x508+32*c; out=c==2; msk=s.r(I+4)
            if k=='halt': s.w(I,s.r(I)|2); s.w(I-8,s.r(I-8)&0x3fffffff); continue
            if s.dev=='dead': s.w(I,s.r(I)|0x80)
            elif out and s.dev=='refuse': s.w(I,s.r(I)|0x10)
            elif out: s.w(I,s.r(I)|0x21); s.oktx+=1
            elif s.dev=='send' and s.t>=s.nextrx: s.w(I,s.r(I)|0x21); s.nextrx=s.t+2000; s.rx+=1; s.delay.append(0)
            elif s.r(I+4)&0x10: s.w(I,s.r(I)|0x10)      # NAK interrupt; masked: the core keeps asking
            else: s.ev[c]=(s.t+5,'xact')
    nextrx=0.; delay=[]
    def run(s,ms):
        for c,out in ((1,0),(2,1)):
            s.w(B+0x500+32*c,(0 if out else 0x8000)|2<<18|64); s.w(B+0x50c+32*c,0x4bd)
            p=s.h+0x28*c; s.u.mem_write(p+0x39,bytes([c,1,0 if out else 1])); s.u.mem_write(p+0x40,(64).to_bytes(2,'little')); s.u.mem_write(p+0x3f,b'\2')
        s.submit(1,0); s.submit(2,1); s.busy=0; s.irqs=s.notes=0; nsof=s.t+1000; end=s.t+ms*1000
        while s.t<end:
            if s.t>=nsof: s.sof=True; nsof+=1000
            s.complete()
            if s.gint()&s.r(B+0x18): s.irqs+=1; s.call(IRQ|1) if 0 else s.call(0x081057d4)
            elif s.q:
                c,urb=s.q.pop(0); s.t+=10; s.busy+=10     # a host task pass: queue, switch, state machine [estimated 10 us]
                if c==2 and urb==2: s.submit(2,1)
                if c==1 and urb==1: s.submit(1,0)
            else: s.t=min([nsof]+[t for t,_ in s.ev.values()])+.01
        return s.irqs/ms,s.notes/ms,100*s.busy/(ms*1000),s.rx,s.oktx
if __name__=='__main__':
    print('controller       code     interrupts/ms  task wakes/ms  interface time  received  sent')
    for dev,name in (('idle','idle'),('send','sending'),('refuse','refuses data'),('dead','not answering')):
        for lab,p in (('stock',sys.argv[1]),('limited',sys.argv[2])):
            r=M(p,dev).run(40); print(f'{name:16} {lab:8} {r[0]:12.1f} {r[1]:14.1f} {r[2]:13.1f}% {r[3]:9} {r[4]:5}')
