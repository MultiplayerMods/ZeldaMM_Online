"""Built MM ARM ledger and actual ChuChu fatal setup; no emulator access."""
from pathlib import Path
import ctypes as c,struct,subprocess,sys
ROOT=Path(__file__).resolve().parents[1]
from fixture_paths import GAME_CODE,read_ips
from unicorn import Uc,UC_ARCH_ARM,UC_MODE_ARM,UC_HOOK_CODE,UC_HOOK_INTR
from unicorn import arm_const as a
from protocol import Bus
import relay_fixture as relay
class Entry(c.Structure):
 _fields_=[('type',c.c_uint32),('params',c.c_uint32),('pos',c.c_uint32*3),('rot',c.c_uint32*2),('health',c.c_uint32),('generation',c.c_uint32)]
class Snapshot(c.Structure):
 _fields_=[(k,c.c_uint32)for k in 'seq enabled scene room age epoch session ack_session ack_epoch count status heartbeat'.split()]+[('selection',c.c_uint32*2),('catalog_version',c.c_uint32),('ack_sessions',c.c_uint32*2),('ack_epochs',c.c_uint32*2),('entries',Entry*128)]
assert c.sizeof(Snapshot)==4684
u=Uc(UC_ARCH_ARM,UC_MODE_ARM);u.ctl_set_cpu_model(a.UC_CPU_ARM_1176)
u.mem_map(0x100000,0x1410000);u.mem_write(0x100000,(GAME_CODE/'exefs/code.bin').read_bytes());u.mem_map(0x8000000,0x100000)
patch=(ROOT/'dist/EU/Emulator/0004000000125600/code.ips').read_bytes()
for offset,data in read_ips(patch):u.mem_write(0x100000+offset,data)
nm=subprocess.check_output(['C:/devkitPro/devkitARM/bin/arm-none-eabi-nm.exe','-n',str(ROOT/'build/mod.elf')],text=True)
sym={p[-1]:int(p[0],16)for line in nm.splitlines()if len(p:=line.split())==3}
u.mem_map(0x8300000,0x1000)
u.reg_write(a.UC_ARM_REG_C13_C0_3,0x8300000)
u.hook_add(UC_HOOK_INTR,lambda cpu,*_:cpu.reg_write(a.UC_ARM_REG_R0,0xffffffff))
u.reg_write(a.UC_ARM_REG_C1_C0_2,0xf<<20);u.reg_write(a.UC_ARM_REG_FPEXC,0x40000000)
CTX=0x8000000;PLAYER=0x8020000;ACTOR=0x8040000;SP=0x80fe000;STOP=0x80ff000;BUS=0xb50000;REMOTE=BUS+20+c.sizeof(Snapshot);gameplay=True;calls=[]
def w(p,v):u.mem_write(p,struct.pack('<I',v&0xffffffff))
def h(p,v):u.mem_write(p,struct.pack('<H',v&65535))
def b(p,v):u.mem_write(p,bytes([v]))
def r(p):return struct.unpack('<I',u.mem_read(p,4))[0]
def hook(uc,pc,size,data):
 if pc==sym['mm_time_gameplay']:
  uc.reg_write(a.UC_ARM_REG_R0,int(gameplay));uc.reg_write(a.UC_ARM_REG_PC,uc.reg_read(a.UC_ARM_REG_LR))
 # Rendering/audio/effect emission are deliberately outside this CPU fixture.
 # The fatal setup itself (37b37c) executes from the original game binary.
 elif pc in (0x389ac0,0x51e214,0x21e30c,0x20a8f8,0x2294a8,0x229470,0x1de2fc,0x22cfd4,0x15e998,0x500ba4,0x226210,0x5153c8,0x51689c,0x50f3f0,0x513b6c,0x23b020,0x299fec,0x219568,0x224f88,0x218628,0x48ad90,0x3f05c8,0x240dd4,0x48e6f8,0x26f5e8,0x20edf8,0x4124c0,0x211734,0x21d460,0x1feab0,0x377fa0,0x1dc2f0,0x28a454,0x548a7c,0x2f67bc,0x2f75c4,0x2f76f0,0x2f7640,0x2f64e0,0x2f77c0,0x512a44,0x472448,0x2f4af8,0x226218,0x2f7760,0x1f3d78,0x4ab6c8,0x494bd4):
  calls.append(pc);uc.reg_write(a.UC_ARM_REG_S0,0);uc.reg_write(a.UC_ARM_REG_R0,0);uc.reg_write(a.UC_ARM_REG_PC,uc.reg_read(a.UC_ARM_REG_LR))
u.hook_add(UC_HOOK_CODE,hook)
def call(name,*args):
 u.reg_write(a.UC_ARM_REG_SP,SP);u.reg_write(a.UC_ARM_REG_LR,STOP)
 for i,v in enumerate(args):u.reg_write(a.UC_ARM_REG_R0+i,v)
 u.emu_start(sym[name],STOP,count=300000)
 assert u.reg_read(a.UC_ARM_REG_PC)==STOP,name+' returned'
def local():return Snapshot.from_buffer_copy(u.mem_read(BUS+20,c.sizeof(Snapshot)))
def setup(room=0):
 global gameplay
 gameplay=True;u.mem_write(CTX,bytes(0x60000));u.mem_write(BUS,bytes(0x8000));call('enemies_init')
 w(BUS+0,1);w(BUS+4,42);w(BUS+16,2);w(0xa00000+Bus.mod_heartbeat.offset,100)
 h(CTX+0x148,0x2d);b(CTX+0xc260,room);w(CTX+0x20dc,PLAYER)
 h(ACTOR,0xe6);b(ACTOR+2,5);b(ACTOR+3,room);h(ACTOR+0x1c,1);w(ACTOR+0x148,0x657768+0xe6*32)
 for i,v in enumerate([0x41200000,0x41a00000,0x41f00000]):w(ACTOR+8+i*4,v)
 b(ACTOR+0xbb,1);w(ACTOR+0x140,0x401d14);w(CTX+0x2100,ACTOR)
 call('enemies_spawn',ACTOR,CTX);call('enemies_tick',CTX,PLAYER)
def remote(health=0,ack=True):
 f=local();f.session=77;f.epoch=5;f.ack_session=42 if ack else 0;f.ack_epoch=local().epoch
 f.entries[0].health=health;f.seq=2;f.heartbeat=100;u.mem_write(REMOTE,bytes(f));return f
setup();assert local().count==1 and local().entries[0].health==1
remote(ack=False);call('enemies_tick',CTX,PLAYER);assert u.mem_read(ACTOR+0xbb,1)==b'\x01','epoch handshake required'
remote();gameplay=False;call('enemies_tick',CTX,PLAYER);assert u.mem_read(ACTOR+0xbb,1)==b'\x01','pause defers write/death'
gameplay=True;call('enemies_tick',CTX,PLAYER)
assert u.mem_read(ACTOR+0xbb,1)==b'\0' and r(ACTOR+0x1f8)==0x278b18,'native ChuChu death prepared'
assert r(BUS+18760)==1,'exactly one fatal transition'
call('enemies_tick',CTX,PLAYER);assert r(BUS+18760)==1,'no duplicate death'
# Native respawn starts a new life. Old zero-HP snapshots cannot kill it.
b(ACTOR+0xbb,1);call('enemies_tick',CTX,PLAYER)
assert local().entries[0].generation==2 and u.mem_read(ACTOR+0xbb,1)==b'\x01'
for _ in range(5):call('enemies_tick',CTX,PLAYER)
assert r(BUS+18760)==1 and u.mem_read(ACTOR+0xbb,1)==b'\x01','no spawn-kill loop'
# A second kill applies to generation 2 and kills the new life normally.
remote();call('enemies_tick',CTX,PLAYER);assert r(BUS+18760)==2 and u.mem_read(ACTOR+0xbb,1)==b'\0'
# Peer respawned ahead of us: our old corpse cannot contribute zero HP.
f=remote(health=1);f.entries[0].generation=3;u.mem_write(REMOTE,bytes(f))
call('enemies_tick',CTX,PLAYER);assert local().entries[0].generation==3 and local().entries[0].health==1
call('enemies_tick',CTX,PLAYER);assert local().entries[0].health==1,'older corpse is neutral'
b(ACTOR+0xbb,1);call('enemies_tick',CTX,PLAYER)
assert local().entries[0].generation==3 and local().entries[0].health==1,'delayed respawn joins existing life'
remote();call('enemies_tick',CTX,PLAYER);assert r(BUS+18760)==3,'third life can be killed again'
# Complete scene teardown discards tombstones even when context/scene are reused.
old=bytes(u.mem_read(REMOTE,c.sizeof(Snapshot)));call('enemies_reset');b(ACTOR+0xbb,1)
call('enemies_spawn',ACTOR,CTX);call('enemies_tick',CTX,PLAYER)
assert local().entries[0].health==1 and u.mem_read(ACTOR+0xbb,1)==b'\x01','old visit ACK cannot kill respawn'
# Peer already dead when we arrive: after acknowledging our new visit it applies.
remote();call('enemies_tick',CTX,PLAYER);assert u.mem_read(ACTOR+0xbb,1)==b'\0','late join inherits death'
setup();remote();w(BUS+8,0);call('enemies_tick',CTX,PLAYER);assert u.mem_read(ACTOR+0xbb,1)==b'\x01','per-type opt out'
setup();remote();w(REMOTE+44,50);call('enemies_tick',CTX,PLAYER);assert u.mem_read(ACTOR+0xbb,1)==b'\x01','expired remote ignored'
setup();remote();w(REMOTE,3);call('enemies_tick',CTX,PLAYER);assert u.mem_read(ACTOR+0xbb,1)==b'\x01','torn frame ignored'
# Recreated actors at the same spawn reuse the ledger slot, without ambiguity.
setup();b(ACTOR+0xbb,0);call('enemies_kill',ACTOR);b(ACTOR+0xbb,1)
call('enemies_spawn',ACTOR,CTX);call('enemies_tick',CTX,PLAYER)
assert local().count==1 and local().status==0 and local().entries[0].generation==2
assert local().entries[0].health==1,'replacement actor gets fresh health'
# Each selectable entry must prepare a native fatal/hurt state, not just HP=0.
# Shared graphics/math helpers are stubbed; native fatal setup routines run.
for kind,offset,state in [(0xe6,0x1f8,0x278b18),(0xb,0x9d4,0x554ce8),
    (0xc,0x764,0x279130),(0x12,0x694,0x54e818),(0x29,0x3d0,0x279aa4),
    (0xa,0x288,0x279888),(0x33,0x55c,0x5538fc),(0x3c,0xa08,0x328978),
    (0x1a5,0x620,0x3a03f8)]:
 setup();h(ACTOR,kind);b(ACTOR+0xbb,0);call('mm_enemy_die',kind,ACTOR,CTX)
 assert u.reg_read(a.UC_ARM_REG_R0)==1 and r(ACTOR+offset)==state,hex(kind)+' fatal state'
setup();b(ACTOR+0xbb,0);b(ACTOR+0x1fe,10);call('mm_enemy_die',0xe6,ACTOR,CTX)
assert u.mem_read(ACTOR+0x1fe,1)==b'\0' and r(ACTOR+0x1f8)==0x278b18,'frozen ChuChu thaws before dying'
# Some corpses move from enemy category 5 to prop category 6 before destruction.
setup();b(ACTOR+0xbb,0);b(ACTOR+2,6);w(CTX+0x2100,0);w(CTX+0x210c,ACTOR)
call('enemies_tick',CTX,PLAYER);assert local().count==1 and local().entries[0].health==0,'category change retains corpse'
# Destruction can happen between two game ticks: capture a last zero HP before
# the actor is unlinked/freed, then retain only its value-only tombstone.
setup();b(ACTOR+0xbb,0);call('enemies_kill',ACTOR);w(CTX+0x2100,0)
call('enemies_tick',CTX,PLAYER);assert local().count==1 and local().entries[0].health==0
print('ARM_MM_ENEMIES_NATIVE_CHUCHU_DEATH_PAUSE_EPOCH_LATE_JOIN_RESPAWN_SELECTION_EXPIRY_OK')

# Native transitions added with catalogue 2. Verify real ARM writes and the
# game-owned action callback, with only audio/graphics utilities substituted.
for kind,offset,state in [
 (0x08,0x8a0,0x278a50),(0x13,0x698,0x278f64),(0x18,0xaa4,0x277628),
 (0x21,0x700,0x51e568),(0x28,0x724,0x2778f8),(0x30,0x698,0x279d54),
 (0x31,0x55c,0x554bc0),(0x38,0x4f4,0x54dad0),(0x4c,0x3d0,0x5554fc),
 (0x51,0x1f8,0x52f338),(0x64,0x1f8,0x52d13c),(0x9f,0xcfc,0x553c80),
 (0xa3,0x5c4,0x54e5d8),(0xb1,0xbdc,0x54f518),(0xe7,0x62c,0x27a8ac),
 (0xf0,0x328,0x54eae8),(0xf6,0x1f8,0x54dbf8),(0xff,0x5b0,0x54e278),
 (0x119,0x424,0x551714),(0x11c,0xc1c,0x27adc0),(0x13d,0xa40,0x335d30),
 (0x14e,0xca0,0x54e6e0),(0x162,0x55c,0x54fa40),(0x176,0x7c4,0x279244),
 (0x178,0x284,0x27a524),(0x183,0x28c,0x278068),(0x193,0x618,0x2c22ac),
 (0x197,0x7cc,0x27881c),(0x1a1,0x348,0x364a90),(0x1c4,0x2dc,0x3a4bcc),
 (0x1f5,0x614,0x2eb8e8),(0x220,0x924,0x550bf8),
 (0x07,0xb0c,0x3e753c),(0x36,0x8cac,0x3e6360),(0x4b,0x284,0x3e6b00),
 (0x5d,0xe78,0x3e5f28),(0xb8,0x157c,0x37c424),(0xba,0x10bc,0x5533d4),
 (0xcd,0x1f8,0x539428),(0xce,0x5d8,0x551910),(0xcf,0x220,0x2ca6e0),
 (0xf8,0x1b30,0x27814c),(0x11a,0x65ac,0x37c534),(0x16e,0x288,0x3e70a4),
 (0x1cd,0x488,0x2793fc),(0x1ce,0x6b4,0x279594),(0x21e,0xb70,0x54dd50)]:
 setup();h(ACTOR,kind);h(ACTOR+0x1c,0);b(ACTOR+0xbb,0);b(0x6b0a3c,1)
 try:call('mm_enemy_die',kind,ACTOR,CTX)
 except Exception as error:raise RuntimeError(f'type {kind:x}, PC {u.reg_read(a.UC_ARM_REG_PC):x}') from error
 assert u.reg_read(a.UC_ARM_REG_R0)==1 and r(ACTOR+offset)==state,(hex(kind),hex(r(ACTOR+offset)),hex(state))
# Gameplay safety: actors that swallow or grab Link keep their native state
# until the player is released; no fabricated hit/attacker pointer is required.
for kind in [0x51,0x162,0x13d]:
 setup();b(ACTOR+0xbb,0);w(PLAYER+0x128,ACTOR)
 call('mm_enemy_die',kind,ACTOR,CTX);assert u.reg_read(a.UC_ARM_REG_R0)==0
# No boss transition is entered without the real arena owner/partner.
for kind in [0xcb,0xcc]:
 setup();b(ACTOR+0xbb,0);h(ACTOR+0x1c,0x23)
 call('mm_enemy_die',kind,ACTOR,CTX);assert u.reg_read(a.UC_ARM_REG_R0)==0
for form in [20,30]:
 setup();b(ACTOR+0xbb,0);h(ACTOR+0x1c,form)
 call('mm_enemy_die',0xd1,ACTOR,CTX);assert u.reg_read(a.UC_ARM_REG_R0)==1 and u.mem_read(ACTOR+0x1fc,1)==b'\1'
setup();b(ACTOR+0xbb,0);h(ACTOR+0x1c,10);call('mm_enemy_die',0xd1,ACTOR,CTX)
assert r(ACTOR+0x1f8)==0x37e130,'Mask uses its native fatal hurt path'
# Virtual health: no-HP enemies are alive even when the unused Actor HP is 0.
for kind,offset,dead in [(0x38,0x4f4,0x54dad0),(0x4c,0x3d0,0x5554fc),(0x162,0x55c,0x54fa40)]:
 setup();b(ACTOR+0xbb,0);w(ACTOR+offset,0)
 call('mm_enemy_health_read',kind,ACTOR,PLAYER);assert r(PLAYER)==1
 w(ACTOR+offset,dead);call('mm_enemy_health_read',kind,ACTOR,PLAYER);assert r(PLAYER)==0
# Swarm health is the number still alive. A minimum burns only the difference.
setup();h(ACTOR+0x1c,3)
for i in range(3):b(ACTOR+0x214+i*0x44+0x24,1)
call('mm_enemy_health_read',0x1cc,ACTOR,PLAYER);assert r(PLAYER)==3
call('mm_enemy_health_write',0x1cc,ACTOR,2)
call('mm_enemy_health_read',0x1cc,ACTOR,PLAYER);assert r(PLAYER)==2
assert u.mem_read(ACTOR+0x238,1)==b'\2' and struct.unpack('<H',u.mem_read(ACTOR+0x23e,2))[0]==12
# A virtual enemy waits until its native resources have finished loading.
setup();call('mm_enemy_health_read',0x190,ACTOR,PLAYER);assert u.reg_read(a.UC_ARM_REG_R0)==0
w(ACTOR+0x140,0x4f4f18);w(ACTOR+0xefc,0x38125c)
call('mm_enemy_health_read',0x190,ACTOR,PLAYER);assert r(PLAYER)==1
b(ACTOR+0xbb,0);call('mm_enemy_die',0x190,ACTOR,CTX)
assert r(ACTOR+0xefc)==0x3bdc1c
call('mm_enemy_health_read',0x190,ACTOR,PLAYER);assert r(PLAYER)==0
print('ARM_MM_EXPANDED_NATIVE_FATAL_PHASES_VIRTUAL_HEALTH_AND_DEFERRED_GRABS_OK')

setup();parent=ACTOR+0x10000;collider=ACTOR+0x12000
h(parent,0x36);h(parent+0x1c,3);w(ACTOR+0x128,parent);w(ACTOR+0x29c,collider);b(ACTOR+0x1fd,1)
call('mm_enemy_health_read',0x37,ACTOR,PLAYER);assert r(PLAYER)==3
call('mm_enemy_health_write',0x37,ACTOR,1)
call('mm_enemy_health_read',0x37,ACTOR,PLAYER);assert r(PLAYER)==1
assert struct.unpack('<H',u.mem_read(parent+0x1c,2))[0]==2,'native bat crowd count updated once'
call('mm_enemy_health_write',0x37,ACTOR,0)
assert struct.unpack('<H',u.mem_read(parent+0x1c,2))[0]==2,'no duplicate parent crowd decrement'
# Category 6 is valid for actual combat Wolfos, but a ranch NPC of the
# whitelisted Alien actor family is still rejected before any health access.
setup();call('enemies_reset');h(ACTOR,0x9f);b(ACTOR+2,6);w(ACTOR+0x148,0x657768+0x9f*32)
w(CTX+0x2100,0);w(CTX+0x210c,ACTOR);w(BUS+8,r(BUS+8)|(1<<24))
call('enemies_spawn',ACTOR,CTX);call('enemies_tick',CTX,PLAYER)
assert local().count==1 and local().entries[0].type==0x9f,'combat actors outside category 5 tracked'
setup();call('enemies_reset');h(ACTOR,0x190);h(ACTOR+0x1c,0x20);w(ACTOR+0x148,0x657768+0x190*32)
call('enemies_spawn',ACTOR,CTX);call('enemies_tick',CTX,PLAYER)
assert local().count==0,'non-alien ranch NPC never registered'
print('ARM_MM_GOMESS_PARTIAL_HEALTH_CATEGORY6_AND_NPC_EXCLUSION_OK')

setup();call('mm_relay_gameplay_init');call('modrelay_config_init')
relay.config(u,'profile.session',struct.pack('<i',42))
relay.config(u,'sync.enemies',struct.pack('<I',1))
call('modrelay_config_tick')
call('enemies_tick',CTX,PLAYER);call('mm_relay_gameplay_publish')
wire=relay.outgoing(u,relay.ENEMY)
assert len(wire)==Snapshot.entries.offset+c.sizeof(Entry),'only live ledger entries enter the relay'
frame=local();frame.entries[0].health=0
frame.ack_session=42;frame.ack_epoch=frame.epoch;frame.session=77
relay.push(u,relay.ENEMY,bytes(frame)[:len(wire)])
call('mm_relay_gameplay_receive');call('enemies_tick',CTX,PLAYER)
assert r(BUS+18760)==1 and r(ACTOR+0x1f8)==0x278b18,'remote ModRelay health reaches native ChuChu death'
b(ACTOR+0xbb,1);call('enemies_tick',CTX,PLAYER)
assert r(BUS+18760)==1 and local().entries[0].generation==2,'old ModRelay snapshot cannot spawn-kill'
relay.config(u,'enemy.chuchu',struct.pack('<I',0));call('modrelay_config_tick')
call('enemies_tick',CTX,PLAYER)
assert not local().count and u.mem_read(ACTOR+0xbb,1)==b'\x01','family checkbox takes effect in the guest'
print('ARM_MODRELAY_ENEMY_CONFIG_SNAPSHOT_RESPAWN_AND_NATIVE_DEATH_OK')

setup();call('enemies_reset');call('mm_relay_gameplay_init');call('modrelay_config_init')
relay.config(u,'profile.session',struct.pack('<i',42));relay.config(u,'sync.enemies',struct.pack('<I',1));call('modrelay_config_tick')
call('enemies_tick',CTX,PLAYER);call('mm_relay_gameplay_publish')
frame=local();frame.entries[0].health=0;frame.ack_session=42;frame.ack_epoch=frame.epoch;frame.session=77
packet=bytes(frame)[:Snapshot.entries.offset+c.sizeof(Entry)]
health_before=u.mem_read(ACTOR+0xbb,1)
relay.config(u,'sync.enemies',struct.pack('<I',0));call('modrelay_config_tick')
for i in range(3):
 relay.push(u,relay.ENEMY,packet);call('mm_relay_gameplay_receive');call('enemies_tick',CTX,PLAYER)
 assert u.mem_read(ACTOR+0xbb,1)==health_before,'enabled peer cannot apply damage when local enemies are disabled'
 w(0xa00000+Bus.mod_heartbeat.offset,104+i*4);call('mm_relay_gameplay_publish')
wire=relay.outgoing(u,relay.ENEMY)
assert len(wire)==Snapshot.entries.offset and struct.unpack_from('<I',wire,4)[0]==0,'disabled publisher sends no enemy health entries'
before=r(relay.ENEMY+32)
w(0xa00000+Bus.mod_heartbeat.offset,140);call('mm_relay_gameplay_publish')
assert r(relay.ENEMY+32)==before,'disabled enemy publisher stops after cancellation'
print('ARM_MM_ENEMY_LOCAL_OPT_OUT_BLOCKS_REMOTE_AND_PUBLICATION_OK')
