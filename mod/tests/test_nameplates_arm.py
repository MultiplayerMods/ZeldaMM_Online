"""Execute the built MM ARM renderer against native-call stubs, including lifecycle guards."""

import json
from pathlib import Path
import struct,subprocess,sys
ROOT=Path(__file__).resolve().parents[1]
import fixture_paths
from unicorn import Uc,UC_ARCH_ARM,UC_MODE_ARM,UC_HOOK_CODE,UC_HOOK_INTR
from unicorn import arm_const as a
from protocol import Pose
import relay_fixture as relay
nm=subprocess.check_output(['C:/devkitPro/devkitARM/bin/arm-none-eabi-nm.exe','-n',str(ROOT/'build/mod.elf')],text=True)
sym={p[-1]:int(p[0],16)for line in nm.splitlines()if len(p:=line.split())==3}
# Copied by whole words: an odd address faults on the console (not in emulators).
if sym['nameplate_template']%4:raise AssertionError('nameplate template must be word-aligned')
manifest=json.loads((ROOT/'dist/EU/Emulator/manifest.json').read_text())
payload_address=int(manifest['payload_address'],16);menus_address=int(manifest['menus_address'],16)
u=Uc(UC_ARCH_ARM,UC_MODE_ARM);u.ctl_set_cpu_model(a.UC_CPU_ARM_1176)
u.mem_map(0x100000,0x1410000);u.mem_write(payload_address,(ROOT/'build/payload.bin').read_bytes());u.mem_map(0x8000000,0x400000)
# The runtime library routines live with the menu code.
u.mem_write(menus_address,(ROOT/'build/menus.bin').read_bytes())
# ...or with ImGui's, which links the C library first (memcpy).
u.mem_write(int(manifest['imgui_address'],16),(ROOT/'build/imgui.bin').read_bytes())
u.mem_write(0xae0000,(ROOT/'build/nameplate-font.bin').read_bytes())
u.reg_write(a.UC_ARM_REG_C13_C0_3,0x8300000)
u.hook_add(UC_HOOK_INTR,lambda cpu,*_:cpu.reg_write(a.UC_ARM_REG_R0,0xffffffff))
u.reg_write(a.UC_ARM_REG_C1_C0_2,0xf<<20);u.reg_write(a.UC_ARM_REG_FPEXC,0x40000000)
C=0x8000000;P=C+0x10000;POSE=C+0x20000;SP=C+0x70000;STOP=SP+0xff00;BUS=0xbc0000;HEAP=C+0x40000
allocs=[];resources=[];models=[];freed=[];drawn=[];released=[]
def w(p,v):u.mem_write(p,struct.pack('<I',v))
def r(p):return struct.unpack('<I',u.mem_read(p,4))[0]
def f(p):return struct.unpack('<f',u.mem_read(p,4))[0]
def check(ok,msg):
 if not ok:raise AssertionError(msg)
def native(uc,pc,size,data):
 r0=uc.reg_read(a.UC_ARM_REG_R0);r1=uc.reg_read(a.UC_ARM_REG_R1)
 value=None
 if pc==0x1ccfbc:value=HEAP
 elif pc==0x1ccfc0:
  value=C+0x100000+len(allocs)*0x30000;allocs.append((value,r1))
 elif pc==0x140678:pass
 elif pc==0x5e1994:resources.append((r0,r1))
 elif pc==0x17d9d4:released.append(r0)
 elif pc==0x1f1bf8:value=C+0x42000
 elif pc==0x1fd904:
  value=C+0x50000+len(models)*0x100;models.append(value)
 elif pc==0x21ac14:pass
 elif pc==0x1ee6c4:freed.append(r1)
 elif pc==0x20aaa8:drawn.append((r0,[f(r0+0x18+i*4) for i in range(12)]))
 else:return
 if value is not None:uc.reg_write(a.UC_ARM_REG_R0,value)
 uc.reg_write(a.UC_ARM_REG_PC,uc.reg_read(a.UC_ARM_REG_LR))
u.hook_add(UC_HOOK_CODE,native);w(HEAP,HEAP+0x100);w(HEAP+0x108,0x1ccfc0)
def call(name,*args):
 u.reg_write(a.UC_ARM_REG_SP,SP);u.reg_write(a.UC_ARM_REG_LR,STOP)
 for reg,v in zip((a.UC_ARM_REG_R0,a.UC_ARM_REG_R1,a.UC_ARM_REG_R2,a.UC_ARM_REG_R3),args):u.reg_write(reg,v)
 for i,v in enumerate(args[4:]):w(SP+i*4,v)
 u.emu_start(sym[name],STOP,count=5000000);check(u.reg_read(a.UC_ARM_REG_PC)==STOP,'bounded return '+name)
def frame(slot,seq=2,epoch=1,maximum=False,bad=False):
 vertices=[(0,0),(256,0),(0,64)];indices=[0,1,2]
 if maximum:vertices=[((i%320)*64,((i//320)%16)*64) for i in range(4096)];indices=[i%4096 for i in range(12288)]
 if bad:indices[0]=len(vertices)
 b=struct.pack('<7I',seq,slot+1,0,epoch,320 if maximum else 4,len(vertices),len(indices))+bytes(52)
 b+=b''.join(struct.pack('<hh',*v) for v in vertices)+bytes((4096-len(vertices))*4)
 b+=struct.pack('<'+'H'*len(indices),*indices)+bytes((12288-len(indices))*2)
 check(len(b)==41040,'name frame ABI');u.mem_write(BUS+24+slot*41040,b)
def pose(form=4,limbs=24):
 w(POSE+Pose.age.offset,form);w(POSE+Pose.limb_count.offset,limbs);w(POSE+Pose.source_epoch.offset,1)
 u.mem_write(POSE+Pose.position_bits.offset,struct.pack('<3f',10,20,30))
def draw(slot=0,context=C,env=C+0x43000):call('mm_nameplates_draw',slot,P,context,env,POSE)
call('mm_nameplates_init');check(r(BUS)==0x314d414e and r(BUS+16)==1,'enabled by default')
u.mem_write(C+0x458,struct.pack('<6f',0,10,0,0,10,100));pose()
for slot in range(3):frame(slot);draw(slot)
check(len(allocs)==6 and len(resources)==3 and len(drawn)==3,'three private labels without shared resource mutation')
check(drawn[-1][1][3]==10 and drawn[-1][1][7]==70 and drawn[-1][1][11]==30,'human anchor uses remote world position')
raw=resources[0][1];check(r(raw+0x20)==4 and r(raw+0x40)==0x48c,'aligned MM v10 vertex/index upload')
for form,limbs,height in [(0,24,95),(1,24,80),(1,2,40),(2,24,75),(3,24,45),(3,4,25),(4,24,50)]:
 pose(form,limbs);draw();check(drawn[-1][1][7]==20+height,'remote form/alternate model height')
check(len(resources)==3,'transformations do not rebuild the font GPU resource')
w(BUS+20,200);draw();check(abs(drawn[-1][1][0]-1.2)<.001,'scale changes without reallocating')
w(BUS+16,0);n=len(drawn);draw();check(len(drawn)==n,'disabled names not submitted')
w(BUS+16,1);w(BUS+12,1);draw();check(len(drawn)==n,'odd control sequence rejected');w(BUS+12,2)
w(POSE+Pose.source_epoch.offset,2);draw();check(len(drawn)==n,'stale name cannot cross player epoch')
frame(0,seq=3,epoch=2);draw();check(len(drawn)==n,'in-flight frame rejected')
frame(0,seq=4,epoch=2);draw();check(len(drawn)==n+1,'fresh epoch restores name')
call('mm_nameplates_remove',0);draw();check(len(resources)==3,'zone cleanup keeps only independent font resources')
u.mem_write(C+0x10458,struct.pack('<6f',0,10,0,0,10,100));draw(context=C+0x10000,env=C+0x44000)
check(len(resources)==3,'new context/environment recreates model only')
n=len(drawn);frame(0,seq=6,epoch=2,bad=True);draw();check(len(drawn)==n,'invalid indices never reach native rendering')
frame(0,seq=8,epoch=2,maximum=True);draw()
check(r(raw+0x20)==12288 and r(raw+4)<=0x468+4096*12+12288*2+4,'maximum geometry stays bounded')
check(len(allocs)==6 and len(released)==1,'geometry replacement releases old GPU manager and reuses CPU storage')
for slot in range(3):call('mm_nameplates_remove',slot)
check(len(models)==len(freed),'all model lifetimes balanced');check(r(0x7e0020)==0,'capture suppression balanced')
print('MM_ARM_NAMES_THREE_SLOTS_FIVE_FORMS_BALL_FLOWER_ZONES_ENVIRONMENT_EPOCH_SCALE_AND_BOUNDS_OK')

# The Hub writes a nickname only; the guest constructs the CMB geometry.
call('mm_relay_gameplay_init');call('modrelay_config_init');call('mm_nameplates_init')
relay.config(u,'profile.session',struct.pack('<i',11))
local_name='Épona'.encode('utf-8')
relay.config(u,'profile.nickname',local_name)
call('modrelay_config_tick');call('mm_relay_gameplay_publish')
check(relay.outgoing(u,relay.NAME).split(b'\0')[0]==local_name,'UTF-8 profile published as name text')
pose();start=len(drawn)
relay.push(u,relay.NAME,'Épona Я'.encode('utf-8').ljust(48,b'\0'))
call('mm_relay_name_for_pose',0,3,1);draw()
check(len(drawn)==start+1 and r(BUS+24+20)>10,'baked Manrope Latin and Cyrillic geometry reaches renderer')
count=len(resources)
w(POSE+Pose.source_epoch.offset,2)
call('mm_relay_name_for_pose',0,3,2);draw()
check(len(drawn)==start+2 and len(resources)==count,'new player epoch reuses unchanged glyph geometry')
call('mm_relay_name_for_pose',0,4,2);draw()
check(len(drawn)==start+2,'a reused peer slot never displays the old nickname')
relay.push(u,relay.NAME,b'\xF0\x9F\x9A\x80'.ljust(48,b'\0'),peer=4)
call('mm_relay_name_for_pose',0,4,2);draw()
check(len(drawn)==start+3,'a valid unsupported UTF-8 glyph uses the bounded fallback')
print('ARM_MODRELAY_NAMES_UTF8_ATLAS_EPOCH_AND_PEER_REUSE_OK')
