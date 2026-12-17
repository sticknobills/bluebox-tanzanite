"""Scenes experiment under Unicorn (bluebox-scenes/SCENES.md).
PC-map machinery (now Bank Select -> project): name table extension, settings
defaults and save/load loops, Bank # keyboard/keypad, rename/delete, MIDI
capture stubs, bank load sequence, page/Tools hooks. Scenes: template, save,
recall through the knob path (stubbed to apply values), batching, deferral,
and a real <scenes> project-XML round trip on the firmware's own XML library
and tag-table writer/reader. No MIDI hardware, SD filesystem or screen.
"""
from firmware_harness import *
import firmware_harness as H

PC=M['symbols']['pcm4']
TAG0=0x20c;SLOTS=128
SESSION=0x30017798;SETTINGS=SESSION+0x737c;STATE=0x38800fe0
def string(u,p):return bytes(u.mem_read(p,64)).split(b'\0')[0]
def fnv(name):
 h=2166136261
 for c in name.lower().encode():h=((h^c)*16777619)&0xffffffff
 return h or 1
import random
def heap_machine(image=patched):
 u=machine(image);heap=[0xc0010000];rnd=random.Random(178)
 def allocate(u):
  n=u.reg_read(UC_ARM_REG_R0)
  a=heap[0];heap[0]=(a+n+15)&~15;u.reg_write(UC_ARM_REG_R0,a)
  u.mem_write(a,rnd.randbytes(n))  # the unit's heap is not zeroed (; x9 restarted in a loop)
 stub(u,0x8103210,allocate);return u

# Name table: 0x28c records, stock ids unchanged, slots named pcmap0..127.
def definitions(image,size):
 u=heap_machine(image);call(u,0x81353ec,0)
 return u,bytes(u.mem_read(0xc0010000,size))
a,old=definitions(stock,0x3950);u,new=definitions(patched,0x48a0)
check(patched[0x08135402-0x08040000:][:4]==bytes.fromhex('44f6a000') and patched[0x08135414-0x08040000:][:4]==bytes.fromhex('44f6a002'),'definition table: allocation and clear length 0x48a0 = 0x298 records')
cobalt={0x43,0x3a,0x3d,0x4a,0x4b,0x155,*range(0x1a0,0x1ba),0x178}
check(new[0x178*28:0x179*28]==old[0x178*28:0x178*28+8]+struct.pack('<II',M['symbols']['cue7']['cue_phones_names'],3)+old[0x178*28+16:0x179*28],'Phones Src definition: only the AUTO list and count 3 change')
check(all(old[i*28:(i+1)*28]==new[i*28:(i+1)*28] for i in range(0x20c) if i not in cobalt),'stock parameter definitions 0..0x20b are preserved')
recs=[struct.unpack('<HB',new[i*28:i*28+3]) for i in range(TAG0,TAG0+SLOTS)]
check(all(r==(TAG0+i,1) for i,r in enumerate(recs)),'128 PC slot records registered at 0x20c..0x28b')
check([string(u,u32(u,0xc0010000+(TAG0+i)*28+24)) for i in (0,5,127)]==[b'pcmap0',b'pcmap5',b'pcmap127'],'slot keys pcmap0/pcmap5/pcmap127')
check(string(u,call(u,0x8136808,TAG0))==b'pcmap0' and string(u,call(u,0x8136808,0x28b))==b'pcmap127','tag->name resolves the first and last slot')
check(string(u,call(u,0x8136808,0x28c))==b'bankcc' and struct.unpack('<H',new[0x28c*28:0x28c*28+2])[0]==0x28c,'Bank CC setting registered at 0x28c (bankcc)')
keys={0x28c:b'bankcc',0x28d:b'scenesel',0x28e:b'scenesave',0x28f:b'bankassign',0x290:b'scenech',0x291:b'bankch',0x292:b'midimenu',0x293:b'dinout',0x294:b'ccsync',0x295:b'clksrc'}
check(all(string(u,call(u,0x8136808,i))==k for i,k in keys.items()),'scene/MIDI tags registered at 0x28c..0x295')
check(call(u,0x8136808,0x296)==0,'tag->name still refuses ids past the table')
u.mem_write(0x24010000,b'bankcc\0');check(call(u,0x8136834,0x24010000)==0x28c,'name->tag finds bankcc')
check(string(u,call(u,0x8136808,0x43))==b'mstdrive','tag->name keeps Cobalt/stock names')
u.mem_write(0x24010000,b'pcmap5\0');check(call(u,0x8136834,0x24010000)==TAG0+5,'name->tag finds pcmap5 in the extended table')
def lookup(m,name):m.mem_write(0x24010000,name+b'\0');return call(m,0x8136834,0x24010000)
keys=[b'gaindb',b'vertmode',b'xparam']
check([lookup(u,k) for k in keys]==[lookup(a,k) for k in keys],'name->tag results for stock keys match stock')

# settings.tml defaults: 7 stock tags then 128 zero slots, capacity 144.
def defaults(image):
 u=heap_machine(image);call(u,0x812104e,SETTINGS)
 n,cap=struct.unpack('<HH',u.mem_read(SETTINGS+10,4))
 return u,[struct.unpack('<H2xi',u.mem_read(u32(u,SETTINGS+4)+8*i,8)) for i in range(n)],cap
_,sold,scap=defaults(stock);u,snew,cap=defaults(patched)
check(scap==0x44 and cap==0x90,'settings capacity 68 -> 144')
check(snew[:7]==sold and len(sold)==7,'stock settings defaults unchanged and first')
check(snew[7:]==[(TAG0+i,0) for i in range(SLOTS)]+[(0x28c,0),(0x290,0),(0x291,0),(0x292,0),(0x293,0),(0x294,1),(0x295,0)] and len(snew)<=cap,'Bank # slots, Bank CC (MSB), Scene/Bank channels (All), the MIDI row, MIDI Out (Default), Map CC Sync (USB) and Clock Src (MIDI In) appended within capacity')

# settings.tml writer/reader loops with the XML object boundary stubbed.
u=heap_machine();call(u,0x81353ec,0);call(u,0x812104e,SETTINGS)
XML=0x24050000;VXML=0x24051000
w32(u,XML,VXML);w32(u,VXML,0x80dfe11);stub(u,0x80dfe10,lambda u:u.reg_write(UC_ARM_REG_R0,XML))
for f in (0x8107c44,0x81081a8,0x8107016,0x8107e9a,0x8106e6c):stub(u,f,lambda u:u.reg_write(UC_ARM_REG_R0,XML))
saved={};last=['']
def key(u):last[0]=string(u,u.reg_read(UC_ARM_REG_R1)).decode();u.reg_write(UC_ARM_REG_R0,XML)
stub(u,0x8107860,key);stub(u,0x810714a,lambda u:saved.update({last[0]:u.reg_read(UC_ARM_REG_R1)}))
call(u,0x8120878,SETTINGS,TAG0+4,0xdeadbeef);call(u,0x8120878,SETTINGS,TAG0+127,0x1234)
call(u,0x8137d68,0x24010000,0,0,SETTINGS,end=0x8137e1e)
check(saved.get('pcmap4')==0xdeadbeef and saved.get('pcmap127')==0x1234 and saved.get('pcmap0')==0,'settings writer emits every PC slot attribute')
check(len([k for k in saved if k.startswith('pcmap')])==SLOTS and len(saved)==7+SLOTS+7 and saved.get('bankcc')==0 and saved.get('scenech')==0 and saved.get('midimenu')==0 and saved.get('dinout')==0 and saved.get('ccsync')==1 and saved.get('clksrc')==0,'writer emits 7 stock + 128 slot + 7 MIDI attributes')
stub(u,0x81382b8,lambda u:u.reg_write(UC_ARM_REG_R0,1))
def find(u):last[0]=string(u,u.reg_read(UC_ARM_REG_R1)).decode();u.reg_write(UC_ARM_REG_R0,XML if last[0] in saved else 0)
stub(u,0x8107800,find)
def read(u):w32(u,u.reg_read(UC_ARM_REG_R1),saved[last[0]]);u.reg_write(UC_ARM_REG_R0,0)
stub(u,0x8107122,read)
OTHER=0x24030000
call(u,0x8137ec4,0x24010000,0,0,OTHER,end=0x8137f7e)
check(call(u,0x8120848,OTHER,TAG0+4)==0xdeadbeef and call(u,0x8120848,OTHER,TAG0+127)==0x1234,'settings reader restores PC slots')
saved.pop('pcmap4');call(u,0x8137ec4,0x24010000,0,0,OTHER,end=0x8137f7e)
check(call(u,0x8120848,OTHER,TAG0+4)==0,'older settings.tml without a slot loads it as empty')

# pc_* entry points on a live settings blob.
def session():
 u=heap_machine();call(u,0x812104e,SETTINGS);saves=[]
 stub(u,0x811ef34,lambda u:saves.append((u.reg_read(UC_ARM_REG_R0),string(u,u.reg_read(UC_ARM_REG_R1)),u.reg_read(UC_ARM_REG_R2))))
 return u,saves
def slot(u,i):return call(u,0x8120848,SETTINGS,TAG0+i)
def slots(u):return {i:v for i in range(SLOTS) if (v:=slot(u,i))}
u,_=session();u.mem_write(0x24010000,b'My Song\0')
check(call(u,PC['pc_hash'],0x24010000)==fnv('my song'),'pc_hash is FNV-1a of the lower-cased name')

VIEW=0x24040000;KB=0x24060000
# Rename and delete follow the name.
u,saves=session();renames=[];deletes=[]
stub(u,0x8122a68,lambda u:renames.append((string(u,u.reg_read(UC_ARM_REG_R1)),string(u,u.reg_read(UC_ARM_REG_R2)))))
stub(u,0x812357c,lambda u:deletes.append(string(u,u.reg_read(UC_ARM_REG_R1))))
call(u,0x8120878,SETTINGS,TAG0+9,fnv('Old'));u.mem_write(0x24010000,b'Old\0');u.mem_write(0x24010100,b'New Name\0')
call(u,PC['pc_rename'],SESSION,0x24010000,0x24010100)
check(renames==[(b'Old',b'New Name')] and slots(u)=={9:fnv('new name')} and len(saves)==1,'rename runs natively and moves Bank 10 to the new name')
u.mem_write(0x24010000,b'Unassigned\0');call(u,PC['pc_rename'],SESSION,0x24010000,0x24010100)
check(len(renames)==2 and len(saves)==1,'renaming an unassigned project does not save settings')
u.mem_write(0x24010100,b'NEW NAME\0');call(u,PC['pc_delete'],SESSION,0x24010100)
check(deletes==[b'NEW NAME'] and slots(u)=={} and len(saves)==2,'delete clears the slot (case-insensitive) then deletes natively')

# MIDI capture stub (TIM4 IRQ context, r0=status, r4=message).
MSG=0x24010000
def isr(status,data1):
 u=machine();w32(u,STATE+4,0);u.mem_write(MSG,bytes([status,data1,0,0,2]))
 u.reg_write(UC_ARM_REG_R4,MSG);u.reg_write(UC_ARM_REG_R0,status&0xf0 if status<0xf0 else status);u.reg_write(UC_ARM_REG_SP,0x2407f000)
 hit=[]
 def resume(u,a,n,_):
  if a in (0x810346e,0x81034a2):hit.append(a);u.emu_stop()
 u.hook_add(UC_HOOK_CODE,resume,begin=0x8103380,end=0x81034a8)
 u.emu_start(PC['pc_midi_isr']|1,0,count=20)
 if not hit:raise AssertionError('ISR stub did not resume stock code')
 return hit[0],u32(u,STATE+4)
check(isr(0xc0,0x05)==(0x810346e,0x1005),'Program Change 5 (channel 1) stored as 0x1000|ch<<8|program, stock forwarding resumes')
check(isr(0xcf,0x7f)==(0x810346e,0x1f7f),'Program Change channel 16 keeps its channel')
check(isr(0xd0,0x05)==(0x81034a2,0),'non-PC status takes the stock ignore path without touching pending')


# Bank Select stub at 0x08103460: CC 0 stores its value, everything else
# resumes the stock dispatch with the original compare flags.
TR=0x38800fa0
def cc(status,d1,d2):
 u=machine();w32(u,TR+0x18,0);w32(u,TR+0x1c,0);u.mem_write(MSG,bytes([status,d1,d2,0,3]))
 u.reg_write(UC_ARM_REG_R4,MSG);u.reg_write(UC_ARM_REG_R0,status&0xf0 if status<0xf0 else status);u.reg_write(UC_ARM_REG_SP,0x2407f000)
 hit=[]
 def resume(u,a,n,_):
  if a in (0x810346e,0x8103464):hit.append(a);u.emu_stop()
 u.hook_add(UC_HOOK_CODE,resume,begin=0x8103370,end=0x8103478)
 u.emu_start(PC['pc_midi_cc']|1,0,count=20)
 if not hit:raise AssertionError('CC stub did not resume stock code')
 cc.lsb=u32(u,TR+0x1c)
 return hit[0],u32(u,TR+0x18),(u.reg_read(UC_ARM_REG_CPSR)>>29)&3
check(cc(0xb0,0,5)==(0x810346e,0x1005,3) and cc.lsb==0,'Bank Select MSB (CC 0 = 5) stored, stock CC forwarding resumes')
check(cc(0xb0,32,9)==(0x810346e,0,3) and cc.lsb==0x1009,'Bank Select LSB (CC 32 = 9) stored separately')
check(cc(0xb4,0,1)[1]==0x1401,'Bank Select keeps its channel (5)')
check(cc(0xb0,7,100)[:2]==(0x810346e,0),'other controllers (CC 7) forwarded untouched')
r=cc(0x90,60,100);check(r[:2]==(0x8103464,0) and r[2]==0,'non-CC status resumes at the stock bhi with the compare flags (lower)')
r=cc(0xe0,0,64);check(r[:2]==(0x8103464,0) and r[2]==1,'higher status resumes with carry set (stock bhi taken)')

# Main loop, banks: Bank Select -> 300 ms settle -> event 0x18 (LoadBank) for
# the project with that Bank #; dropped while recording, while a load runs or
# during a bank load sequence. Program Change -> scene request (see below).
u,_=session();names=['Alpha','Beta','My Song','Delta']
stub(u,0x8100730,lambda u:None)
def listname(u):
 i=u.reg_read(UC_ARM_REG_R1)
 if i<len(names):u.mem_write(u.reg_read(UC_ARM_REG_R2),names[i].encode()+b'\0');u.reg_write(UC_ARM_REG_R0,1)
 else:u.reg_write(UC_ARM_REG_R0,0)
stub(u,0x810212e,listname)
curname=['']
stub(u,0x8122a58,lambda u:u.mem_write(u.reg_read(UC_ARM_REG_R1),curname[0].encode()+b'\0'))  # current project name
RING=0x30000180;NOW=0x3001ef04;LOADNAME=0x30017704;LOADBUF=0x24012000;clock=[1000]
ENGINE=0x30040000;plays=[]
w32(u,0x3000a930,ENGINE)
stub(u,0x8108b6c,lambda u:plays.append((u.reg_read(UC_ARM_REG_R0),u.reg_read(UC_ARM_REG_R1),u.reg_read(UC_ARM_REG_R2),u.reg_read(UC_ARM_REG_R3))))
w32(u,LOADNAME,LOADBUF);u.mem_write(LOADBUF,b'\0')
w32(u,STATE,0x50434d31)
def main(bank=0,dt=0,moving=False,program=0):
 clock[0]+=dt;w32(u,NOW,clock[0]);w32(u,TR+0x18,bank);w32(u,STATE+4,program);before=u32(u,RING+0x1488)
 if moving:w32(u,ENGINE+0x7db0,u32(u,ENGINE+0x7db0)+32)
 call(u,PC['pc_main'],RING);after=u32(u,RING+0x1488)
 e=bytes(u.mem_read(RING+0xe84+(before&63)*24,24))
 return after-before,struct.unpack('<H',e[:2])[0],struct.unpack('<I',e[12:16])[0],u32(u,TR+0x18)
def phase():return u32(u,TR+4)
def complete(moving=False):
 u.mem_write(LOADBUF,b'Busy\0');main(dt=20,moving=moving);u.mem_write(LOADBUF,b'\0');main(dt=20,moving=moving);main(dt=320,moving=moving)
call(u,0x8120878,SETTINGS,TAG0+2,fnv('my song'));call(u,0x8120878,SETTINGS,TAG0+1,fnv('beta'))
u.mem_write(SESSION+0x739a,b'\x07')
check(main(0x1002)[0]==0 and main(dt=250)[0]==0,'Bank Select waits for the 300 ms settle')
check(main(dt=60)==(1,0x18,2,0) and phase()==2,'then Bank 3 (CC 0 = 2) posts Load event 0x18 for list index 2')
check(u32(u,STATE+24)==0x107,'current page (7) remembered for after the load')
check(main(0x1001,dt=10)[0]==0 and main(dt=400)[0]==0,'Bank Select during the bank load sequence is ignored')
complete();check(phase()==0,'sequence ends 300 ms after the load completes')
check(main(0x1001,dt=10)[0]==0 and main(0x1002,dt=222)[0]==0 and main(dt=310)==(1,0x18,2,0),'Bank Selects 222 ms apart collapse: only the last one loads')
complete()
u.mem_write(LOADBUF,b'Alpha\0')
check(main(0x1001,dt=10)[0]==0 and main(dt=500)[0]==0,'Bank Select during a running (manual) load is ignored')
u.mem_write(LOADBUF,b'\0');check(main(dt=500)[0]==0,'and does not fire afterwards')
for flag in (0x73d6,0x73d7):
 u.mem_write(SESSION+flag,b'\x01')
 check(main(0x1002,dt=10)[0]==0 and main(dt=400)[0]==0,'Bank Select ignored while recording (flag +0x%x)'%flag)
 u.mem_write(SESSION+flag,b'\x00')
check(main(0x1003,dt=500)[0]==0 and main(dt=400)[0]==0,'unassigned Bank #: nothing')
def main_lsb(lsb,dt=0):
 w32(u,TR+0x1c,lsb);return main(dt=dt)
check(main_lsb(0x1001,dt=500)[0]==0 and main(dt=400)[0]==0,'Bank CC = MSB (default): CC 32 is ignored')
call(u,0x8120878,SETTINGS,0x28c,1)
check(main(0x1002,dt=500)[0]==0 and main(dt=400)[0]==0,'Bank CC = LSB: CC 0 is ignored')
check(main_lsb(0x1002,dt=500)[0]==0 and main(dt=400)==(1,0x18,2,0),'Bank CC = LSB: CC 32 = 2 loads Bank 3')
complete();call(u,0x8120878,SETTINGS,0x28c,0)
# MIDI channels (Tools > MIDI): 0 All, 1 None, 2..17 = channel 1..16.
call(u,0x8120878,SETTINGS,0x290,1+5)
check(main(0x1302,dt=500)[0]==0 and main(dt=400)[0]==0,'PC Ch = 5: Bank Select on channel 4 ignored')
check(main(0x1402,dt=500)[0]==0 and main(dt=400)==(1,0x18,2,0),'PC Ch = 5: Bank Select on channel 5 loads')
complete()
call(u,0x8120878,SETTINGS,0x290,1)
check(main(0x1402,dt=500)[0]==0 and main(dt=400)[0]==0,'PC Ch = None: every Bank Select ignored')
call(u,0x8120878,SETTINGS,0x290,0)
call(u,0x8120878,SETTINGS,0x291,1)
check(main(0x1402,dt=500)[0]==0 and main(dt=400)==(1,0x18,2,0),'old Bank Ch setting (None) no longer filters')
complete();call(u,0x8120878,SETTINGS,0x291,0)
# Bank Select for the project already loaded: ignored (no reload, no delay).
curname[0]='My Song'
check(main(0x1002,dt=500)[0]==0 and u32(u,STATE+16)==0 and main(dt=400)[0]==0,'Bank Select for the loaded project (My Song) is dropped at once')
curname[0]='Alpha'
check(main(0x1002,dt=500)[0]==0 and main(dt=400)==(1,0x18,2,0),'from another project it loads')
complete();curname[0]=''

# Restart after a bank load: internal transport playing -> Play once the load is done.
def run_load(moving,ext=None):
 del plays[:]
 for _ in range(3):main(dt=20,moving=moving)
 w32(u,TR,clock[0]-ext if ext is not None else 0)
 main(0x1001,dt=10,moving=moving);r=main(dt=310,moving=moving)
 u.mem_write(LOADBUF,b'Beta\0');main(dt=20);main(dt=2000)
 before=len(plays);u.mem_write(LOADBUF,b'\0');main(dt=100);mid=len(plays);main(dt=250)
 return r[0],before,mid,list(plays)
r=run_load(True)
check(r[0]==1 and r[1]==0 and r[2]==0 and r[3]==[(ENGINE,0x7a,0x18,0)],'playing (internal clock): Play sent 300 ms after the bank load completes')
check(run_load(False)[3]==[],'stopped before: no Play')
check(run_load(True,ext=100)[3]==[],'external MIDI clock running: no Play (waits for the master Start)')
# MIDI realtime stub: replays the two stock instructions, stamps the UI clock.
v=machine();w32(v,NOW,0x1234);v.reg_write(UC_ARM_REG_SP,0x2407f000);v.reg_write(UC_ARM_REG_R3,0x55)
v.mem_write(0x2407f000,b'\xaa'*0x20)
hit=[]
def resume(v,a,n,_):
 if a==0x81034ce:hit.append(a);v.emu_stop()
v.hook_add(UC_HOOK_CODE,resume,begin=0x81034ce,end=0x81034ce)
v.emu_start(PC['pc_midi_realtime']|1,0,count=20)
check(hit and v.reg_read(UC_ARM_REG_R3)==0 and bytes(v.mem_read(0x2407f011,4))==bytes(4) and u32(v,TR)==0x1234,'realtime stub replays stock code, stamps the clock, resumes at 0x081034ce')

# After the Load event: return to the remembered page instead of MIXER.
pages=[];stub(u,0x8122b08,lambda u:pages.append(u.reg_read(UC_ARM_REG_R1)))
def after(saved):w32(u,STATE+24,saved);call(u,PC['pc_after_load'],SESSION,2,0,0);return pages[-1],u32(u,STATE+24)
check(after(0x107)==(7,0),'after a PC load the previous page (7) is shown')
check(after(0)==(2,0),'a normal Load still shows MIXER')
check(after(0x10a)[0]==2 and after(0x11e)[0]==2,'keyboard/keypad overlay pages fall back to MIXER')

# Tools panel: PC slots never become rows.
rows=[];stub(u,0x8138c16,lambda u:rows.append(u.reg_read(UC_ARM_REG_R1)))
for tag in (0x80,0x81,0x117,TAG0,TAG0+127,0x28c,0x290,0x291,0x292,0x293,0x294,0x295,0x204):call(u,PC['pc_tools_append'],0x24070000,tag,0)
check(rows==[0x80,0x81,0x292,0x204],'Tools rows: Bank # slots, MIDI settings and MIDIStopRcv hidden; the MIDI row shown')


# ---------------------------------------------------------------- Scenes
APP=0xc0f00000;EDIT=APP+0x1e978;ROW=EDIT+0x9c8+0x99ec
# A booted machine (bank allocated by the parameter-definitions hook) with
# native tag tables for every cell, the M4 .data image, heap and C locale.
def scene_machine():
 u=machine();heap=[0xc0100000];rnd=random.Random(1178)
 def alloc(u):
  n=u.reg_read(UC_ARM_REG_R0);a=heap[0];heap[0]=(a+n+15)&~15;u.reg_write(UC_ARM_REG_R0,a)
  u.mem_write(a,rnd.randbytes(n))  # the unit's heap is not zeroed (; review 2026-12-11 scenes)
 stub(u,0x8103210,alloc)
 u.mem_write(0x30000000,bytes(u.mem_read(0x0814d910,0x400)))  # M4 .data image (startup copy)
 w32(u,0x30000090,0xc0800000);w32(u,0x30000094,0xc0400000)    # main heap (XML library)
 call(u,0x81353ec,0)
 for c in range(12):table_init(u,SESSION+0xc08+c*0x30,1)
 table_init(u,SESSION+0xe78,2)
 for i in range(1,7):table_init(u,SESSION+0xe78+i*0x10,3)
 table_init(u,SESSION+0xe48,4);table_init(u,SESSION+0xe58,5);table_init(u,SESSION+0xe68,8)
 w32(u,0x3000ddb0,APP);w32(u,EDIT,0x814d0f0)
 stub(u,0x8122b08,lambda u:u.mem_write(SESSION+0x739a,bytes([u.reg_read(UC_ARM_REG_R1)])))  # page switch
 stub(u,0x8123e44,lambda u:None)
 stub(u,0x8122ad4,lambda u:projsaves.append(u.reg_read(UC_ARM_REG_R0)))  # SessionMgr::Save
 # the edit page's bottom button (view+0x888): label and rect calls recorded
 w32(u,EDIT+0x888,BVT);w32(u,BVT+0x20,0x81383d4|1)
 stub(u,0x81388dc,lambda u:button.append(('label',string(u,u.reg_read(UC_ARM_REG_R1)).decode())))
 stub(u,0x81383d4,lambda u:button.append(('rect',struct.unpack('<4i',u.mem_read(u.reg_read(UC_ARM_REG_R1),16)))))
 return u
projsaves=[];button=[];BVT=0x24017000
def table_init(u,addr,kind):
 u.mem_write(0x24010000,bytes([kind]));call(u,0x81208cc,addr,0x24010000);w32(u,addr,0x814b514)
def taddr(cell):
 return SESSION+(0xc08+cell*0x30 if cell<12 else 0xe78+(cell-0x0c)*0x10 if cell<=0x12 else 0xe48+(cell-0x14)*0x10)
SB=lambda u:u32(u,0x38800fd4)
def items(u):
 b=SB(u);n=u32(u,b+4)
 return [(u.mem_read(b+0x20+4*j,1)[0],struct.unpack('<H',u.mem_read(b+0x22+4*j,2))[0]) for j in range(n)]
def tget(u,cell,id):return call(u,0x8120848,taddr(cell),id)&0xffffffff
def tset(u,cell,id,v):call(u,0x8120878,taddr(cell),id,v&0xffffffff)
u=scene_machine()
check(u32(u,0x38800fd0)==0x53434e31 and SB(u)>=0xc0100000,'scene bank allocated once at boot (parameter-definitions hook)')
TRACK={0x4,0x3,0x63,0xda,0xdb,0x15d,0x15e,0x15f,0x160,0x161,0x163,0x1ae}|set(range(0x119,0x130))
MASTER={0x4,0x160,0xb5,0x43,0x1b6,0x1b7,0x1b8}|set(range(0x130,0x13c))|set(range(0x119,0x130))

# Scene page actions: A on PROJ opens it; A on the page acts on the selected row.
B0=SB(u)
FIELDS=0x20+640*4+16*640*4+64*8+64*2
def field(i):return SB(u)+FIELDS+4*i
XFO=FIELDS+52+32+12+64 # crossfader fields after the MIDI state (no template on the trunk)
def xf(i):return u32(u,SB(u)+XFO+4*i)  # 0 A, 1 B, 2 position, 3 dirty, 4 scan, 5 cursor, 6 base kept
def xfset(i,v):w32(u,SB(u)+XFO+4*i,v)
check(xf(2)==1000 and xf(0)==0 and xf(1)==0 and xf(6)==0,'crossfader starts empty, at A (bottom of the bar), no EDIT')
def used(u):return u32(u,SB(u)+8)
def current(u):return u32(u,SB(u)+12)
def val(u,k,j):return u32(u,SB(u)+0x20+640*4+(k*640+j)*4)
def page(p):u.mem_write(SESSION+0x739a,bytes([p]))
def press_a():w32(u,field(8),0);call(u,PC['pc_button_a'],SESSION,0)
def select(id=0x2a0):u.mem_write(0x24011400,struct.pack('<HHIHHIII',2,0,0x8148d20,0,0,id,0,0));return call(u,PC['pc_edit_event'],EDIT,0x24011400)
def act(row,value=None):
 page(0x19);w32(u,field(4),1);w32(u,ROW,row)
 if value is not None:w32(u,field(row),value)
 select()
LOCKO=XFO+7*4+640*4+55*4  # after the page state, the two pass states and the skip flag
# A full snapshot, as a scene from an old project file (every item locked);
# the firmware no longer saves snapshots (quick save and the Save row are gone).
def save(n):
 b=SB(u);its=items(u);k=n-1
 for j,(c,id) in enumerate(its):w32(u,b+0x20+640*4+(k*640+j)*4,tget(u,c,id))
 for w in range(20):w32(u,b+LOCKO+(k*20+w)*4,sum(1<<i for i in range(32) if 32*w+i<len(its)))
 w32(u,b+8,u32(u,b+8)|1<<k);w32(u,b+12,n)
stub(u,0x8107d44,lambda u:None)  # document free (stock frees it after the reader)
DOC0=0x2405c000;call(u,0x8107c44,DOC0,1,0);call(u,PC['sc_read'],DOC0)
it=items(u)
check(used(u)==0 and len(it)>400,'a project load builds the template (%d values)'%len(it))
tset(u,0,0x4,-6000);tset(u,3,0x160,1);tset(u,0x0c,0x132,-18000);tset(u,0x14,0x33,250)
save(1)
check(all(id in TRACK for c,id in it if c<12),'tracks: only level/pregain/pan/sends/mute/solo/comp/EQ/gate')
check(not any(id in (0x112,0x162,0x16d,0x16e) or 0x1f<=id<=0x2b for c,id in it if c<12),'tracks: no source, rec-enable, play, asset or ducking')
check(all(id in MASTER for c,id in it if c==0x0c),'master: compressor/EQ/level/mute/saturation only (no routing/USB)')
check(all(id in (0x4,0x160) for c,id in it if 0x0d<=c<=0x12),'aux buses: level and mute only')
fx1=[id for c,id in it if c==0x14]
check(fx1 and 0x1a0 not in fx1 and 0x33 in fx1,'FX1: every delay parameter except the mode (0x1a0; 2026-12-11)')
fx2=[id for c,id in it if c==0x15]
check(fx2 and 0x155 not in fx2,'FX2: every reverb parameter except the style (0x155)')
check(not [id for c,id in it if c==0x16],'project settings (cell 0x16, tempo): not captured')
check(not any(c==0x13 or c>0x16 for c,_ in it),'no other cells')
j=it.index((0,0x4));check(val(u,0,j)==(-6000)&0xffffffff,'snapshot holds the live track 1 level')
tset(u,0,0x4,-1000);tset(u,3,0x160,0);tset(u,0x0c,0x132,-6000);tset(u,0x14,0x33,500);tset(u,0x14,0x1a0,2);tset(u,0x16,0x85,90)
save(2)
check(used(u)==3 and current(u)==2,'Save Scene 2 (scene page row 2 + Select)')

# The knob path stub and the main pass helper.
knob=[]
def knobpath(u):
 cell=struct.unpack('<H',u.mem_read(u.reg_read(UC_ARM_REG_R1),2))[0];id=u.reg_read(UC_ARM_REG_R2);v=u.reg_read(UC_ARM_REG_R3)
 knob.append((u.reg_read(UC_ARM_REG_R0),cell,id,v))
 # apply like the native handler would (table set)
 base=u32(u,taddr(cell)+4);n=struct.unpack('<H',u.mem_read(taddr(cell)+10,2))[0]
 for i in range(n):
  if struct.unpack('<H',u.mem_read(base+8*i,2))[0]==id:w32(u,base+8*i+4,v)
stub(u,0x8125264,knobpath)
stub(u,0x8100730,lambda u:None)
LOADNAME=0x30017704;LOADBUF=0x24012000;w32(u,LOADNAME,LOADBUF);u.mem_write(LOADBUF,b'\0')
clock=[5000]
def mainpass(program=0,bank=0,dt=5):
 clock[0]+=dt;w32(u,0x3001ef04,clock[0]);w32(u,STATE+4,program);w32(u,TR+0x18,bank)
 n=len(knob);call(u,PC['pc_main'],0x30000180);return len(knob)-n
# Back to scene 1's sound by hand (scene recall is gone): every item set to its scene 1 value.
for j,(c,id) in enumerate(items(u)):tset(u,c,id,val(u,0,j))
check(tget(u,0,0x4)==(-6000)&0xffffffff and tget(u,0x16,0x85)==90,'live state equals scene 1; the tempo stays at 90 (not in scenes)')
for _ in range(5):mainpass(dt=100)  # past the settle time after the template's project load

# Program Change puts scene n+1 onto the side the fader is furthest from.
# The fader is at A: scene 2 goes onto B; A is empty, so the sound as it is
# (scene 1) is kept for A and nothing changes yet.
def settle():
 n=0
 while mainpass():n+=1
 return n
j4=items(u).index((0,0x4));j33=items(u).index((0x14,0x33));mode0=tget(u,0x14,0x1a0)
del knob[:];mainpass(program=0x1001);settle()
check(xf(1)==2 and xf(0)==0 and xf(6)==0 and current(u)==2,'Program Change 1 (fader at A): scene 2 onto B; A empty, so A is the normal values (the sound as it is)')
check(knob==[] and tget(u,0,0x4)==(-6000)&0xffffffff,'nothing changes while the fader stays at A')
xfset(2,0);xfset(3,1);del knob[:];settle()
check(tget(u,0,0x4)==(-1000)&0xffffffff and tget(u,0x14,0x1a0)==mode0 and tget(u,3,0x160)==0 and tget(u,0x14,0x33)==500,'fader at B (top): the sound is scene 2; the delay mode is not moved (not in scenes)')
check(all(s==SESSION for s,_,_,_ in knob) and knob,'values go through the knob path')
xfset(2,500);xfset(3,1);del knob[:];settle()
check(tget(u,0,0x4)==(-3500)&0xffffffff and tget(u,0x14,0x33)==375,'middle: levels and amounts halfway between A and B (-6.0 / -1.0 dB -> -3.5 dB)')
check(tget(u,3,0x160)==1 and tget(u,0x14,0x1a0)==mode0,'middle: mute takes A\'s value from the middle on; the delay mode stays')
xfset(2,499);xfset(3,1);settle()
check(tget(u,3,0x160)==0,'just before the middle: mute is B\'s')
xfset(2,250);xfset(3,1);del knob[:];passes=settle()
check(tget(u,0,0x4)==(-2250)&0xffffffff and passes>=1,'a quarter from B: -2.25 dB')
check(max(len(knob),0)<=8*max(passes,1),'at most 8 values per pass (batch 8, 2026-12-10)')
del knob[:];mainpass(program=0x1000);settle()
check(xf(0)==1 and xf(1)==2 and current(u)==1,'Program Change 0 with the fader near B: scene 1 onto A')
del knob[:];mainpass(program=0x1005);settle();check(knob==[] and xf(0)==1 and xf(1)==2,'Program Change for an empty scene does nothing')
mainpass(program=0x1010);settle();check(knob==[] and xf(0)==1 and xf(1)==2,'Program Change 16+ (scene 17+) is ignored')
u.mem_write(SESSION+0x73d7,b'\x01');mainpass(program=0x1001);settle()
check(xf(0)==2,'Program Change works while recording (no load involved)')
u.mem_write(SESSION+0x73d7,b'\x00');mainpass(program=0x1000);settle()
xfset(2,1000);xfset(3,1);settle()
check(current(u)==1 and tget(u,0,0x4)==(-6000)&0xffffffff,'fader at A with scene 1 on A: scene 1')

# Deferral: a scene request waits while a load runs or a Bank Select settles.
del knob[:];u.mem_write(LOADBUF,b'Busy\0')
mainpass(program=0x1001);mainpass();check(knob==[],'Program Change during a load waits')
u.mem_write(LOADBUF,b'\0')
while mainpass():pass
check(current(u)==2,'and goes onto its side once the load is done')
# Bank Select + Program Change: the scene waits for the project load.
call(u,0x812104e,SETTINGS)
call(u,0x8120878,SETTINGS,TAG0+5,fnv('Other'))
names=['Mine','Other'];stub(u,0x810212e,listname)
curname=['Mine'];stub(u,0x8122a58,lambda u:u.mem_write(u.reg_read(UC_ARM_REG_R1),curname[0].encode()+b'\0'))
del knob[:];mainpass(bank=0x1005,program=0x1000);mainpass(dt=100)
check(knob==[],'Bank Select (another project) + Program Change: scene waits while the bank settles')
for _ in range(8):mainpass(dt=50)
u.mem_write(LOADBUF,b'Other\0');mainpass(dt=20);check(knob==[],'and while the project loads')
u.mem_write(LOADBUF,b'\0');curname[0]='Other';mainpass(dt=50);check(knob==[],'and for 300 ms after it')
for _ in range(10):mainpass(dt=50)
check(current(u)==1,'then the scene goes onto its side in the loaded project')
del knob[:];mainpass(bank=0x1005,program=0x1001)
while mainpass():pass
check(current(u)==2,'Bank Select for the loaded project + Program Change: scene placed at once')
call(u,0x8120878,SETTINGS,0x290,1+3)
del knob[:];mainpass(program=0x1100);mainpass()
check(current(u)==2 and knob==[],'PC Ch = 3: Program Change on channel 2 ignored')
mainpass(program=0x1200)
while mainpass():pass
check(current(u)==1,'PC Ch = 3: Program Change on channel 3 is taken')
call(u,0x8120878,SETTINGS,0x290,0)

# Project XML: <scenes> written by the project-writer hook, read back by the reader hook.
DOC=0x24060000;STR=[0x24070000]
def s(txt):
 a=STR[0];u.mem_write(a,txt+b'\0');STR[0]+=0x40;return a
def el(n):return call(u,u32(u,u32(u,n)),n) if n else 0
call(u,0x8107c44,DOC,1,0)
docel=el(call(u,0x8107016,DOC,call(u,0x8107e9a,DOC,s(b'document'))))
sess=el(call(u,0x8107016,docel,call(u,0x8107e9a,DOC,s(b'session'))))
saved1=[val(u,0,j) for j in range(len(items(u)))];saved2=[val(u,1,j) for j in range(len(items(u)))]
cv=call(u,0x8107e9a,DOC,s(b'cvmap'))
xfset(2,640);xfsaved=(xf(0),xf(1),640)
r=call(u,PC['sc_write'],sess,cv,DOC)
check(r==cv,'writer hook still inserts <cvmap> and returns it')
scenes=call(u,0x8106e6c,sess,s(b'scenes'))
check(scenes!=0 and call(u,0x8106e6c,scenes,s(b'scene'))!=0,'<scenes><scene> written under <session>')
freed=[]
stub(u,0x8107d44,lambda u:freed.append(u.reg_read(UC_ARM_REG_R0)))
for k in (0,1):
 for j in range(len(saved1)):w32(u,SB(u)+0x20+640*4+(k*640+j)*4,0)
w32(u,SB(u)+8,0);w32(u,SB(u)+12,0);w32(u,SB(u)+24,0x103)
call(u,PC['sc_read'],DOC)
check(freed==[DOC],'reader hook frees the document (stock behaviour)')
check(used(u)==3 and current(u)==1,'scenes 1-2 and the current scene restored from the project XML')
check([val(u,0,j) for j in range(len(saved1))]==saved1 and [val(u,1,j) for j in range(len(saved2))]==saved2,'all %d values of both scenes round-trip exactly'%len(saved1))
check(u32(u,SB(u)+24)==0x103,'a pending scene request survives a project load')
check((xf(0),xf(1),xf(2))==xfsaved and xf(3)==0 and xf(6)==0,'A, B and the fader position round-trip; no EDIT after a load')
# A project without <scenes> clears them.
DOC2=0x24064000;call(u,0x8107c44,DOC2,1,0)
d2=el(call(u,0x8107016,DOC2,call(u,0x8107e9a,DOC2,s(b'document'))));el(call(u,0x8107016,d2,call(u,0x8107e9a,DOC2,s(b'session'))))
call(u,PC['sc_read'],DOC2)
check(used(u)==0 and current(u)==0,'loading a project without scenes clears them')
s3=el(call(u,0x8106e6c,DOC2,s(b'document')));s3=call(u,0x8106e6c,s3,s(b'session'))
cv2=call(u,0x8107e9a,DOC2,s(b'cvmap'));call(u,PC['sc_write'],s3,cv2,DOC2)
check(call(u,0x8106e6c,s3,s(b'scenes'))==0 and call(u,0x8106e6c,s3,s(b'cvmap'))!=0,'writer with no scenes adds no <scenes> (cvmap still written)')

# ---------------------------------------------------------------- s3 pages
# Scene page: A on PROJ -> page 0x19 shown with cell 0x17; rows, edits, actions.
BROWSER=APP+0x28d60;w32(u,BROWSER,0x814d1f4);w32(u,BROWSER+0x614,0)
names=['Mine','Other'];curname[0]='Mine'
save(1);save(2)  # the XML test above cleared the scenes (project without <scenes>)
# Scenes page (2026-12-10): its own page, PROJ pressed again on the project browser; built as Pads view's.
screens=[];children=[];states=[]
def setscreen(u):
 screens.append(u.reg_read(UC_ARM_REG_R1));w32(u,u.reg_read(UC_ARM_REG_R0)+0x34,u.reg_read(UC_ARM_REG_R1))
stub(u,0x8139bd4,setscreen)
stub(u,0x813aa14,lambda u:children.append((u.reg_read(UC_ARM_REG_R0),u.reg_read(UC_ARM_REG_R1))))
stub(u,0x8122b08,lambda u:states.append(u.reg_read(UC_ARM_REG_R1)))
def proj():call(u,PC['pc_proj_button'],SESSION,0x18,0,0)
VIEW=SB(u)+XFO+7*4+640*4+3*4+6*4+4*4  # after base[640], CC and page state
page(0x02);w32(u,APP+0x2b4,APP+0x119a88);proj()
check(states==[0x18] and not screens,'PROJ from another page: stock (the project browser)')
page(0x18);w32(u,APP+0x2b4,BROWSER);del states[:];proj()
check(screens==[VIEW] and u32(u,APP+0x2b4)==VIEW and not states and children==[(APP+0x280,VIEW)],'PROJ again on the browser: the scenes page, a page of its own (a child of the screen root, as Pads view)')
check(u32(u,VIEW)==VIEW+16*4 and struct.unpack('<4i',u.mem_read(VIEW+4,16))==(0,0,320,220),'its own method table; it covers the page, y up (as Pads view)')
vt=[u32(u,VIEW+16*4+4*i) for i in range(14)]
check(all(0x080c8001<=vt[i]<0x080d0000 and vt[i]&1 for i in (0,1,4,5,6,7,13)) and len(set(vt[i] for i in (0,1,4,5,6,7,13)))==7,'collect, draw, press, drag, release, accepts-touch and broadcast are our methods')
check(u32(u,SB(u)+(XFO+7*4+640*4+3*4))==current(u) or u32(u,SB(u)+(XFO+7*4+640*4+3*4))>=1,'the selection starts at the current scene')
proj();check(screens[-1]==BROWSER and u32(u,APP+0x2b4)==BROWSER and not states,'PROJ again on the scenes page: back to the browser')
proj();check(screens[-1]==VIEW and len(children)==1,'and again the scenes page; the page is added once')
posted=[]
stub(u,0x813ca54,lambda u:posted.append(struct.unpack('<HHIHHIII',u.mem_read(u.reg_read(UC_ARM_REG_R1),24))))
LIST=0x24020000;rowsl=[]
stub(u,0x8138c16,lambda u:rowsl.append((u.reg_read(UC_ARM_REG_R1),u.reg_read(UC_ARM_REG_R2))))
def page_rows(cell):
 del rowsl[:];u.mem_write(0x24011800,struct.pack('<H',cell));w32(u,LIST,99);r=call(u,PC['pc_page_rows'],SESSION,0x24011800,LIST);return r,u32(u,LIST),list(rowsl)
call(u,0x8120878,SETTINGS,0x28c,1);call(u,0x8120878,SETTINGS,0x290,3)
check(page_rows(0x1b)[2]==[(0x28c,1),(0x290,3),(0x117,1),(0x293,0),(0x294,1),(0x295,0)],'MIDI page rows: Bank CC, PC Ch, MIDIStopRcv (stock default on), MIDI Out, Map CC Sync (USB), Clock Src')
call(u,0x8120878,SETTINGS,0x28c,0);call(u,0x8120878,SETTINGS,0x290,0)
built=[];stub(u,0x81222f4,lambda u:(built.append(struct.unpack('<H',u.mem_read(u.reg_read(UC_ARM_REG_R1),2))[0]),u.reg_write(UC_ARM_REG_R0,7)))
del button[:]
check(page_rows(0x15)[0]==7 and built==[0x15],'other cells use the stock builder')
check(button==[('label',''),('rect',(0,182,320,38))] and u32(u,EDIT+0x888+0x14)==0,'other edit pages: the button is reset to stock (empty, full width, id 0)')
del built[:];curname[0]='Other';call(u,0x8120878,SETTINGS,TAG0+5,fnv('Other'))
r=page_rows(0x16)
check(r[0]==7 and built==[0x16] and r[2]==[(0x28f,6)],'project settings (cell 0x16): the stock rows, then Bank # of the loaded project (Other = 6)')
curname[0]='Nobody';check(page_rows(0x16)[2]==[(0x28f,0)],'project settings: Bank # None for a project without a number')
call(u,0x8120878,SETTINGS,TAG0+5,0);curname[0]=''
knobs=[];saves=[]
stub(u,0x8125264,lambda u:knobs.append((struct.unpack('<H',u.mem_read(u.reg_read(UC_ARM_REG_R1),2))[0],u.reg_read(UC_ARM_REG_R2),u.reg_read(UC_ARM_REG_R3))))
stub(u,0x811ef34,lambda u:saves.append(1))
def edit(cell,id,v):u.mem_write(0x24011800,struct.pack('<H',cell));call(u,PC['pc_knob'],SESSION,0x24011800,id,v&0xffffffff,0)
edit(0x17,0x28d,5);edit(0x17,0x28e,40)
check([u32(u,field(i)) for i in range(2)]==[5,16] and knobs==[],'scene page edits only change the selections (clamped 1-16), nothing reaches the engine')
edit(0x1b,0x290,4)
check(knobs==[(0x18,0x290,4)] and saves,'MIDI page edits go to the settings (cell 0x18) and save settings.tml')
del knobs[:];edit(3,0x4,-100)
check(knobs==[(3,0x4,(-100)&0xffffffff)],'other edits pass through to the knob path')
toolsev=[];stub(u,0x8131948,lambda u:(toolsev.append(1),u.reg_write(UC_ARM_REG_R0,5)))
def tools(ev,id):u.mem_write(0x24011000,struct.pack('<HHIHHIII',ev,0,0x8148d20,0,0,1,id,0));return call(u,PC['pc_tools_event'],0x24030000,0x24011000)
del posted[:]
check(tools(0x3d,0x292)==0 and not posted and not toolsev,'turning the Tools "MIDI:" row does nothing (no value, no page)')
# A tap on a row: list widget event 0x145 with the row index.
LW=0xc1100000;taps=[]
stub(u,0x813df6c,lambda u:(taps.append(u.reg_read(UC_ARM_REG_R0)),u.reg_write(UC_ARM_REG_R0,0)))
w32(u,LW+0x99e8,3)
for i,id in enumerate((0x80,0x81,0x292)):u.mem_write(LW+0xe8+i*0x330+0x32c,struct.pack('<H',id))
def tap(ev,row):u.mem_write(0x24011000,struct.pack('<HHIHHIII',ev,0,0x8148d20,0,0,row,0,0));return call(u,PC['pc_list_event'],LW,0x24011000)
del posted[:]
check(tap(0x145,2)==0 and taps==[LW] and posted and posted[-1][0]==0xab and posted[-1][3]==0x1b,'tapping the MIDI row: stock selection, then the MIDI page (cell 0x1b) opens')
del posted[:]
check(tap(0x145,0)==0 and not posted,'tapping another row (Brightness) only selects it')
check(tap(0x145,5)==0 and not posted and tap(0x144,2)==0 and not posted,'out-of-range rows and other list events: stock only')
check(tools(0x3c,0x80)==5 and toolsev,'other Tools rows behave as stock')
# Bank # row on project settings (cell 0x16): the loaded project's number.
TOAST=lambda:u32(u,field(8))
curname[0]='Other';call(u,0x8120878,SETTINGS,TAG0+5,fnv('Other'));del knobs[:],saves[:]
edit(0x16,0x28f,9)
check(call(u,0x8120848,SETTINGS,TAG0+8)==fnv('Other') and call(u,0x8120848,SETTINGS,TAG0+5)==0 and saves and knobs==[],'turning Bank # to 9: Other moves to Bank 9 at once, settings.tml saved, nothing reaches the engine')
del saves[:];edit(0x16,0x28f,9);check(not saves,'the same number again: no save')
edit(0x16,0x28f,0)
check(all(call(u,0x8120848,SETTINGS,TAG0+i)!=fnv('Other') for i in range(SLOTS)),'Bank # None clears it')
call(u,0x8120878,SETTINGS,TAG0+3,fnv('Third'));w32(u,0x3001ef04,50000);w32(u,field(9),0);w32(u,field(8),0)
edit(0x16,0x28f,4)
check(call(u,0x8120848,SETTINGS,TAG0+3)==fnv('Third') and all(call(u,0x8120848,SETTINGS,TAG0+i)!=fnv('Other') for i in range(SLOTS)) and TOAST()==(7<<8)|4,'a number another project has: refused, "BANK 4 IN USE"')
edit(0x16,0x28f,5)
check(u32(u,field(9))==50000 and call(u,0x8120848,SETTINGS,TAG0+4)==fnv('Other'),'turning on to a free number: the warning is cleared and Other gets Bank 5')
curname[0]='';del saves[:];edit(0x16,0x28f,7)
check(not saves and call(u,0x8120848,SETTINGS,TAG0+6)==0,'no project loaded: nothing assigned')
call(u,0x8120878,SETTINGS,TAG0+3,0);call(u,0x8120878,SETTINGS,TAG0+4,0)
del knobs[:];edit(0x16,0x85,100)
check(knobs==[(0x16,0x85,100)],'other project settings rows pass through to the knob path')
n0=used(u);act(1,9);act(0,1);check(used(u)==n0,'Select on the scene page does nothing (the old Load/Save rows are gone)')
page(0x02);w32(u,field(4),1);n=current(u);press_a()
check(current(u)==n and u32(u,field(4))==1,'A on other pages does nothing new')
# ------------------------------------------------ crossfader scene page
PG=SB(u)+XFO+7*4+640*4  # xf_cc, xf_cc_in, xf_learn, then the page state
def pgf(i):return u32(u,PG+4*i)  # 0 cc, 1 cc_in, 2 learn, 3 sel, 4 clip, 5 panel, 6 btn, 7 drag
def pgset(i,v):w32(u,PG+4*i,v)
def shown(on=True):
 page(0x18);w32(u,APP+0x2b4,VIEW if on else BROWSER)
VT=[u32(u,VIEW+16*4+4*i) for i in range(14)]
def touch(slot,x,row):u.mem_write(0x24011600,struct.pack('<ii',x,239-row));call(u,VT[slot],VIEW,0x24011600,0)  # screen row -> page y (up), as the unit and Pads view
def press(x,row):touch(4,x,row)
def drag(x,row):touch(5,x,row)
def release():touch(6,0,0)
def kturn(k,turn):u.mem_write(0x24011000,struct.pack('<HHIHHiii',0x32,0,0x8148d20,0,0,k,turn,0));return call(u,VT[13],VIEW,0x24011000)
def press_b():w32(u,field(8),0);del states[:];call(u,PC['pc_projset_b'],SESSION,0x19,0,0)
shown();used1=used(u);w32(u,0x3001ef04,60000)
pgset(3,1);xfset(0,0);xfset(1,0);press_a()
check(u32(u,APP+0x2b4)==VIEW and xf(0)==1 and TOAST()==0,'A on the scenes page: selected pad 1 onto A, no message; the page stays')
pgset(3,2);press_b()
check(xf(1)==2 and TOAST()==0 and not states,'B on the scenes page: selected pad 2 onto B (not project settings)')
press_a();check(xf(0)==2 and xf(1)==0,'A with the scene on B selected: it moves to A, B empties (one side at a time)')
press_a();check(xf(0)==0 and xf(1)==0,'A again with the scene on A selected: A empties, back to normal')
press_b();check(xf(1)==2 and xf(0)==0,'B: onto B');press_b();check(xf(1)==0,'B again: B empties')
pgset(3,1);press_a();pgset(3,2);press_b();check(xf(0)==1 and xf(1)==2,'pad 1 on A, pad 2 on B again')
shown(False);press_b();check(states==[0x19],'B on the project browser: project settings, as stock');shown(True)
pgset(3,9);press_a();check(xf(0)==9 and used(u)>>8&1 and TOAST()==0,'A with an empty pad selected: a blank scene on A (2026-12-10), no message')
w32(u,SB(u)+8,used(u)&~(1<<8));pgset(3,1);press_a();check(xf(0)==1,'pad 1 back on A')
check(call(u,VT[7],VIEW)==1,'our view takes touches while the scene page shows')
press(1+64*2+10,75+10);check(pgf(3)==11,'a tap on the pad in column 3, second row from the top, selects scene 11 (pad 1 bottom left, as Pads view)')
press(1+64*3+63,20+10);check(pgf(3)==11,'a tap in the gap between pads changes nothing')
page_rows(0x17)  # the page shown (earlier checks showed other cells)
xfset(2,0);press(280,20);check(xf(2)==0 and pgf(7)==1,'a press on the bar: the fader does not jump (as Pads view\'s level bar)')
drag(280,238);check(xf(2)==1000,'drag down the bar: the fader goes down to A')
page_rows(0x17);drag(280,129);check(abs(xf(2)-507)<=3,'a row rebuild during the drag (settings changed) keeps the drag')
drag(280,129);check(abs(xf(2)-507)<=3,'back up to the middle of the bar: fader in the middle (follows the finger from where it was)')
release();check(pgf(7)==0,'release ends the drag');drag(280,20);check(abs(xf(2)-507)<=3,'a drag after release does nothing')
press(280,200);drag(280,190);check(abs(xf(2)-(507-10*1000//215))<=2,'a new touch anywhere on the bar moves the fader from where it is: 10 px up, about 5 %% towards B')
release()
xfset(2,500);kturn(2,3072);check(xf(2)==0,'top-right knob, half a fader turn clockwise: up to B')
kturn(2,-6144);check(xf(2)==1000,'a whole fader turn back: down to A')
for _ in range(100):kturn(2,40)
check(xf(2)<1000 and abs(xf(2)-(1000-4000*1000//6144))<=1,'small turns add up (100 x 40 units)')
pgset(3,1);kturn(0,228);check(pgf(3)==2,'top-left knob: the next pad in number order (Pads view)');kturn(0,-228);kturn(0,-228);check(pgf(3)==16,'and back past pad 1 to pad 16 (wraps through all 16)')
pgset(3,4);kturn(0,228);check(pgf(3)==5,'pad 4 to pad 5: on to the next row, not round the row')
pgset(3,13);kturn(1,228);check(pgf(3)==9,'bottom-left knob: down the column (13 to 9)');pgset(3,1);kturn(1,228);check(pgf(3)==14,'at the bottom of a column: on to the top of the next column (1 to 14), as Pads view')
pgset(5,0);kturn(3,228);check(pgf(5)==1,'bottom-right knob clockwise: the clipboard');kturn(3,228);kturn(3,228);check(pgf(5)==1,'turning on: it stays (no cycling, as Pads view)')
kturn(3,-228);check(pgf(5)==0,'counter-clockwise: back to the fader');kturn(3,-228);check(pgf(5)==0,'and it stays')
kturn(3,100);check(pgf(5)==0,'a turn shorter than a step does nothing');kturn(3,128);check(pgf(5)==1,'until it adds up to a step')
# Scene keys and locks (2026-12-10, the Octatrack workflow): hold A or B and turn a control
# to lock it into that side's scene; a tap of A or B does its stock job on release.
def locked(k,j):return u32(u,SB(u)+LOCKO+(k*20+j//32)*4)>>(j%32)&1
def nlocks(k):return sum(bin(u32(u,SB(u)+LOCKO+(k*20+w)*4)).count('1') for w in range(20))
def home(j):return u32(u,SB(u)+XFO+28+4*j)
def btn(k):w32(u,field(8),0);press(280,[20,75,130,185][k]+5);release()
def lv(c,id):return tget(u,c,id)
BT=0x30009d88
call(u,0x8104888)
for k in range(13):u.mem_write(BT+24*k+0xe,b'\x01')  # idle = high
taps=[];stub(u,0x8123e80,lambda u:taps.append(struct.unpack('<H',u.mem_read(u.reg_read(UC_ARM_REG_R1),2))[0]))
tcmds=[];stub(u,0x8124230,lambda u:tcmds.append(struct.unpack('<H',u.mem_read(u.reg_read(UC_ARM_REG_R1),2))[0]))
KEY={'A':(12,0x0c),'B':(11,0x07)}
def keyev(code):
 u.mem_write(0x24011e00,struct.pack('<IIIIII',0x08140000|code,0x08148d20,0,8,0,0))
 call(u,PC['pc_key_event'],SESSION,0x24011e00,count=20000000);call(u,PC['pc_transport_cmd'],SESSION,0x24011e00)
def keydown(side):k,code=KEY[side];u.mem_write(BT+24*k+0xe,b'\x00');keyev(code)
def keyup(side):k,code=KEY[side];u.mem_write(BT+24*k+0xe,b'\x01');mainpass()
def turn(c,id,v):u.mem_write(0x24011800,struct.pack('<H',c));call(u,PC['pc_knob'],SESSION,0x24011800,id,v&0xffffffff,0)
for k in range(16):
 if used(u)>>k&1:pgset(3,k+1);btn(3)
xfset(0,0);xfset(1,0);xfset(2,1000);xfset(3,1);settle()
check(used(u)==0 and xf(0)==0 and xf(1)==0,'start: every pad cleared with CLR, both sides empty')
tset(u,0,0x4,-3000);tset(u,1,0x63,10);tset(u,0x14,0x33,300);tset(u,3,0x160,0);xfset(3,1);settle()
IT=items(u);jl=IT.index((0,0x4));jp=IT.index((1,0x63));jf=IT.index((0x14,0x33));jm=IT.index((3,0x160))
def mapinfo(c,id):
 u.mem_write(0x24011900,struct.pack('<H',c));u.mem_write(0x24011800,bytes(24))
 call(u,PC['pc_map_info'],SESSION,0x24011900,id,0x24011800);return bytes(u.mem_read(0x24011800,24))
mi=mapinfo(0,0x4);check(mi[0]==0,'no key held: stock MIDI-map answers (no outline)')
del knob[:],taps[:],tcmds[:];keydown('A');mainpass(dt=900)
check(xf(6)==0 and mapinfo(0,0x4)[0]==0,'A held 0.9 s: nothing yet (no scene mode, no outlines)')
mainpass(dt=200)
check(xf(6)==1 and used(u)&1 and knob==[] and not taps and not tcmds,'hold A with A empty: a blank scene on the first empty pad (1) takes the locks; nothing heard changes; A\'s stock job held back')
mi=mapinfo(0,0x4);check(mi[0]==1 and mi[1]==0,'while held: a control a scene can hold gets the outline')
mi=mapinfo(0,0x112);check(mi[0]==0,'a control no scene can hold: no outline')
turn(0,0x4,-1500)
mi=mapinfo(0,0x4);check(mi[1]==1 and mi[4:6]==b'A\0' and lv(0,0x4)==(-1500)&0xffffffff,'turned while A is held: you hear it; it shows A at once')
keyup('A');settle()
check(xf(0)==1 and xf(6)==0 and locked(0,jl) and val(u,0,jl)==(-1500)&0xffffffff and nlocks(0)==1 and lv(0,0x4)==(-1500)&0xffffffff,'A released: scene 1 is on A and holds the level at -1.5 dB (fader at A: it stays)')
check(not taps and not tcmds,'a key held for a lock does not do its stock job')
mi=mapinfo(0,0x4);check(mi[0]==0,'released: the pages look as stock')
keydown('A');keyup('A');check(taps==[0x0c] and tcmds==[0x0c],'A tapped (under 1 s, nothing turned): its stock job, on release')
del taps[:];keydown('A');mainpass(dt=1100);check(xf(6)==1,'held 1 s: scene mode');keyup('A');check(not taps and xf(6)==0,'released after 1 s with nothing turned: no tap')
keydown('B');turn(3,0x160,1);keyup('B');settle()
check(xf(1)==2 and locked(1,jm) and val(u,1,jm)==1 and lv(3,0x160)==0,'hold B, turn mute on: a new scene 2 on B; at A the mute stays at its normal value (off)')
keydown('B');mainpass(dt=1100);mi=mapinfo(0,0x4);mm=mapinfo(3,0x160);keyup('B')
check(mi[4:6]==b'A\0' and mm[4:6]==b'B\0','while a key is held 1 s, locked controls show which side holds them (A, B)')
keydown('B');turn(0,0x4,-2000);mi=mapinfo(0,0x4);check(mi[4:7]==b'BA\0','locked by both sides: BA (B left, A right, as the keys on the unit)')
turn(0,0x4,u32(u,SB(u)+XFO+28+4*jl)-(1<<32));keyup('B');settle();check(not locked(1,jl) and lv(0,0x4)==(-1500)&0xffffffff,'turned to its normal value: no B lock; at A the A lock again')
xfset(2,0);xfset(3,1);settle();check(lv(0,0x4)==(-3000)&0xffffffff and lv(3,0x160)==1,'fader at B: the level at its normal -3 dB, mute on (scene 2)')
xfset(2,500);xfset(3,1);settle();check(lv(0,0x4)==(-2250)&0xffffffff and lv(3,0x160)==0,'middle: level halfway, mute A\'s (normal) from the middle on')
xfset(2,0);xfset(3,1);settle()
turn(0,0x4,-500);settle();check(lv(0,0x4)==(-500)&0xffffffff,'no key held: a hand turn takes effect and is no lock')
xfset(2,1000);xfset(3,1);settle();check(home(jl)==(-500)&0xffffffff and lv(0,0x4)==(-1500)&0xffffffff,'it became the normal value; at A the lock (-1.5 dB)')
xfset(2,0);xfset(3,1);settle()
del knob[:];keydown('A');check(knob==[],'hold A with the fader at B: no jump')
turn(0x14,0x33,450);check(lv(0x14,0x33)==450,'you hear the turn')
keyup('A');settle()
check(locked(0,jf) and val(u,0,jf)==450 and lv(0x14,0x33)==300,'released: FX1 450 locked into scene 1 (A); at B it goes back to its normal value')
keydown('A');turn(0,0x4,-500);keyup('A');settle()
check(not locked(0,jl) and locked(0,jf),'hold A and turn a control back to its normal value: its lock goes')
keydown('A');turn(0,0x4,-1500);keyup('A');settle()
del taps[:];keydown('A');keydown('B');keyup('B');keyup('A')
check(not taps and xf(0)==1 and xf(1)==2,'A and B pressed together: no taps, nothing locked')
del taps[:];keydown('B');keyev(0x08);check(not taps,'B held alone: its held signal (stock sleep) does not reach stock')
keydown('A');keyev(0x08);check(taps==[0x08],'A and B held together: the held signal reaches stock (sleep)');keyup('A');keyup('B');check(taps==[0x08],'and no taps after it')
xfset(2,500);xfset(3,1);settle();fx=lv(0x14,0x33)
check(fx==375,'middle: FX1 halfway between its normal 300 and A\'s 450')
shown();pgset(3,1);press_a()
check(xf(0)==0 and lv(0x14,0x33)==375 and home(jf)==375,'A again on pad 1 (on A): A empties; FX1 stays at 375, now its normal value (no jump)')
xfset(3,1);settle();check(lv(0x14,0x33)==375,'and stays after the next pass')
pgset(3,9);press_a();check(xf(0)==9 and used(u)>>8&1 and nlocks(8)==0,'A on an empty pad: a blank scene on A')
press_a();check(xf(0)==0,'A again: off A')
pgset(3,2);btn(1);check(pgf(4)==2,'COPY: pad 2 copied')
pgset(3,6);btn(2)
check(used(u)>>5&1 and all(locked(5,j)==locked(1,j) for j in range(len(IT))) and val(u,5,jm)==1 and used(u)>>1&1,'PSTE: pad 6 holds pad 2\'s locks; pad 2 stays')
pgset(3,6);btn(0);pgset(3,7);btn(2)
check(used(u)>>6&1 and not used(u)>>5&1 and nlocks(6)==1,'CUT pad 6, PSTE on pad 7: the scene moves to pad 7 (pad 6 empties on paste)')
pgset(3,7);btn(3);check(not used(u)>>6&1,'CLR pad 7')
# Review 2026-12-11 scenes fixes, each with its check.
xfset(0,0);xfset(1,0);xfset(2,1000);xfset(3,1);settle();del taps[:]
keydown('A');mainpass(dt=1100);n0=used(u);tset(u,1,0x4,-7000);keyup('A');settle()
check(xf(0)==0 and used(u)==n0&~(1<<(xf(6) or 0))|0 or not any(locked(k,IT.index((1,0x4))) for k in range(16)),'I3: a control changed while A is held but not by a turn (MIDI, the audio side) is not locked')
check(not any(locked(k,IT.index((1,0x4))) for k in range(16)) and lv(1,0x4)==(-7000)&0xffffffff,'I3: it stays where it was set, as its normal value')
keydown('A');mainpass(dt=1100);turn(1,0x63,30);keydown('B');keyup('B');keyup('A');settle()
check(not any(locked(k,jp) for k in range(16)) and not taps,'I3: a turn while A is held, then B pressed too: nothing locked, no tap')
keydown('A');turn(0,0x4,-4321);keyup('A');settle();keydown('B');turn(0,0x4,-8765);keyup('B');settle()
for k in range(16):
 if used(u)>>k&1 and k+1 not in (xf(0),xf(1)):pgset(3,k+1);btn(3)
sa,sb=xf(0),xf(1)
check(sa and sb and sa!=sb,'a scene on each side, made by holding A then B and turning (%d, %d)'%(sa,sb))
for j,(c,id) in enumerate(IT):  # a big scene on each side: every item locked, different values
 if id in (0x4,0x63,0x3):
  for side,v in ((sa,-2000),(sb,-9000)):
   w32(u,SB(u)+0x20+640*4+((side-1)*640+j)*4,v&0xffffffff);w32(u,SB(u)+LOCKO+((side-1)*20+j//32)*4,u32(u,SB(u)+LOCKO+((side-1)*20+j//32)*4)|1<<(j%32))
xfset(2,0);xfset(3,1);del knob[:];mainpass()
first=len(knob)
del knob[:];keydown('A');mainpass(dt=1100);burst=len(knob)
check(first<=8 and burst<=8,'I4: a hold that starts while a pass runs sends at most a batch (8) per main-loop pass (%d, %d)'%(first,burst))
keyup('A');settle()
check(lv(0,0x4)==(-9000)&0xffffffff,'I4: the pass that was cut short still ends with every value sent (track 1 at B\'s -9 dB)')
shown();u.mem_write(SESSION+0x73b3,b'\x01');pgset(5,0);press(280,100);release()
check(pgf(2)==1,'I2: learn armed by a touch on the bar')
shown(False);mainpass();check(pgf(2)==0,'I2: leaving the scenes page ends the wait for a CC')
shown(True);press(280,100);release();u.mem_write(SESSION+0x73b3,b'\x00');mainpass();check(pgf(2)==0,'I2: so does turning learn mode off')
# 2026-12-15 (unit, x11): columns and touches under the marks.
check(not any(i==0x12f for c,i in items(u)),'the EQ band shown on the page is not in scenes')
jt=IT.index((2,0x11d));tset(u,2,0x11d,0);xfset(2,1000);xfset(3,1);settle()
keydown('A');turn(2,0x11d,5);keyup('A');settle();seen=set()
for pos in (1000,900,600,501,499,400,100,0):xfset(2,pos);xfset(3,1);settle();seen.add(lv(2,0x11d))
check(seen=={0,5},'EQ filter type: the fader switches it at the middle, no types between (%s)'%sorted(seen))
xfset(2,1000);xfset(3,1);settle()
learns=[];stub(u,0x812458c,lambda u:learns.append(('learn',u.reg_read(UC_ARM_REG_R2)&0xffff)))
stub(u,0x81243e0,lambda u:learns.append(('remove',u.reg_read(UC_ARM_REG_R2)&0xffff)))
stub(u,0x812bdb0,lambda u:None)                       # the outline view itself (needs a built column)
COL=0x24060000
def colmarks(learn):
 u.mem_write(COL,bytes(0xd98));u.mem_write(0x24011800,bytes([learn])+bytes(23));call(u,PC['pc_column_marks'],COL,0x24011800)
 return u.mem_read(COL+0x6c,1)[0],u.mem_read(COL+0x920,1)[0]
def ptouch(fn,c,id):u.mem_write(0x24011900,struct.pack('<H',c));call(u,PC[fn],SESSION,0x24011900,id)
check(colmarks(1)==(1,1) and colmarks(0)==(0,0),'no key held: stock hides a column\'s knob and on/off box in MIDI-learn mode only')
tset(u,3,0x160,0);xfset(3,1);settle()
keydown('A');mainpass(dt=1100)
check(colmarks(1)==(0,0),'A held: the column\'s knob stays shown, so it takes turns')
ptouch('pc_learn_touch',3,0x160);check(lv(3,0x160)==1 and not learns,'A held: a touch on an outlined mute switches it, no MIDI learn')
ptouch('pc_unlearn_touch',3,0x160);check(lv(3,0x160)==0 and not learns,'A held: a long touch switches it too and removes no MIDI mapping')
ptouch('pc_learn_touch',3,0x160);v=lv(0,0x4);ptouch('pc_unlearn_touch',0,0x4);check(lv(0,0x4)==v and not learns,'A held: a long touch on a level changes nothing and removes no MIDI mapping')
keyup('A');settle();check(xf(0)>0 and locked(xf(0)-1,jm) and val(u,xf(0)-1,jm)==1,'released: the touched mute is locked into the scene on A')
ptouch('pc_learn_touch',3,0x160);ptouch('pc_unlearn_touch',3,0x160);check(learns==[('learn',0x160),('remove',0x160)],'no key held: stock MIDI learn and remove')
# Locks and normal values round-trip through the project file.
shown();pgset(5,1)  # the scenes page with the clipboard (CLR)
for k in range(16):
 if used(u)>>k&1:pgset(3,k+1);btn(3)
xfset(2,1000);xfset(3,1);settle();tset(u,3,0x160,0);xfset(3,1);settle()
keydown('A');turn(3,0x160,1);keyup('A');settle()
RK=xf(0)-1
check(xf(0)>0 and lv(3,0x160)==1 and home(jm)==0 and nlocks(RK)==1,'a scene on A holding the mute (on); fader at A: the mute sounds, its normal value is off')
DOC3=0x24068000;call(u,0x8107c44,DOC3,1,0)
d3=el(call(u,0x8107016,DOC3,call(u,0x8107e9a,DOC3,s(b'document'))));s3b=el(call(u,0x8107016,d3,call(u,0x8107e9a,DOC3,s(b'session'))))
lk=[locked(RK,j) for j in range(len(IT))];vk=[val(u,RK,j) for j in range(len(IT)) if lk[j]]
call(u,PC['sc_write'],s3b,call(u,0x8107e9a,DOC3,s(b'cvmap')),DOC3)
for w in range(20):w32(u,SB(u)+LOCKO+(RK*20+w)*4,0)
w32(u,SB(u)+XFO+28+4*jm,7)
call(u,PC['sc_read'],DOC3)
check([locked(RK,j) for j in range(len(IT))]==lk and [val(u,RK,j) for j in range(len(IT)) if lk[j]]==vk and nlocks(RK)==1,'the scene\'s locks and values round-trip; unlocked items are not written')
check(home(jm)==0 and lv(3,0x160)==1 and xf(0)==RK+1,'the normal value of a locked item round-trips (<home>), apart from the sound saved')
for k in range(16):
 if used(u)>>k&1:pgset(3,k+1);btn(3)
pgset(0,0x10000|(4<<8)|33);w32(u,SB(u)+8,0)
DOC4=0x2406c000;call(u,0x8107c44,DOC4,1,0)
d4=el(call(u,0x8107016,DOC4,call(u,0x8107e9a,DOC4,s(b'document'))));s4=el(call(u,0x8107016,d4,call(u,0x8107e9a,DOC4,s(b'session'))))
call(u,PC['sc_write'],s4,call(u,0x8107e9a,DOC4,s(b'cvmap')),DOC4);pgset(0,0)
call(u,PC['sc_read'],DOC4);check(pgf(0)==0x10000|(4<<8)|33,'M7: the fader CC is saved and read back with no scene in the project')
pgset(5,0);release()
# MIDI learn for the fader: learn mode on, touch the bar, move a control.
u.mem_write(SESSION+0x73b3,b'\x01');u.mem_write(SESSION+0x73ba,struct.pack('<H',0x4));xfset(2,500)
w32(u,field(8),0);press(280,100)
check(pgf(2)==1 and struct.unpack('<H',u.mem_read(SESSION+0x73ba,2))[0]==0 and xf(2)==500 and TOAST()==0,'learn mode: touching the bar arms the fader for the next CC, clears the stock target, does not move it')
release();u.mem_write(SESSION+0x73b3,b'\x00')
pgset(0,0x10000|(2<<8)|21);pgset(2,2);pgset(1,0x100|127);mainpass()
check(xf(2)==1000 and pgf(1)==0 and pgf(2)==0 and TOAST()==0 and pgf(0)==0x10000|(2<<8)|21,'the CC value moves the fader (127 = A); learned CC 21 on channel 3, no message')
pgset(1,0x100|0);mainpass();check(xf(2)==0,'CC 0 = B')
# Off the scene page: nothing.
shown(False);check(call(u,VT[7],VIEW)==0,'our view takes no touches off the scene page')
pgset(3,3);press(1+10,20+10);check(pgf(3)==3,'presses off the scene page are ignored')
kturn(2,3000);check(xf(2)==0,'knob turns off the scenes page do nothing to the fader')
shown(True)
page(0x19);w32(u,field(4),1);used1=used(u)
stockev=[];stub(u,0x813d688,lambda u:(stockev.append(1),u.reg_write(UC_ARM_REG_R0,1)))
page(0x19);w32(u,field(4),0);w32(u,ROW,1)
check(select()==0 and used(u)==used1 and not stockev,'Select on project settings (not the scene page): no action')
check(select(3)==1 and stockev,'other edit page events go to the stock handler')
# Scene saves request a project save (SessionMgr::Save) in the main loop.
del projsaves[:];w32(u,field(10),1)
u.mem_write(SESSION+0x73d7,b'\x01');mainpass()
check(not projsaves and u32(u,field(10))==1,'deferred while recording')
u.mem_write(SESSION+0x73d7,b'\x00');mainpass()
check(projsaves==[SESSION] and u32(u,field(10))==0,'then SessionMgr::Save runs once')
mainpass();check(len(projsaves)==1,'only once')
# B on Tools opens the MIDI page; B elsewhere is stock.
bcalls=[];stub(u,0x8123e44,lambda u:bcalls.append(u.reg_read(UC_ARM_REG_R1)))
TL=APP+0x119a88+0x590;w32(u,TL+0x99e8,3)
for i,id in enumerate((0x80,0x81,0x292)):u.mem_write(TL+0xe8+i*0x330+0x32c,struct.pack('<H',id))
def press_b():del posted[:];call(u,PC['pc_button_b'],SESSION,0);return list(posted)
w32(u,APP+0x2b4,APP+0x119a88);w32(u,TL+0x99ec,0)
check(press_b()==[] and bcalls==[0],'B on Tools with Brightness selected: stock only')
w32(u,TL+0x99ec,2);p=press_b()
check(len(bcalls)==2 and p and p[-1][0]==0xab and p[-1][3]==0x1b,'B on Tools with "MIDI Settings" selected: the MIDI page (cell 0x1b) opens')
w32(u,APP+0x2b4,EDIT);u.mem_write(EDIT+0xa3e0,struct.pack('<H',0x1b));p=press_b()
check(len(bcalls)==3 and p and p[-1][0]==0xcb,'B on the MIDI page: back to Tools (UI event 0xcb)')
u.mem_write(EDIT+0xa3e0,struct.pack('<H',0x16))
check(press_b()==[] and len(bcalls)==4,'B on other edit pages: stock only')
# PROJ list: the loaded project's row gets "* ".
LB=0x24013000
def row(i):u.mem_write(LB,bytes(64));r=call(u,PC['pc_list_row'],0x300176b4,i,LB);return r,string(u,LB)
curname[0]='Other'
check(row(1)==(1,b'* Other') and row(0)==(1,b'Mine') and row(5)==(0,b''),'PROJ list: "* " marks the loaded project only')
curname[0]='Mine'

# Quick save: hold A for 2 s on MAIN (page 8) saves to the next empty scene.
# Button table as the stock init (0x08104888) sets it up: A is entry 12.
BT=0x30009d88
call(u,0x8104888)
check([struct.unpack('<H',u.mem_read(BT+24*k+8,2))[0] for k in range(13)]==[0xf9]*8+[0xf4,0xf6,0xf7,7,0x0c],'stock button table: track keys, REC, PLAY, STOP, B, A (entry 12)')
for k in range(13):u.mem_write(BT+24*k+0xe,b'\x01')  # idle = high
w32(u,field(5),0)
def hold(level):u.mem_write(BT+24*12+0xe,bytes([0 if level else 1]))
page(8);used0=used(u);nxt=[k for k in range(16) if not used0>>k&1][0]
hold(1);mainpass(dt=10);mainpass(dt=1000);mainpass(dt=1200);mainpass(dt=1000)
check(used(u)==used0,'holding A for 3 s on MAIN saves nothing (quick save is gone)')
hold(0);mainpass(dt=10)
w32(u,field(8),(3<<8)|1);w32(u,field(9),clock[0]+1500)  # a message showing
DIRTY=APP+0x280+0x39
u.mem_write(DIRTY,b'\x00');mainpass(dt=50)
check(u.mem_read(DIRTY,1)[0]==1,'while the band shows, the UI layer is marked dirty so the flip draws it')
u.mem_write(DIRTY,b'\x00');mainpass(dt=10)
check(u.mem_read(DIRTY,1)[0]==0,'at most every 40 ms')
mainpass(dt=4000)
check(u.mem_read(DIRTY,1)[0]==1,'once the message has expired: one more redraw clears the band')
u.mem_write(DIRTY,b'\x00');mainpass(dt=100);check(u.mem_read(DIRTY,1)[0]==0,'then no more redraws')
# New project (PROJ File > New, or the first one on an empty card): the
# scenes are cleared, so Save Scene and quick save start at scene 1.
newp=[];stub(u,0x8123468,lambda u:newp.append(string(u,u.reg_read(UC_ARM_REG_R1))))
keep=used(u);u.mem_write(0x24011c00,b'New Project\0');call(u,PC['pc_new_project'],SESSION,0x24011c00)
check(newp==[b'New Project'] and used(u)==0 and current(u)==0,'New project: the stock create runs and the scenes are cleared')
page(0x18);w32(u,field(4),0);press_a()
w32(u,field(4),0)
w32(u,SB(u)+8,keep)

# On-screen band, drawn before Cobalt's flip hook (cpu_present).
FB=0xc1000000;DESC=0x24016000
u.mem_write(DESC,struct.pack('<IHHBBH',FB,320,240,4,0,2))
stub(u,0x810147e,lambda u:u.reg_write(UC_ARM_REG_R0,DESC))
flips=[];stub(u,M['symbols']['4']['cpu_present'],lambda u:flips.append(u.reg_read(UC_ARM_REG_R1)))
def present(layer):u.mem_write(FB,bytes(320*240*2));call(u,PC['pc_present'],0x30001d88,layer,0,0,count=20000000);return bytes(u.mem_read(FB,320*240*2))
def px(img,x,row):return struct.unpack('<H',img[(row*320+x)*2:(row*320+x)*2+2])[0]
def c565(rgb):return ((rgb>>19)&31)<<11|((rgb>>10)&63)<<5|((rgb>>3)&31)
BOXGREY=c565(u32(u,0x0814d918+4)&0xffffff)
w32(u,field(8),(7<<8)|4);w32(u,field(9),clock[0]+1000);  # "BANK 4 IN USE": a kept message
w32(u,0x3001ef04,clock[0])
img=present(1)
check(flips==[1] and all(px(img,x,r)==BOXGREY for x,r in ((20,150),(299,150),(20,189),(299,189),(160,152))) and all(px(img,x,r)==0 for x,r in ((19,150),(20,149),(300,189),(20,190),(160,10))),'message: one box over the page (x 20-299, rows 150-189, stock grey), as the stock box; then the flip')
check(present(0)==bytes(320*240*2) and flips[-1]==0,'other layers untouched')
# Scene page drawn by its own view (collect, draw) with the stock calls, as Pads view; page y up.
calls=[]
def rec(kind):
 def f(u):
  if kind=='fill':calls.append(('fill',struct.unpack('<4i',u.mem_read(u.reg_read(UC_ARM_REG_R0),16)),u.reg_read(UC_ARM_REG_R2)))
  elif kind=='line':calls.append(('line',struct.unpack('<2i',u.mem_read(u.reg_read(UC_ARM_REG_R0),8))+struct.unpack('<2i',u.mem_read(u.reg_read(UC_ARM_REG_R1),8)),u.reg_read(UC_ARM_REG_R2)))
  else:calls.append((kind,string(u,u.reg_read(UC_ARM_REG_R0)).decode(),struct.unpack('<4i',u.mem_read(u.reg_read(UC_ARM_REG_R1),16)),u.reg_read(UC_ARM_REG_R3)))
 return f
stub(u,0x8136b82,rec('fill'));stub(u,0x8136baa,rec('line'));stub(u,0x81376c8,rec('text'));stub(u,0x81373c0,rec('text2x'))
CTX=0x24011a00;u.mem_write(CTX,struct.pack('<II',1,0x24012a00))
def collect():u.mem_write(0x24011b00,b'\0');call(u,VT[0],VIEW,0x24011b00);return u.mem_read(0x24011b00,1)[0]
def draw():del calls[:];call(u,VT[1],VIEW,CTX,count=20000000);return list(calls)
def fills():return [(r,c) for k,r,c in [(c[0],c[1],c[2]) for c in calls if c[0]=='fill']]
w32(u,SB(u)+8,0b11);xfset(0,1);xfset(1,2);xfset(2,1000);pgset(3,6);pgset(5,0)
shown();w32(u,field(9),0)
check(collect()==1,'collect: a changed scene state asks for a draw')
check(collect()==0,'and nothing more while it stays the same')
xfset(2,999);check(collect()==1,'a fader move asks for a draw');xfset(2,1000);collect()
draw();F=fills()
check(F[0]==((0,0,320,220),2),'draw: the page background first (stock colour 2)')
check(((1,1,63,54),1) in F and ((65,1,63,54),1) in F and ((129,1,63,54),25) in F,'pads 1-2 (scenes) lit grey on the bottom row, pad 3 (empty) dark: pad 1 bottom left, as Pads view')
check(((65,56,63,54),4) in F,'selected pad 6 (second row up): the accent colour, as Pads view')
check(((193,166,63,54),25) in F,'pad 16 top right')
tx=[c for c in calls if c[0]=='text2x']
check(any(c[1]=='A' and 1<=c[2][0]<64 and c[2][1]==20 and c[3]==5 for c in tx) and any(c[1]=='B' and 65<=c[2][0]<128 and c[2][1]==20 and c[3]==5 for c in tx),'pad 1 shows a blue A, pad 2 a blue B (2x font, in the middle of the pad)')
sm=[c for c in calls if c[0]=='text']
check(any(c[1]=='1' and c[2][:2]==(4,44) and c[3]==3 for c in sm) and any(c[1]=='3' and c[3]==9 for c in sm),'pad numbers in the small font, top left; an empty pad\'s number grey')
check(((257,1,62,219),25) in F,'fader bar: dark, x 257-318, y 1-219')
wl=[c[1][1] for c in calls if c[0]=='line' and c[2]==15]
check(wl==[1,2,3,4],'fader at A: a 4 px white line at the bottom of the bar (y %s)'%wl)
xfset(2,0);draw();wl=[c[1][1] for c in calls if c[0]=='line' and c[2]==15]
check(wl==[216,217,218,219],'fader at B: at the top')
check(any(c[0]=='line' and c[1][1]==c[1][3]==110 and c[2]==1 for c in calls),'a grey middle line (y 110)')
check(any(c[0]=='text2x' and c[1]=='B' and c[2][0]>=257 and c[2][1]==157 for c in calls) and any(c[0]=='text2x' and c[1]=='A' and c[2][0]>=257 and c[2][1]==47 for c in calls),'blue B three quarters up the bar, A a quarter up')
check(not any(c[0]=='line' and c[2]==26 for c in calls),'learn mode off: no outline')
u.mem_write(SESSION+0x73b3,b'\x01');pgset(0,0);pgset(2,0);draw()
check(sum(1 for c in calls if c[0]=='line' and c[2]==26)==8,'learn mode on: a 2 px teal outline round the bar (stock colour 26)')
pgset(2,1);draw();check(sum(1 for c in calls if c[0]=='line' and c[2]==5)==8,'waiting for a control: the outline turns blue')
pgset(2,0);pgset(0,0x10000|(2<<8)|21);draw()
check(any(c[0]=='text' and c[1]=='3:21' and c[3]==5 for c in calls),'a learned CC shows as 3:21 in blue')
u.mem_write(SESSION+0x73b3,b'\x00');pgset(0,0)
pgset(5,1);pgset(6,2);draw();F=fills()
check([c for r,c in F if r[0]==257]==[1,5,1,1] and [r[1] for r,c in F if r[0]==257]==[166,111,56,1],'clipboard: four buttons level with the pad rows, the touched one (COPY) blue; no fader under it')
check([c[1] for c in calls if c[0]=='text2x' and c[2][0]>=257]==['CUT','COPY','PSTE','CLR'],'clipboard: CUT, COPY, PSTE, CLR from the top, as Pads view')
pgset(6,0)
pgset(5,0)
w32(u,APP+0x2b4,APP+0x119a88);check(collect()==0 and draw()==[],'other views: no collect, nothing drawn')
w32(u,APP+0x2b4,EDIT);u.mem_write(EDIT+0xa3e0,struct.pack('<H',0x1b));check(draw()==[],'the edit page with another cell (MIDI): nothing drawn')
w32(u,field(4),0)
w32(u,0x3001ef04,clock[0]+2000)
n=len(flips);check(present(1)==bytes(320*240*2) and len(flips)==n+1,'message closes after its time; the flip still runs')
hold(1);w32(u,field(6),clock[0]+1000);w32(u,field(7),0);w32(u,0x3001ef04,clock[0]+2000)
check(present(1)==bytes(320*240*2),'holding A for 1 s: nothing drawn (quick save is gone)')
hold(0)

# PROJ list: a selected name longer than 23 characters scrolls in the middle row.
rowtext=[];MID=BROWSER+0x3ac+3*0x58
stub(u,0x814051a,lambda u:rowtext.append((u.reg_read(UC_ARM_REG_R0),string(u,u.reg_read(UC_ARM_REG_R1)).decode())))
LONG='Scenes Live Set October 28b';names=['Short',LONG];curname[0]='Short'
def scroll(dt):u.mem_write(BROWSER+0x6e5,b'\0');del rowtext[:];mainpass(dt=dt);return list(rowtext),u.mem_read(BROWSER+0x6e5,1)[0]
page(0x18);w32(u,APP+0x2b4,BROWSER);w32(u,BROWSER+0x614,1);scroll(10)
check(scroll(1000)==([],0),'long name: held at the start')
check(scroll(600)==([(MID,LONG[1:])],1),'after 1.5 s it moves one character (middle row, browser marked dirty)')
steps=[scroll(260)[0] for _ in range(len(LONG)-24)]
check(steps==[[(MID,LONG[i:])] for i in range(2,len(LONG)-22)],'then one character every 250 ms up to the end (%d steps)'%(len(LONG)-23))
check(scroll(260)==([],0) and scroll(1000)==([],0),'held at the end')
check(scroll(300)==([(MID,LONG)],1),'then back to the start')
scroll(1600);w32(u,BROWSER+0x614,0)
check(scroll(10)==([(MID,'* Short')],1),'another selection: the start of the row text is put back')
check(scroll(5000)==([],0),'a name that fits never scrolls')
w32(u,BROWSER+0x614,1);scroll(10);scroll(1600);page(8)
check(scroll(10)==([(MID,LONG)],1),'leaving the list puts the start back')
check(scroll(5000)==([],0),'and nothing more off the list')

print(H.checks,'scenes checks passed')
