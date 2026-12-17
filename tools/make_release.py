"""Build the standalone patcher from compiled code; no stock firmware is shipped."""
import base64,hashlib,json,pathlib,struct,sys
ROOT=pathlib.Path(__file__).resolve().parents[1]
STOCK_HASH='62c1104b216768a54740270fd2fe762d2c249877c5583f18032556f495fd0357'
def branch(at,target):
    off=(target&~1)-(at+4)
    if off%2 or not -(1<<24)<=off<(1<<24):raise ValueError('branch range')
    s=(off>>24)&1;i1=(off>>23)&1;i2=(off>>22)&1
    return struct.pack('<HH',0xf000|(s<<10)|((off>>12)&1023),0xd000|(((1-i1)^s)<<13)|(((1-i2)^s)<<11)|((off>>1)&2047))
def symbols(core):
    return {f[2]:int(f[0],16) for line in (ROOT/'build'/f'cm{core}.symbols').read_text().splitlines() if len(f:=line.split())==3}
if len(sys.argv)!=2:raise SystemExit('Usage: ./build.sh /path/to/stock/BLUEBOX.BIN')
stock=pathlib.Path(sys.argv[1]).read_bytes()
if hashlib.sha256(stock).hexdigest()!=STOCK_HASH:raise SystemExit('Wrong stock firmware: desktop 1.5.5 exact image required')
patched=bytearray(stock);patches=[]
def add(name,address,old,new):
    offset=address-0x08040000
    if len(old)!=len(new) or stock[offset:offset+len(old)]!=old:raise ValueError('Unexpected original bytes: '+name)
    for p in patches:
        if offset<p['offset']+len(base64.b64decode(p['new'])) and p['offset']<offset+len(new):raise ValueError('overlap')
    patched[offset:offset+len(old)]=new
    patches.append(dict(name=name,address=address,offset=offset,old=base64.b64encode(old).decode(),new=base64.b64encode(new).decode()))
for core,address in [(7,0x080b0000),(4,0x080b8000)]:
    code=(ROOT/'build'/f'cm{core}.bin').read_bytes()
    if len(code)>0x8000:raise ValueError('code cave too large')
    if core==4:  # Pads view message box: Cobalt's flip goes through pads_flip (Codebase, Messages, 2026-11-29)
        pv4={f[2]:int(f[0],16) for line in (ROOT/'build'/'pads4.symbols').read_text().splitlines() if len(f:=line.split())==3}
        off=symbols(4)['cpu_flip_target']-address
        if code[off:off+4]!=struct.pack('<I',0x08101431):raise ValueError('cm4 flip word')
        code=code[:off]+struct.pack('<I',pv4['pads_flip']|1)+code[off+4:]
    add(f'M{core} additional code',address,bytes(len(code)),code)
add('audio profiler exit call',0x0804c672,branch(0x0804c672,0x0804bd48),branch(0x0804c672,symbols(7)['cpu_prof_end']))
add('clock label width 140 to 128 pixels',0x08139e60,bytes.fromhex('8c23'),bytes.fromhex('8023'))
add('clock label x 178 to 165 (header spacing, Pads view 2026-11-30)',0x08139e56,bytes.fromhex('b223'),bytes.fromhex('a523'))
gr_code=(ROOT/'build'/'gr7.bin').read_bytes()
if len(gr_code)>0x8000:raise ValueError('compressor code cave too large')
gr_symbols={f[2]:int(f[0],16) for line in (ROOT/'build'/'gr7.symbols').read_text().splitlines() if len(f:=line.split())==3}
add('M7 compressor telemetry code',0x080a0000,bytes(len(gr_code)),gr_code)
add('compressor process pointer',0x0806abec,struct.pack('<I',0x08042799),struct.pack('<I',gr_symbols['gr_process']|1))
# Cue icons on the track headers (M4): present and redraw chains run first.
cue4code=(ROOT/'build'/'cue4.bin').read_bytes()
if len(cue4code)>0x2000:raise ValueError('cue icon code cave too large')
cue4={f[2]:int(f[0],16) for line in (ROOT/'build'/'cue4.symbols').read_text().splitlines() if len(f:=line.split())==3}
add('M4 cue icon code',0x080d8000,bytes(len(cue4code)),cue4code)
add('settings redraw check call',0x081347c6,branch(0x081347c6,0x08139c56),branch(0x081347c6,cue4['cue_ui_tick']))
# USB controller port: failed transfers and refused sends retried once a millisecond, not at once (2026-12-15).
usbh4code=(ROOT/'build'/'usbh4.bin').read_bytes()
if len(usbh4code)>0x1000:raise ValueError('USB host code cave too large')
usbh4={f[2]:int(f[0],16) for line in (ROOT/'build'/'usbh4.symbols').read_text().splitlines() if len(f:=line.split())==3}
add('M4 USB host retry limiter code',0x080da000,bytes(len(usbh4code)),usbh4code)
add('USB host interrupt: retry limiter before the stock handler',0x081057d8,branch(0x081057d8,0x081112b0),branch(0x081057d8,usbh4['usbh_irq']))
# Colours: the stock palette (2026-12-17: themes shelved). The knob conversion table (knob_theme.h) mirrors it.
PC={f[2]:int(f[0],16) for line in (ROOT/'build'/'pcm4.symbols').read_text().splitlines() if len(f:=line.split())==3}
add('parameter definitions final call',0x081366d2,branch(0x081366d2,0x081353c0),branch(0x081366d2,PC['pc_defs_hook']))
add('master defaults final add',0x08120e5c,branch(0x08120e5c,0x081208a2),branch(0x08120e5c,symbols(4)['sat_default']))
add('master settings saturation row',0x0814b57a,bytes(8),struct.pack('<4H',0x43,0x1b6,0x1b7,0x1b8))
# Extended delay: independently mapped desktop 1.5.5 locations.
dcode=(ROOT/'build'/'delay7.bin').read_bytes()
if len(dcode)>0x8000:raise ValueError('delay code cave too large')
ds={f[2]:int(f[0],16) for line in (ROOT/'build'/'delay7.symbols').read_text().splitlines() if len(f:=line.split())==3}
add('M7 granular and extended delay code',0x080a8000,bytes(len(dcode)),dcode)
add('delay graph constructor call',0x080510ca,branch(0x080510ca,0x0805264c),branch(0x080510ca,ds['dly_construct']))
add('delay process pointer',0x0806b9b4,struct.pack('<I',0x0805334d),struct.pack('<I',ds['dly_process']|1))
add('reverb send process pointer',0x0806acdc,struct.pack('<I',0x08048af1),struct.pack('<I',ds['delay_reverb_process']|1))
add('FX1 native input gate capture',0x08052e60,branch(0x08052e60,0x0804e0e4),branch(0x08052e60,ds['dly_input_gate']))
for at in [0x08052d90,0x08052db0,0x08052ea4,0x08052ed4,0x08052f22,0x08052f3c,0x08053032,0x08053078,0x08053108]:
    add('delay line read '+hex(at),at,branch(at,0x08059768),branch(at,ds['dly_read']))
# Native kind-4 case bridge: use the native add helper for all 25 defaults.
at=0x08120e86
code=bytes.fromhex('2046')+branch(at+2,symbols(4)['dly_defaults'])
tail=bytearray(branch(at+6,0x08120b4c));tail[3]&=0xbf
code+=tail
code+=bytes.fromhex('00bf')*((98-len(code))//2)
add('delay native parameter list',at,bytes.fromhex('4ff4c87233212046fff708fd4ff4c87239212046fff702fd78220e212046fff7fdfc4ff47a72cb212046fff7f7fc012235212046fff7f2fc0122ca212046fff7edfc012236212046fff7e8fc002237212046fff7e3fc062234212046fff7defc31e6'),code)
add('FX delay mode parameter list',0x0812b382,branch(0x0812b382,0x081222f4),branch(0x0812b382,symbols(4)['dly_parameters']))
for at in [0x0812b648,0x0812b686]:add('delay encoder paging '+hex(at),at,bytes.fromhex('02d0'),bytes.fromhex('06d0'))
add('FX compact panel 13 widgets',0x0812b596,bytes.fromhex('b9f1090f'),bytes.fromhex('b9f10c0f'))
for at in [0x0812b73e,0x0812bc0c,0x0812bc52]:
    add('FX populate '+hex(at),at,branch(at,0x0812b318),branch(at,symbols(4)['dly_populate']))
add('FX native B selector action',0x0812406e,branch(0x0812406e,0x08122b08),branch(0x0812406e,symbols(4)['dly_choose_action']))
add('FX shared selector list fill',0x0813a244,branch(0x0813a244,0x0813a1bc),branch(0x0813a244,symbols(4)['dly_selector_fill']))
add('FX1 selector row to saved mode',0x0814cd0c,struct.pack('<I',0x0813a179),struct.pack('<I',symbols(4)['dly_selector_event']|1))
add('FX encoder input',0x0812bbe2,branch(0x0812bbe2,0x08128488),branch(0x0812bbe2,symbols(4)['dly_turn']))
add('FX timed value update',0x0814bc6c,struct.pack('<I',0x0812b711),struct.pack('<I',symbols(4)['dly_tick']|1))
add('FX mode change event handler',0x0814bc9c,struct.pack('<I',0x0812bb99),struct.pack('<I',symbols(4)['dly_event']|1))
add('FX layout wrapper',0x0812bbfc,branch(0x0812bbfc,0x0812b7c8),branch(0x0812bbfc,symbols(4)['dly_layout']))
# Native A switch: actions14/15 are FX1; use the existing cycle event164 arm.
add('FX1 A group-cycle dispatch',0x08123efe,bytes.fromhex('1c1c'),bytes.fromhex('2d2d'))
add('FX1 active effect title',0x0812b370,branch(0x0812b370,0x0814051a),branch(0x0812b370,symbols(4)['dly_title']))
add('FX2 Shoegaze title',0x0812b354,branch(0x0812b354,0x0814051a),branch(0x0812b354,symbols(4)['sg_title']))
add('FX2 Shoegaze defaults',0x08120f40,branch(0x08120f40,0x081208a2),branch(0x08120f40,symbols(4)['sg_defaults_ui']))
add('Density drawing fraction',0x0812895c,branch(0x0812895c,0x08127a40),branch(0x0812895c,symbols(4)['dly_knob_fraction']))
add('Tools mod version label',0x08131bd8,branch(0x08131bd8,0x081388dc),branch(0x08131bd8,symbols(4)['dly_tools_version']))
add('shared encoder acceleration ceiling 2x',0x0813bf3e,bytes.fromhex('0628a8bf0620'),bytes.fromhex('0228a8bf0220'))
for at in [0x081011c2,0x081011e8]:
 add('knob extended conversion CLUT '+hex(at),at,branch(at,0x08110bc4),branch(at,symbols(4)['theme_knob_clut']))
for at in [0x08128860,0x081288ee]:
 add('knob outline color '+hex(at),at,branch(at,0x0813790c),branch(at,symbols(4)['theme_knob_pixel']))
add('knob pointer color',0x081289de,branch(0x081289de,0x08136baa),branch(0x081289de,symbols(4)['theme_knob_line']))
# Per-track adaptive noise gate: original desktop EQ class, bypass Main.
ngcode=(ROOT/'build'/'gate7.bin').read_bytes()
if len(ngcode)>0x8000:raise ValueError('gate code cave too large')
ngs={f[2]:int(f[0],16) for line in (ROOT/'build'/'gate7.symbols').read_text().splitlines() if len(f:=line.split())==3}
add('M7 adaptive gate code',0x080c0000,bytes(len(ngcode)),ngcode)
add('channel EQ gate process pointer',0x0806ac54,struct.pack('<I',0x08043ce1),struct.pack('<I',ngs['gate_process']|1))
# exp.7: MIXER Gate view meters show the detector input on the Gate fader's
# scale (restores the v0.9.7 publication overrides, with the scale mapping).
for at,old,new in [(0x0804fa6e,0x0804bc00,'gate_meter_mono_shim'),(0x0804fb76,0x0804bc1c,'gate_meter_stereo_shim'),(0x0804fb90,0x0804bc1c,'gate_meter_stereo_shim')]:
 add('Gate input meter '+hex(at),at,branch(at,old),branch(at,ngs[new]))
for at in [0x0804319a,0x08050e46,0x08051212]:
 add('gate EQ owner constructor '+hex(at),at,branch(at,0x08042fb0),branch(at,ngs['gate_construct']))
add('TRACK Gate fine encoder',0x08133980,branch(0x08133980,0x08128488),branch(0x08133980,symbols(4)['gate_turn']))
add('Gate knob Off formatting',0x08128140,branch(0x08128140,0x08140a94),branch(0x08128140,symbols(4)['gate_db_shim']))
add('channel defaults append gate',0x08120b48,branch(0x08120b48,0x081208a2),branch(0x08120b48,symbols(4)['gate_default']))
add('MIXER construct sixth Gate button',0x08135114,branch(0x08135114,0x0812e214),branch(0x08135114,symbols(4)['gate_mix_construct']))
add('MIXER ignore Main gate edits',0x0814beb0,struct.pack('<I',0x0812ee8d),struct.pack('<I',symbols(4)['gate_mix_event']|1))
add('MIXER shared Gate edit commit',0x0814beac,struct.pack('<I',0x0812eba1),struct.pack('<I',symbols(4)['gate_mix_local']|1))
add('TRACK shared Gate edit commit',0x0814c244,struct.pack('<I',0x08133571),struct.pack('<I',symbols(4)['gate_track_local']|1))
# Phones Src AUTO: cue bus while a track has its cue on, otherwise Main;
# the same cue and input masks feed the track header icons (cue_m4.c).
cuecode=(ROOT/'build'/'cue7.bin').read_bytes()
if len(cuecode)>0x8000:raise ValueError('cue code cave too large')
cues={f[2]:int(f[0],16) for line in (ROOT/'build'/'cue7.symbols').read_text().splitlines() if len(f:=line.split())==3}
add('M7 phones auto cue code',0x080d0000,bytes(len(cuecode)),cuecode)
add('Phones Src three choices',0x08136006,branch(0x08136006,0x0813536c),branch(0x08136006,symbols(4)['cue_phones_def']))   # 1.5.5 shares its constant 2 with the next settings: the count goes in by a call
add('Phones Src CUE MAIN AUTO list',0x08136240,struct.pack('<I',0x0814c614),struct.pack('<I',cues['cue_phones_names']))
add('MIXER sends Gate selector',0x0814becc,bytes(2),struct.pack('<H',0x1ae))
for at in [0x0812ebf8,0x0812ec08]:
 add('MIXER seventh button range '+hex(at),at,bytes.fromhex('0528' if at==0x0812ebf8 else '0529'),bytes.fromhex('0628' if at==0x0812ebf8 else '0629'))
for at in [0x0812ec10,0x0812eddc]:
 add('MIXER sends selection '+hex(at),at,branch(at,0x0812ea18),branch(at,symbols(4)['gate_mix_select']))
for at in [0x081338f8,0x08133914,0x08133936]:
 add('Track Gate knob binding '+hex(at),at,branch(at,0x08133030),branch(at,symbols(4)['gate_track_bind']))
# Gate uses native default/Vol metering. The earlier detector-input report
# overrides are not installed; the compiled Gate processing stays unchanged.
for at in [0x0812ef68,0x08134cbe]:
 add('MIXER Gate label '+hex(at),at,branch(at,0x0812ec84),branch(at,symbols(4)['gate_mix_setup']))
for at in [0x0812eb18,0x0812eeb6,0x0812ef22,0x0812ef86]:
 add('MIXER Gate fader '+hex(at),at,branch(at,0x0812e520),branch(at,symbols(4)['gate_column']))
# Overdub/recording throughput fix (from the hardware-tested C16 experiment,
# without its diagnostics). Three native PCM24 recording call sites and two
# playback call sites go to the word/burst wrappers; the stereo-left call
# enters the fused bridge, which resumes after the (now unreached) right call.
S4=symbols(4)
for at,symbol in ((0x0810ad8e,'record_pcm24_fast'),(0x0810adb6,'record_pcm24_stereo_bridge'),(0x0810add2,'record_pcm24_fast')):
 add('record PCM24 conversion '+hex(at),at,branch(at,0x08109178),branch(at,S4[symbol]))
for at,target,symbol in ((0x0810b24e,0x08109010,'record_pcm24_read_mono'),(0x0810b2d4,0x08109058,'record_pcm24_read_stereo')):
 add('playback PCM24 conversion '+hex(at),at,branch(at,target),branch(at,S4[symbol]))
# The stock PCM24 recording converter and mono/stereo playback decoder bodies
# (only reached from the call sites above) are refilled in place with the
# burst loops, NOP-padded: ART-cached page 0x081, no new flash or cache change.
if hashlib.sha256(stock[0xcd922:0xcd940]).hexdigest()!='e7d4196bf676d3f78ffa07d9f5dfba43cb293baead450a174b18a2b918d66ebb':raise ValueError('Unexpected native ART configuration')
for name,at,size,section,symbol,digest in (
  ('in-place bank2 PCM24 burst recording loop',0x08109178,0xa4,'pcmhot','record_pcm24_burst','558aa0b2c7ef58aa7b71052a670fc8bad0d8809088a701d0566dc55ef744684d'),
  ('in-place bank2 PCM24 burst mono playback loop',0x08109010,0x48,'pcmdm','record_pcm24_unburst_mono','ea2a4a0af62722de7ac31141d396c120dc22dd3662c01e06af59f09e49377848'),
  ('in-place bank2 PCM24 burst stereo playback loop',0x08109058,0x70,'pcmds','record_pcm24_unburst_stereo','bcddf9b24737686374272ce20ffd93c98f500c14499424e4ccf55f3228e26019')):
 o=at-0x08040000;old=stock[o:o+size];hot=(ROOT/'build'/f'{section}.bin').read_bytes()
 if hashlib.sha256(old).hexdigest()!=digest:raise ValueError('Unexpected native PCM24 body '+hex(at))
 if S4[symbol]!=at or not hot or len(hot)>size or len(hot)&1:raise ValueError('Burst loop placement/size mismatch '+symbol)
 if (at>>20)!=0x081 or ((at+size-1)>>20)!=0x081:raise ValueError('Burst loop outside ART page')
 add(name,at,old,hot+b'\x00\xbf'*((size-len(hot))//2))
# Scenes experiment (bluebox-scenes, ../SCENES.md), on the PC-map machinery
# (../../bluebox-pc-map/INVESTIGATION.md): Program Change recalls a scene,
# Bank Select (CC 0) loads the project with that Bank # number.
if len((ROOT/'build'/'cm4.bin').read_bytes())>0x4000:raise ValueError('Cobalt M4 code reaches the PC map payload')
pc_code=(ROOT/'build'/'pcm4.bin').read_bytes()
if len(pc_code)>0x7000:raise ValueError('PC map code cave too large')
add('M4 PC map code',0x080c8000,bytes(len(pc_code)),pc_code)
def bw(at,target):
 code=bytearray(branch(at,target));code[3]&=0xbf;return bytes(code)
add('PC map MIDI program change capture',0x08103502,bytes.fromhex('c028cdd1b2e7'),bw(0x08103502,PC['pc_midi_isr'])+bytes.fromhex('00bf'))
add('PC map main-loop dispatch',0x08127110,branch(0x08127110,0x08100730),branch(0x08127110,PC['pc_main']))
add('PC map settings defaults',0x081210aa,branch(0x081210aa,0x081208a2),branch(0x081210aa,PC['pc_settings_defaults']))
add('PC map settings capacity 68 to 144',0x08121052,bytes.fromhex('4421'),bytes.fromhex('9021'))
for at,old,new in ((0x08135402,'43f65010','44f6a000'),(0x08135414,'43f65012','44f6a002')):  # 0x298 records (0x295 in use until 1.5.2; 0x296 on 1.5.5, rounded up to a Thumb-2 constant) (Bank # slots + scene/MIDI tags + DIN Out/Sync + Clock Src)
 add('PC map name table size '+hex(at),at,bytes.fromhex(old),bytes.fromhex(new))
add('PC map name table bound 0x0813533e',0x0813533e,bytes.fromhex('b2f5037f'),bytes.fromhex('b2f5267f'))   # cmp.w r2,#0x20c -> #0x298
for at in (0x081366e8,0x08136712,0x08136744,0x0813676e,0x0813679e,0x081367ce,0x08136810):
 rn='b3' if at in (0x081366e8,0x08136744,0x08136810) else 'b0'   # cmp.w r3 or r0,#0x20c -> #0x298
 add('PC map name table bound '+hex(at),at,bytes.fromhex(rn+'f5037f'),bytes.fromhex(rn+'f5267f'))
add('PC map name lookup end',0x08136850,bytes.fromhex('04f565551035'),bytes.fromhex('04f591452035'))  # +0x48a0
# 'PC map rename follows name' (0x0813eef2) and 'PC map delete clears slot' (0x0813ec90): added below, through the
# Pads view guard, which calls pc_rename / pc_delete (3n).
add('PC map Load page after PC',0x08126562,branch(0x08126562,0x08122b08),branch(0x08126562,PC['pc_after_load']))
add('PC map Tools hides PC slots',0x08122482,branch(0x08122482,0x08138c16),branch(0x08122482,PC['pc_tools_append']))
add('PC map MIDI realtime timestamp',0x081034c8,bytes.fromhex('0023cdf81130'),bw(0x081034c8,PC['pc_midi_realtime'])+bytes.fromhex('00bf'))
add('Scenes Bank Select capture',0x08103460,bytes.fromhex('b02804d0'),bw(0x08103460,PC['pc_midi_cc']))
add('MIDI out: USB converter passes channel messages',0x08103d26,bytes.fromhex('9028b9d0'),bw(0x08103d26,PC['mo_convert']))
for at in (0x081034a8,0x08103522):  # input merger 0x08103d4a: DIN Out thru modes
 add('MIDI out: DIN thru input merger '+hex(at),at,branch(at,0x08103d4a),branch(at,PC['mo_next']))
add('Scenes project writer',0x0812169a,branch(0x0812169a,0x08107016),branch(0x0812169a,PC['sc_write_hook']))
def beqw(at,target):
 off=(target&~1)-(at+4)
 if off%2 or not -(1<<20)<=off<(1<<20):raise ValueError('conditional branch range')
 s=(off>>20)&1;j2=(off>>19)&1;j1=(off>>18)&1
 return struct.pack('<HH',0xf000|(s<<10)|(0<<6)|((off>>12)&63),0x8000|(j1<<13)|(j2<<11)|((off>>1)&2047))
if beqw(0x0813e83e,0x0813ea60)!=bytes.fromhex('00f00f81'):raise ValueError('beq.w encoder')
add('Scenes A button (scene page open / leave)',0x08123f2e,branch(0x08123f2e,0x08123e44),branch(0x08123f2e,PC['pc_button_a']))
add('B on Tools (MIDI row) opens the MIDI page, B there goes back',0x0812400c,branch(0x0812400c,0x08123e44),branch(0x0812400c,PC['pc_button_b']))
add('Scenes page: B puts the selected scene on B (B on PROJ case)',0x08124056,branch(0x08124056,0x08122b08),branch(0x08124056,PC['pc_projset_b']))
add('PROJ again on the project browser: the scenes page',0x081241f4,branch(0x081241f4,0x08122b08),branch(0x081241f4,PC['pc_proj_button']))
add('TOOLS on the MIDI page: back to Tools',0x08124226,branch(0x08124226,0x08122b08),branch(0x08124226,PC['pc_tools_again']))
add('PROJ list marks the loaded project',0x0813e68a,branch(0x0813e68a,0x0810212e),branch(0x0813e68a,PC['pc_list_row']))
add('New project clears the scenes',0x0813ef72,branch(0x0813ef72,0x08123468),branch(0x0813ef72,PC['pc_new_project']))
add('First project (none on the card) clears the scenes',0x08126434,branch(0x08126434,0x08123468),branch(0x08126434,PC['pc_new_project']))
add('Scene page Select button',0x0814d120,struct.pack('<I',0x0813d689),struct.pack('<I',PC['pc_edit_event']|1))
# Lock marks during a scene EDIT: every page's MIDI-map info call (EQ, mixer, outputs, main, channel strip).
for at in (0x812a8e4,0x812a938,0x812a98c,0x812a9e2,0x812b3c6,0x812c96e,0x812c984,0x812ca68,0x812e578,0x81330a6,0x813310c,0x8133158,0x81331a2,0x81331ee,0x813323c,0x8133286,0x81332d4,0x8133324,0x81333b4,0x81333fe,0x8133452):
 add('Scene lock marks (MIDI-map info) '+hex(at),at,branch(at,0x08124344),branch(at,PC['pc_map_info_gate' if at==0x8133324 else 'pc_map_info']))
# A scene key held: the columns' knobs stay live under the marks, and a touch on a mark is no MIDI learn.
for at in (0x812ca78,0x812e580):
 add('Scene lock marks (column) '+hex(at),at,branch(at,0x0812de86),branch(at,PC['pc_column_marks']))
for at in (0x812e5b2,0x812e7f2,0x812e818):
 add('Scene lock marks (column order) '+hex(at),at,branch(at,0x0812de66),branch(at,PC['pc_column_front']))
add('A source stock learns leaves the pads and the fader',0x0812726a,branch(0x0812726a,0x08124488),branch(0x0812726a,PC['ml_stock_learned']))
add('Scene lock marks: touch (MIDI learn)',0x08126522,branch(0x08126522,0x0812458c),branch(0x08126522,PC['pc_learn_touch']))
add('Scene lock marks: long touch (MIDI unassign)',0x081265a0,branch(0x081265a0,0x081243e0),branch(0x081265a0,PC['pc_unlearn_touch']))
add('Cue icons and Scenes feedback before Cobalt flip',0x08137b66,branch(0x08137b66,0x08101430),branch(0x08137b66,cue4['cue_present']))
add('Scenes page cell on page 0x19',0x08122df8,branch(0x08122df8,0x0813ca54),branch(0x08122df8,PC['pc_projset_post']))
add('Scenes edit page rows',0x0813d8da,branch(0x0813d8da,0x081222f4),branch(0x0813d8da,PC['pc_page_rows']))
add('Scenes edit page edits',0x0812653c,branch(0x0812653c,0x08125264),branch(0x0812653c,PC['pc_knob']))
add('Tools MIDI row has no value',0x0814c114,struct.pack('<I',0x08131949),struct.pack('<I',PC['pc_tools_event']|1))
add('Row list tap on the MIDI row opens the MIDI page',0x0814d1a4,struct.pack('<I',0x0813df6d),struct.pack('<I',PC['pc_list_event']|1))
add('Scenes project reader',0x08121a12,branch(0x08121a12,0x08107d44),branch(0x08121a12,PC['sc_read']))
# Pads view, phase 1 (our own code).
PV={}
for core,address,cap in [(7,0x08090000,0x4000),(4,0x08094000,0xc000)]:
    code=(ROOT/'build'/f'pads{core}.bin').read_bytes()
    if len(code)>cap:raise ValueError('Pads view code cave too large')
    PV[core]={f[2]:int(f[0],16) for line in (ROOT/'build'/f'pads{core}.symbols').read_text().splitlines() if len(f:=line.split())==3}
    if core==4:  # 3n: the projects page Delete / Rename guards call Cobalt's handlers, whose addresses only this script knows
        for sym,stk,target in (('pads_pc_delete_target',0x0812357d,PC['pc_delete']|1),('pads_pc_rename_target',0x08122a69,PC['pc_rename']|1)):
            off=PV[4][sym]-address
            if code[off:off+4]!=struct.pack('<I',stk):raise ValueError('Pads view chain word '+sym)
            code=code[:off]+struct.pack('<I',target)+code[off+4:]
    if core==4:  # MIDI learn on the Pads page: its method table's draw, press and release go through the MIDI side (ml_*)
        for slot,own,hook in ((1,'v_draw','ml_draw'),(4,'v_press','ml_press'),(6,'v_release','ml_release')):
            off=PV[4]['pads_vt']-address+4*slot
            if code[off:off+4]!=struct.pack('<I',PV[4][own]|1):raise ValueError('Pads view method '+own)
            code=code[:off]+struct.pack('<I',PC[hook]|1)+code[off+4:]
    if core==7:  # 7a: the preview's output-node hook calls Cobalt's, whose address only this script knows
        for sym,stk,target in (('pads_out_target',0x0804e3ad,cues['cue_out_process']|1),('pads_mix_target',0x0804fd5d,cues['cue_mixer_process']|1)):  # 7b: the mixer too
            off=PV[7][sym]-address
            if code[off:off+4]!=struct.pack('<I',stk):raise ValueError('Pads view chain word '+sym)
            code=code[:off]+struct.pack('<I',target)+code[off+4:]
    add(f'M{core} Pads view code',address,bytes(len(code)),code)
    address2,cap2={7:(0x080a5080,0xdb0),4:(0x080a4000,0x1080)}[core]
    code2=(ROOT/'build'/f'pads{core}b.bin').read_bytes()
    if len(code2)>cap2:raise ValueError('Pads view second code block too large')
    add(f'M{core} Pads view code, second block',address2,bytes(len(code2)),code2)
code3=(ROOT/'build'/'pads4c.bin').read_bytes()
if len(code3)>0x1000:raise ValueError('Pads view MIDI entry too large')
add('M4 Pads view code, MIDI entry',0x080cf000,bytes(len(code3)),code3)
add('output node process pointer: Pads view preview, then Cobalt phones auto',0x0806b3a0,struct.pack('<I',0x0804e3ad),struct.pack('<I',PV[7]['pads_out_process']|1))
add('mixer node process pointer: Pads view tracks without input or takes, then Cobalt',0x0806b8d8,struct.pack('<I',0x0804fd5d),struct.pack('<I',PV[7]['pads_mixer_process']|1))
add('keyboard event pointer: CAPS and symbols',0x0814cdcc,struct.pack('<I',0x0813b045),struct.pack('<I',PV[4]['pads_kb_event']|1))
add('track player process pointer',0x0806bf5c,struct.pack('<I',0x080573a1),struct.pack('<I',PV[7]['pads_player_process']|1))
add('stream cache read pointer',0x08076b50,struct.pack('<I',0x0805b2ed),struct.pack('<I',PV[7]['pads_cache_read']|1))
add('Edit page constructor call',0x081351d0,branch(0x081351d0,0x081312f4),branch(0x081351d0,PV[4]['pads_construct']))
add('EDIT again on the Edit page call',0x081241e8,branch(0x081241e8,0x08122b08),branch(0x081241e8,PV[4]['pads_edit_again']))
add('EDIT from another page call: Pads view first (2026-11-30)',0x081241dc,branch(0x081241dc,0x08122b08),branch(0x081241dc,PV[4]['pads_edit_first']))
add('Edit page select (page command 0xCE): Pads view after EDIT from another page',0x08134ee2,branch(0x08134ee2,0x08139bd4),branch(0x08134ee2,PV[4]['pads_select_edit']))
add('UI node event call (scene keys, then Pads view)',0x08126e0a,branch(0x08126e0a,0x08123e80),branch(0x08126e0a,PC['pc_key_event']))
add('UI pass watchdog check-in call',0x08126cba,branch(0x08126cba,0x08105f04),branch(0x08126cba,PV[4]['pads_tick']))
add('card task project request call',0x0810c01e,branch(0x0810c01e,0x08120240),branch(0x0810c01e,PV[4]['pads_dispatch']))
add('projects page new project call',0x0813ef2c,branch(0x0813ef2c,0x081234a8),branch(0x0813ef2c,PV[4]['pads_new_project']))
# Pads view, phase 2: the Edit page's REC target column and pad tags.
add('Edit page layout call',0x08131658,branch(0x08131658,0x0813155c),branch(0x08131658,PV[4]['pads_page_layout']))
add('Edit page timeline draw pointer',0x0814c028,struct.pack('<I',0x0812fe59),struct.pack('<I',PV[4]['pads_tl_draw']|1))
add('UI transport command call (scene keys, then Pads view)',0x08126e12,branch(0x08126e12,0x08124230),branch(0x08126e12,PC['pc_transport_cmd']))
add('projects page File menu last item call',0x0813f2ca,branch(0x0813f2ca,0x0813e460),branch(0x0813f2ca,PV[4]['pads_proj_menu']))
add('projects page event pointer',0x0814d224,struct.pack('<I',0x0813e791),struct.pack('<I',PV[4]['pads_proj_event']|1))
# Pads view, 3k: the takes page's Delete keeps a file a pad uses (review I1).
add('take delete file call',0x08126b00,branch(0x08126b00,0x0810a9c4),branch(0x08126b00,PV[4]['pads_take_delete']))
# Pads view, 3n: project Delete and Rename refused while a pad records (review 2026-11-27 3m I2).
add('PC map delete clears slot',0x0813ec90,branch(0x0813ec90,0x0812357c),branch(0x0813ec90,PV[4]['pads_proj_delete']))
add('PC map rename follows name',0x0813eef2,branch(0x0813eef2,0x08122a68),branch(0x0813eef2,PV[4]['pads_proj_rename']))
# CPU performance c4 (survey S1, 2026-12-09): "has takes" sent only on change during control changes.
for at in (0x08125374,0x081254e8,0x0812559c):
    add('control change CommitRecording call: has takes only on change',at,branch(at,0x08124e30),branch(at,symbols(4)['ht_commit_ctl']))
add('CommitRecording SendHasTakes call: has takes only on change',0x08124f46,branch(0x08124f46,0x081236bc),branch(0x08124f46,symbols(4)['ht_send']))
add('PlaceTakes has takes send: recorded for the filter',0x08123b76,branch(0x08123b76,0x08108b08),branch(0x08123b76,symbols(4)['ht_place']))
# The patch list holds only what is written, never the original bytes: the checksum of the whole file proves them.
manifest=dict(name='Tanzanite for 1010music bluebox desktop',version='0.1.0-alpha.2',firmware='desktop 1.5.5',size=len(stock),stock_sha256=STOCK_HASH,patched_sha256=hashlib.sha256(patched).hexdigest(),patches=[{k:v for k,v in p.items() if k!='old'} for p in patches],symbols={str(c):symbols(c) for c in [7,4]})
manifest['symbols']['gate7']=ngs
manifest['symbols']['pcm4']=PC
# The knob conversion table must equal the native palette 0..33.
clut=symbols(4)['theme_knob_palette']-0x08040000
for slot in range(34):
 if patched[clut+slot*4:clut+slot*4+4]!=stock[0x10d918+slot*4:0x10d91c+slot*4]:raise ValueError('conversion palette mismatch '+str(slot))
manifest['symbols']['gr7']=gr_symbols
manifest['symbols']['delay7']=ds
manifest['symbols']['gate7']=ngs
manifest['symbols']['cue7']=cues
manifest['symbols']['cue4']=cue4
manifest['symbols']['usbh4']=usbh4
manifest['symbols']['pads7']=PV[7]
manifest['symbols']['pads4']=PV[4]
manifest['meters_only_sha256']='76fb996aa76ecfa0d8234aca1210bf360e234a49653b8fe213c97f131deaa29f'
manifest['cpu_only_sha256']='bc86a68620be4916c64220acb51bd04a6b2bb5c2d53517614588f58cc9b0fb9a'
(ROOT/'patch_manifest.json').write_text(json.dumps(manifest,indent=2)+'\n')
template=(ROOT/'tools'/'patcher_template.py').read_text()
(ROOT/'patch_bluebox.py').write_text(template.replace('__MANIFEST_JSON__',repr(json.dumps(manifest,separators=(',',':')))))
html=(ROOT/'tools'/'patcher_template.html').read_text().replace('__VERSION__',manifest['version'])
(ROOT/'patch_bluebox.html').write_text(html.replace('__MANIFEST_JSON__',json.dumps(manifest,separators=(',',':'))))
# GitHub Pages: publish docs/ (index.html is the same self-contained page).
(ROOT/'docs').mkdir(exist_ok=True)
(ROOT/'docs'/'index.html').write_text((ROOT/'patch_bluebox.html').read_text())
(ROOT/'docs'/'.nojekyll').write_text('')
print('Built Tanzanite v'+manifest['version']+' patcher. Expected output SHA256:',manifest['patched_sha256'])
print('Added code bytes:',sum(len(base64.b64decode(p['new'])) for p in patches if p['name'].endswith('code')))
