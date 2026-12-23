"""Execute built MM horse capture/render logic with isolated native GPU stubs.
The shared visual fixture supplies independent source/receiver resources; its
allocator returns a stand-in model, so real native allocation is validated in-game.
No running emulator is accessed.
"""
from pathlib import Path
import sys
fixture=Path(__file__).with_name('test_network_arm.py')
sys.path.insert(0,str(fixture.parent))
ns={'__file__':str(fixture),'__name__':'horse_fixture'}
source=fixture.read_text(encoding='utf-8')
exec(source[:source.index('setup();source_before')],ns)
globals().update({k:v for k,v in ns.items() if k not in ('__file__','__name__')})
setup()
H=0x8090000
u.mem_write(H,bytes(0x3000));u.mem_write(H,struct.pack('<HBB',0xd,1,0))
w(H+0x140,0x2b5d84);w(H+0x144,0x35dd9c);w(H+0x24c,SRC)
w(P+0x128,H);w(P+0x11db0,0x800000)
u.mem_write(C+0x9438+4,struct.pack('<H',0x7d))
for res in (CMB,RCMB):w(res+0x208,25);w(res+0x408,2)
frame();frame()
check(bus().local_skeleton.horse_valid==1,'mounted Link publishes an independent horse')
horse=bus().local_skeleton.horse
check(horse.object_id==0x7d and horse.cmb_index==0 and horse.limb_count==25 and horse.material_count==2,'actual Epona archive and pose shape')
p=remote_from_local();send(p);frame()
check(bus().model_count==2,'remote player and horse both submitted, without consuming an accessory slot')
# Dismount immediately stops source horse presence, despite the nearby horse.
w(P+0x11db0,0);frame()
check(bus().local_skeleton.horse_valid==0,'nearby Epona hidden when rider is on foot')
p.seq+=2;p.source_seq+=2;p.horse_valid=0;send(p)
for tick in range(101,111):
    w(BUS+Bus.mod_heartbeat.offset,tick);frame()
check(bus().model_count==1,'received dismount retires only the dedicated horse model')
# A mounted bit without a valid horse parent is insufficient.
w(P+0x11db0,0x800000);w(P+0x128,0);frame()
check(bus().local_skeleton.horse_valid==0,'stale mount flag cannot select a nearby NPC horse')
w(P+0x128,H);frame();frame()
check(bus().local_skeleton.horse_valid==1,'remount resumes horse capture')
# Off-camera updates invoke only the root and skeleton calculators.
w(VT+12,0x5ebfcc);w(SVT+8,0x5edc3c)
calculators=[]
def pure(uc,address,size,_):
 r0=uc.reg_read(a.UC_ARM_REG_R0);r1=uc.reg_read(a.UC_ARM_REG_R1);r3=uc.reg_read(a.UC_ARM_REG_R3)
 if address==0x4fef60:
  xyz=struct.unpack('<3f',uc.mem_read(r3,12));uc.mem_write(r0,struct.pack('<12f',1,0,0,xyz[0],0,1,0,xyz[1],0,0,1,xyz[2]));calculators.append('root');ret()
 elif address==0x5ebfcc:
  uc.mem_write(r0+0x48,bytes(uc.mem_read(r0+0x18,48)));calculators.append('world');ret()
 elif address==0x5edc3c:
  matrix=bytes(uc.mem_read(r1,48))
  for i in range(25):uc.mem_write(FINAL+i*48,matrix)
  calculators.append('bones');ret()
u.hook_add(UC_HOOK_CODE,pure)
f(H+0x24,130);f(H+0x28,20);f(H+0x2c,40);f(H+0x5c,1)
before=bytes(u.mem_read(SRC+0x18,96));old_submits=len(submits)
call('mm_player_begin',P,C)
call('mm_network_horse_updated',H,C)
check(calculators==['root','world','bones'],'off-camera path has no GPU draw or actor/controller replay')
check(bytes(u.mem_read(SRC+0x18,96))==before,'native model root restored after pure capture')
call('mm_network_capture',SRC,1);call('mm_player_end')
check(bus().local_skeleton.horse_valid==1 and bus().local_skeleton.horse.render_matrix[3]==bits(130),'off-camera root and bones published together')
w(P+0x11db0,0);calculators.clear();call('mm_network_horse_updated',H,C)
check(not calculators,'dismount also blocks the update hook before publication')
call('mm_network_reset')
check(bus().local_skeleton.valid==0,'zone teardown invalidates the entire riding pose')
print('ARM_MM_EPONA_MOUNTED_ONLY_RESOURCE_POSE_RENDER_DISMOUNT_REMOUNT_OFF_CAMERA_AND_TEARDOWN_OK')
