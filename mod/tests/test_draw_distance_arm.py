"""Run MM's native culling code and verify all three register-only hooks."""

import json
from pathlib import Path
import struct,subprocess,sys
ROOT=Path(__file__).resolve().parents[1]
from fixture_paths import GAME_CODE,read_ips
from unicorn import Uc,UC_ARCH_ARM,UC_MODE_ARM,UC_HOOK_CODE
from unicorn import arm_const as a
nm=subprocess.check_output(['C:/devkitPro/devkitARM/bin/arm-none-eabi-nm.exe','-n',str(ROOT/'build/mod.elf')],text=True)
sym={p[-1]:int(p[0],16)for line in nm.splitlines()if len(p:=line.split())==3}
payload_address=int(json.loads((ROOT/'dist/EU/Emulator/manifest.json').read_text())['payload_address'],16)
u=Uc(UC_ARCH_ARM,UC_MODE_ARM);u.ctl_set_cpu_model(a.UC_CPU_ARM_1176)
u.mem_map(0x100000,0xd00000);u.mem_write(0x100000,(GAME_CODE/'exefs/code.bin').read_bytes());u.mem_write(payload_address,(ROOT/'build/payload.bin').read_bytes());u.mem_map(0x8000000,0x100000)
u.reg_write(a.UC_ARM_REG_C1_C0_2,0xf<<20);u.reg_write(a.UC_ARM_REG_FPEXC,0x40000000)
C=0x8000000;ACTOR=C+0x10000;VECTOR=C+0x20000;SP=C+0xf0000;STOP=SP+0xff00;BUS=0xbe0000
regs=[getattr(a,'UC_ARM_REG_R'+str(i)) for i in range(13)]+[a.UC_ARM_REG_LR]
sregs=[getattr(a,'UC_ARM_REG_S'+str(i)) for i in range(32)]
def check(ok,msg):
 if not ok:raise AssertionError(msg)
def w(p,v):u.mem_write(p,struct.pack('<I',v))
def r(p):return struct.unpack('<I',u.mem_read(p,4))[0]
def bits(v):return struct.unpack('<I',struct.pack('<f',v))[0]
def scale(p,seq=2):w(BUS+12,seq);w(BUS+16,p)
def call(name,*args):
 u.reg_write(a.UC_ARM_REG_SP,SP);u.reg_write(a.UC_ARM_REG_LR,STOP)
 for reg,v in zip(regs,args):u.reg_write(reg,v)
 u.emu_start(sym[name],STOP,count=1000000);check(u.reg_read(a.UC_ARM_REG_PC)==STOP,'bounded return '+name)
 return u.reg_read(a.UC_ARM_REG_R0)
call('draw_distance_init');check(r(BUS)==0x31545344 and r(BUS+16)==100,'native default')
for native in (700.,1000.,20000.):
 for percent in (100,125,200,500):
  scale(percent);check(call('draw_distance_scale',bits(native))==bits(native*percent/100),'bounded native multiplier')
for percent in (0,99,501,0xffffffff):
 scale(percent);check(call('draw_distance_scale',bits(1000))==bits(1000),'invalid controls stay native')
scale(500,3);check(call('draw_distance_scale',bits(1000))==bits(1000),'in-flight request stays native')
scale(500)
for v in (0,0x80000000,0xbf800000,0x7f800000,0x7fc01234):check(call('draw_distance_scale',v)==v,'special thresholds preserved')
w(0x7e0008,C)
# Every projection and fog instruction must be byte-identical to the source ROM.
source=(GAME_CODE/'exefs/code.bin').read_bytes();patch=(ROOT/'dist/EU/Emulator/0004000000125600/code.ips').read_bytes()
for off,data in read_ips(patch):
 check(not (off<0x18d680-0x100000 and off+len(data)>0x18d528-0x100000),'no projection/fog writes in IPS')
for value in (0,1166400,1638400,100000000):
 for percent in (100,200,500):
  scale(percent);check(abs(call('draw_distance_grass_squared',bits(float(value)),C)-bits(float(value)/(percent/100)**2))<=1,'grass distance squared divided by scale squared')
scale(500,3);check(call('draw_distance_grass_squared',bits(1638400.),C)==bits(1638400.),'odd grass control remains native')
scale(500)
for value in (0x80000000,0xbf800000,0x7f800000,0x7fc00000):check(call('draw_distance_grass_squared',value,C)==value,'invalid grass distance unchanged')
check(call('draw_distance_grass_squared',bits(1638400.),C+0x5000)==bits(1638400.),'foreign grass context unchanged')
check(call('draw_distance_actor',bits(1000),C+0x5000)==bits(1000),'foreign actor context unchanged')
# Hook the actual MM helper; its x/y checks and three-state return remain native.
w(0x190ea4,0xea000000|(((sym['mm_distance_actor_hook']-0x190eac)//4)&0xffffff))
w(C+0x210,bits(60));u.mem_write(VECTOR,struct.pack('<3f',0,0,1500))
def cull(percent):
 scale(percent);u.reg_write(a.UC_ARM_REG_R0,C);u.reg_write(a.UC_ARM_REG_R1,VECTOR)
 for reg,v in zip(sregs,(1000.,100.,100.,1500.)):u.reg_write(reg,bits(v))
 u.reg_write(a.UC_ARM_REG_SP,SP);u.reg_write(a.UC_ARM_REG_LR,STOP)
 u.emu_start(0x190ea4,STOP,count=1000000);check(u.reg_read(a.UC_ARM_REG_PC)==STOP,'native helper return')
 return u.reg_read(a.UC_ARM_REG_R0)
check(cull(100)==2,'native distant actor culled');check(cull(200)==0,'same actor visible at x2');check(cull(100)==2,'reset takes effect immediately')
# Full integer/VFP/FPSCR preservation across wrappers, accounting for displaced loads.
for name,resume,dest in [('mm_distance_actor_hook',0x190ea8,0)]:
 scale(250)
 for i,reg in enumerate(regs):u.reg_write(reg,0x12340000+i)
 u.reg_write(a.UC_ARM_REG_R0,C if dest==0 else C+0x214);u.reg_write(a.UC_ARM_REG_R4,C+0x1f8)
 w(C+0x214,bits(5));w(C+0x218,bits(2000));u.reg_write(a.UC_ARM_REG_SP,SP)
 for i,reg in enumerate(sregs):u.reg_write(reg,bits(i+1))
 if dest==0:u.reg_write(a.UC_ARM_REG_S0,bits(2000))
 u.reg_write(a.UC_ARM_REG_FPSCR,0x03000000)
 before=[u.reg_read(v) for v in regs];oldfp=[u.reg_read(v) for v in sregs];fpscr=u.reg_read(a.UC_ARM_REG_FPSCR);flags=u.reg_read(a.UC_ARM_REG_CPSR)&0xf0000000
 u.ctl_remove_cache(0x100000,0xe00000);u.emu_start(sym[name],resume,count=1000000)
 check(u.reg_read(a.UC_ARM_REG_PC)==resume,'exact hook resume')
 check([u.reg_read(v) for v in regs]==before,'all integer registers preserved')
 for i,reg in enumerate(sregs):
  expected=bits(5002) if dest==0 and i==0 else bits(5) if dest==3 and i==2 else bits(5000) if dest==3 and i==3 else oldfp[i]
  check(u.reg_read(reg)==expected,'VFP register '+str(i)+' preserved/scaled')
 check(u.reg_read(a.UC_ARM_REG_FPSCR)==fpscr and u.reg_read(a.UC_ARM_REG_CPSR)&0xf0000000==flags,'FPSCR and flags preserved')
check(r(C+0x218)==bits(2000),'native view fields never overwritten')
# Execute both real native distance calls, not mocks. Then execute the original
# blade fade continuation to check that transparent grass can become visible.
BLADE=C+0x30000;EYE=C+0x31000
for name,resume in [('mm_distance_grass_group_hook',0x436c24),('mm_distance_grass_blade_hook',0x436ec0)]:
 for percent in (100,200,500):
  scale(percent);u.mem_write(BLADE,struct.pack('<3f',1300,0,0));u.mem_write(EYE,struct.pack('<3f',0,0,0))
  u.reg_write(a.UC_ARM_REG_R0,BLADE);u.reg_write(a.UC_ARM_REG_R1,EYE);u.reg_write(a.UC_ARM_REG_R7,C);u.reg_write(a.UC_ARM_REG_SP,SP)
  u.ctl_remove_cache(0x100000,0xe00000);u.emu_start(sym[name],resume,count=1000000)
  measured=u.reg_read(a.UC_ARM_REG_S0);expected=bits(1300.0**2/(percent/100.0)**2)
  check(abs(measured-expected)<=1,'actual native grass distance and scale')
  check(u.reg_read(a.UC_ARM_REG_LR)==resume,'native BL return-address semantics preserved')
  if name.endswith('blade_hook'):
   u.reg_write(a.UC_ARM_REG_R5,BLADE);u.reg_write(a.UC_ARM_REG_R9,255);u.mem_write(BLADE+0xf,b'\x00')
   u.reg_write(a.UC_ARM_REG_S19,bits(1180));u.reg_write(a.UC_ARM_REG_S20,bits(2.55))
   u.ctl_remove_cache(0x100000,0xe00000);u.emu_start(resume,0x436f4c,count=1000000)
   alpha=u.mem_read(BLADE+0x10,1)[0];check(alpha==(0 if percent==100 else 255),'native grass fade follows extended visibility')

# Per-rock register hooks: the native projected position must NEVER be changed.
w(0x690a1c,C)
rock_hooks=[('mm_distance_rock_small_hook',0x51828c,0x518290,0x7c),('mm_distance_rock_large_hook',0x534ea0,0x534ea4,0x7c),
 ('mm_distance_bombrock_hook',0x487288,0x48728c,0x67),('mm_distance_hammerrock_hook',0x4876ec,0x4876f0,0xa9),
 ('mm_distance_bombrock_pieces_hook',0x4a8014,0x4a8018,0x67),('mm_distance_hugerock_hook',0x4dbdbc,0x4dbdc0,0x106)]
for name,site,resume,type_id in rock_hooks:
 w(ACTOR,type_id);w(ACTOR+0xf8,bits(3000));scale(250)
 for i,reg in enumerate(regs):u.reg_write(reg,0x12340000+i)
 u.reg_write(a.UC_ARM_REG_R0,ACTOR);u.reg_write(a.UC_ARM_REG_R4,ACTOR);u.reg_write(a.UC_ARM_REG_SP,SP)
 for i,reg in enumerate(sregs):u.reg_write(reg,bits(i+1))
 before=[u.reg_read(reg) for reg in regs];beforefp=[u.reg_read(reg) for reg in sregs]
 u.ctl_remove_cache(0x100000,0xe00000);u.emu_start(sym[name],resume,count=1000000)
 expected=before[:]
 if name=='mm_distance_hugerock_hook':expected[0]=bits(1200)
 check([u.reg_read(reg) for reg in regs]==expected,'rock hook preserves integer registers')
 for i,reg in enumerate(sregs):
  check(u.reg_read(reg)==(bits(1200) if i==0 and name!='mm_distance_hugerock_hook' else beforefp[i]),'rock VFP isolation')
 check(r(ACTOR+0xf8)==bits(3000),'rock physical/projected data unchanged')
 w(site,0xea000000|(((sym[name]-site-8)//4)&0xffffff))
# Run actual native Draw routines through the culling and fade branches. Mock only
# external GPU/material entry points so visibility is observable without a GPU.
submitted=[]
def engine(uc,pc,size,data):
 if pc not in (0x1feab0,0x1f28d8,0x1b670c,0x1b672c,0x1b6740,0x1e4f64,0x1e4c9c,0x5e7b6c,0x1feaa8,0x20aaa8,0x20ecd4):return
 if pc==0x20aaa8:submitted.append(uc.reg_read(a.UC_ARM_REG_R0))
 uc.reg_write(a.UC_ARM_REG_PC,uc.reg_read(a.UC_ARM_REG_LR))
u.hook_add(UC_HOOK_CODE,engine)
for entry,type_id,far in [(0x518270,0x7c,1300.),(0x534e84,0x7c,2250.),(0x48726c,0x67,2300.),(0x4876e0,0xa9,2250.),(0x4a7fe4,0x67,2300.),(0x4dbd88,0x106,4500.)]:
 for percent,visible in ((100,False),(200,True),(100,False)):
  u.mem_write(ACTOR,bytes(0x500));w(ACTOR,type_id)
  for off in (0x17c,0x1f8,0x260,0x264,0x268,0x2c8,0x2cc,0x418):w(ACTOR+off,C+0x60000)
  if entry==0x4a7fe4:w(ACTOR+0x2c4,struct.unpack_from('<I',source,0x4a821c-0x100000)[0])
  if entry==0x4dbd88:w(ACTOR+0x3e0,struct.unpack_from('<I',source,0x4dbf50-0x100000)[0])
  depth=far*1.5;w(ACTOR+0xf8,bits(depth));scale(percent);submitted.clear()
  u.reg_write(a.UC_ARM_REG_R0,ACTOR);u.reg_write(a.UC_ARM_REG_R1,C);u.reg_write(a.UC_ARM_REG_SP,SP);u.reg_write(a.UC_ARM_REG_LR,STOP)
  u.ctl_remove_cache(0x100000,0xe00000);u.emu_start(entry,STOP,count=1000000)
  check(u.reg_read(a.UC_ARM_REG_PC)==STOP,'native rock draw returned')
  check(bool(submitted)==visible,'native rock distant visibility and reset '+hex(entry))
  check(r(ACTOR+0xf8)==bits(depth),'draw never overwrites physical distance')
print('MM_NATIVE_DISTANCE_GRASS_AND_SIX_ROCK_DRAWS_X1_X2_RESET_REGISTERS_NO_FOG_PATCHES_OK')
