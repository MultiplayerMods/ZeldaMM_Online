"""Execute patched EUR0 clock gates and ARM trampolines; no live process access."""
import struct,subprocess,json
import ctypes
from fixture_paths import ROOT,GAME_CODE,read_ips
from unicorn import Uc,UC_ARCH_ARM,UC_MODE_ARM,UC_HOOK_CODE,UC_HOOK_INTR
from unicorn import arm_const as a
from protocol import Bus
import relay_fixture as relay
u=Uc(UC_ARCH_ARM,UC_MODE_ARM);u.ctl_set_cpu_model(a.UC_CPU_ARM_1176)
u.mem_map(0x100000,0x1410000);u.mem_write(0x100000,(GAME_CODE/'exefs/code.bin').read_bytes())
u.mem_map(0x8000000,0x100000)
patch=(ROOT/'dist/EU/Emulator/0004000000125600/code.ips').read_bytes()
for offset,data in read_ips(patch):u.mem_write(0x100000+offset,data)
nm=subprocess.check_output(['C:/devkitPro/devkitARM/bin/arm-none-eabi-nm.exe','-n',str(ROOT/'build/mod.elf')],text=True)
sym={p[-1]:int(p[0],16)for line in nm.splitlines()if len(p:=line.split())==3}
u.mem_map(0x8300000,0x1000)
u.reg_write(a.UC_ARM_REG_C13_C0_3,0x8300000)
u.hook_add(UC_HOOK_INTR,lambda cpu,*_:cpu.reg_write(a.UC_ARM_REG_R0,0xffffffff))
u.reg_write(a.UC_ARM_REG_C1_C0_2,0xf<<20);u.reg_write(a.UC_ARM_REG_FPEXC,0x40000000)
CTX=0x8000000;PLAYER=0x8020000;MSG=0x8030000;STOP=0x80ff000;SP=0x80fe000;BUS=0xa00000

def w(p,v):u.mem_write(p,struct.pack('<I',v&0xffffffff))
def h(p,v):u.mem_write(p,struct.pack('<H',v&65535))
def b(p,v):u.mem_write(p,bytes([v]))
def r(p):return struct.unpack('<I',u.mem_read(p,4))[0]
def rh(p):return struct.unpack('<H',u.mem_read(p,2))[0]
def bits(f):return struct.unpack('<I',struct.pack('<f',f))[0]
def check(ok,why):
 if not ok:raise AssertionError(why)
def hook(uc,pc,size,data):
 if pc==0x183014:uc.reg_write(a.UC_ARM_REG_PC,uc.reg_read(a.UC_ARM_REG_LR))
 elif pc in (0x1c51d0,0x1f3d78,0x1e73d0):
  uc.reg_write(a.UC_ARM_REG_R0,{0x1c51d0:MSG,0x1f3d78:0xffffffff,0x1e73d0:0}[pc]);uc.reg_write(a.UC_ARM_REG_PC,uc.reg_read(a.UC_ARM_REG_LR))
 elif pc==0x172aa8:uc.reg_write(a.UC_ARM_REG_PC,0x172cc4) # omit lighting only, after native clock/copy/night updates
u.hook_add(UC_HOOK_CODE,hook)
def call(pc,*args):
 u.reg_write(a.UC_ARM_REG_SP,SP);u.reg_write(a.UC_ARM_REG_LR,STOP)
 for i,v in enumerate(args):u.reg_write(a.UC_ARM_REG_R0+i,v)
 u.emu_start(sym.get(pc,pc),STOP,count=150000)
 check(u.reg_read(a.UC_ARM_REG_PC)==STOP,'hook returns normally')
def target(day=2,time=0x8000,enabled=1,seq=2,hb=100):
 u.mem_write(BUS+Bus.time_target.offset,struct.pack('<5I',seq,enabled,day,time,hb))
def setup(time=0x8000,base=2,extra=0):
 call('modrelay_config_init');relay.config(u,'sync.time',struct.pack('<I',1))
 u.mem_write(CTX,bytes(0x20000));u.mem_write(PLAYER,bytes(0x13000));u.mem_write(BUS,bytes(ctypes.sizeof(Bus)))
 w(0x690a1c,CTX);w(CTX+0x20dc,PLAYER);b(PLAYER+2,2);w(MSG+0x2c,MSG+0x1000);h(MSG+0x13f4,0)
 w(0x66889c,0x7892d0);h(0x789302,base);w(0x7751e8,extra);w(0x7751ec,1)
 h(0x7751f8,time);h(0x77887a,time);h(0x778878,65535);h(0x788938,time)
 b(0x688654,0);w(0x7887f4,0);w(BUS+Bus.mod_heartbeat.offset,100)
 w(CTX+0x138,42);target();call('mm_time_init')
def tick(pointer=None):
 w(SP,CTX+0x86ac if pointer is None else pointer)
 call(0x17281c,CTX,CTX+0x86b0,CTX+0xa88,CTX+0x8020)
def clock():return struct.unpack('<8I',u.mem_read(BUS+Bus.clock.offset,32))
setup();tick();check(rh(0x7751f8)==0x8010 and rh(0x77887a)==0x8010,'accelerated native clock and schedule copy')
check(clock()[1]==1 and clock()[6]==1 and clock()[7]==16,'coherent active clock published')
check(rh(0x789302)==2 and r(0x7751e8)==0 and r(0x7751ec)==1,'native speed/day never overwritten')
u.reg_write(a.UC_ARM_REG_S0,bits(2));u.reg_write(a.UC_ARM_REG_R1,0x12345678)
# Stop immediately after the NPC trampoline, before running its path algorithm.
u.reg_write(a.UC_ARM_REG_SP,SP);u.reg_write(a.UC_ARM_REG_LR,STOP)
u.reg_write(a.UC_ARM_REG_SP,SP-52)
u.emu_start(0x3168fc,0x316900,count=150000)
check(u.reg_read(a.UC_ARM_REG_S0)==bits(16) and u.reg_read(a.UC_ARM_REG_R4)==0x12345678,'NPC schedule speed follows accelerated step and displaced instruction executes')
for flag,width in [(0xaac,2),(0x268c,1),(0xc529,1),(0xc85a,1),(0x86ac,2)]:
 setup();tick();(h if width==2 else b)(CTX+flag,1);before=rh(0x7751f8);tick()
 check(rh(0x7751f8)==before and not clock()[1] and not clock()[6],f'native gate {flag:x} suspends and clears catchup')
setup();w(SP+0x100,1);tick(SP+0x100);check(rh(0x7751f8)==0x8000,'fifth stack argument forwarded by wrapper')
setup();h(MSG+0x13f4,0xf7);tick();check(rh(0x7751f8)==0x8002 and not clock()[1],'native message exception remains native; no online acceleration')
for kw in [dict(enabled=0),dict(seq=3),dict(hb=0),dict(day=4),dict(time=65536),dict(day=1,time=0x7000)]:
 setup();target(**kw);tick();check(rh(0x7751f8)==0x8002 and not clock()[6],f'invalid/stale/disabled/earlier peer {kw} rejected')
setup(base=0,extra=-1);tick();check(rh(0x7751f8)==0x8000 and not clock()[1],'native frozen zone remains frozen')
setup(extra=-1);tick();check(rh(0x7751f8)==0x8010 and r(0x7751e8)==0xffffffff,'inverted song preserved while catching up')
setup(time=0x3fff);tick();check(rh(0x7751f8)==0x4000,'exact dawn reached for native day timer')
setup(time=0xffff);tick();check(rh(0x7751f8)==0 and r(0x7751ec)==1,'midnight wraps without changing native day')
setup();target(day=1,time=0x8000+456);tick();check(clock()[7]==16,'far target starts at x8')
target(day=1,time=rh(0x7751f8)+300);tick();check(clock()[7]==16,'fast tier retained while approaching')
target(day=1,time=rh(0x7751f8)+227);tick();check(clock()[7]==8,'five-minute approach returns to x4')
target(day=1,time=rh(0x7751f8)+300);tick()
# Minute boundaries may limit the step below the selected maximum.
check(0<clock()[7]<=8,'near tier does not oscillate back to x8')
setup();target(day=1,time=0x8000+140);tick();check(not clock()[6],'no hysteresis start inside dead band')
setup();tick();target(day=1,time=rh(0x7751f8)+45);tick();check(not clock()[6] and clock()[7]==2,'catchup stops at one minute')
setup();tick();target(day=1,time=rh(0x7751f8)+140);tick()
check(clock()[6] and clock()[7]>2,'catchup continues below five-minute start threshold')
target(seq=3);tick();check(clock()[6] and clock()[7]>2,'overlapping network write retains hysteresis and last coherent target')
w(BUS+Bus.mod_heartbeat.offset,131);tick();check(not clock()[6] and clock()[7]==2,'cached command expires even if writer remains odd')
setup();tick();target(day=1,time=rh(0x7751f8)+140);tick();target(enabled=0);tick()
check(clock()[7]==2 and not clock()[6],'coherent disable overrides cached target immediately')
setup();target(day=1,time=0x8000+400)
for frame in range(200):
 if 0x8000+400-rh(0x7751f8)<=45:break
 tick()
check(43<=0x8000+400-rh(0x7751f8)<=45,'actual ARM catchup reaches one minute despite crossing start threshold')
tick();check(not clock()[6],'ARM catchup stops after reaching one minute')
setup();tick();target(enabled=0);tick();check(clock()[7]==2 and not clock()[6],'disabled catchup returns control on next native tick')
setup();remote=0x8000+1000;steps=[]
for frame in range(500):
 target(day=1,time=remote);tick();steps.append(clock()[7])
 if not clock()[6]:break
 remote+=2
check(not clock()[6] and 16 in steps and 8 in steps and steps[-1]==2,'moving target converges through x8, x4 and native')
check(remote-rh(0x7751f8)<=45,'adaptive catchup reaches one minute with a moving peer')
print('ARM_NATIVE_CLOCK_GATES_TRAMPOLINES_COPIES_NPC_DAWN_MIDNIGHT_AND_CLEANUP_OK')

setup();call('mm_relay_gameplay_init');call('modrelay_config_init')
relay.config(u,'profile.session',struct.pack('<i',42))
relay.config(u,'sync.time',struct.pack('<I',1))
relay.push(u,relay.CLOCK,struct.pack('<6I',2,0x7000,0,0,0,1))
tick()
check(rh(0x7751f8)==0x8010,'remote clock enters native catch-up through ModRelay')
clock_frame=struct.unpack('<6I',relay.outgoing(u,relay.CLOCK))
check(clock_frame==(1,0x8010,0,0,0,1),'native clock and cycle published through ModRelay')
relay.push(u,relay.CLOCK,struct.pack('<6I',2,0x7000,7,9,3,1))
tick()
check(clock()[6] and rh(0x7751f8)>0x8012,'different rewind cycle no longer blocks day/time catch-up')
beat=r(BUS+Bus.mod_heartbeat.offset)
for step in range(1,5):w(BUS+Bus.mod_heartbeat.offset,beat+step);relay.push(u,relay.CLOCK,struct.pack('<6I',2,0x7000,7,9,3,1));tick()
check(struct.unpack('<6I',relay.outgoing(u,relay.CLOCK))[2:5]==(0,0,0),'clock catch-up never adopts a remote song cycle')
# The obsolete force action is absent from both the native configuration and
# the shared JSON UI used by Hub.dll and the in-game Hub.
force_hash=2166136261
for byte in b'sync.time_force':force_hash=((force_hash^byte)*16777619)&0xffffffff
check(all(r(relay.CONFIG+32+i*68)!=force_hash for i in range(r(relay.CONFIG+16))),'force action removed from configuration')
profile=json.loads((ROOT.parent/'mod.json').read_text(encoding='utf-8-sig'))
check('sync.time_force' not in json.dumps(profile),'force button removed from both Hub interfaces')
relay.config(u,'sync.time',struct.pack('<I',0));tick()
check(not clock()[6],'changing the Hub time setting restores the native rate')
print('ARM_MODRELAY_DAY_TIME_SYNC_WITHOUT_CYCLE_BARRIER_OR_FORCE_BUTTON_OK')

# An enabled peer cannot override the receiver's local opt-out.
start=rh(0x7751f8)
for i in range(5):
 w(BUS+Bus.mod_heartbeat.offset,beat+20+i)
 relay.push(u,relay.CLOCK,struct.pack('<6I',3,0x9000,7,9,3,1))
 tick()
 check(not clock()[6] and rh(0x7751f8)==((start+2*(i+1))&65535),'peer cannot enable the local time option')
print('ARM_MM_DISABLED_RECEIVER_IGNORES_FRESH_ENABLED_PEER_OK')
# A coherent old target must not override an opt-out during a concurrent
# mailbox write. This exercises the native application gate, not the relay.
u.mem_write(0x7ff000+28,struct.pack('<5I',2,1,3,0xf000,r(BUS+Bus.mod_heartbeat.offset)))
w(BUS+Bus.time_target.offset,3)
before=rh(0x7751f8);call('mm_time_advance',CTX)
check(rh(0x7751f8)==((before+2)&65535) and not r(0x7ff000+12),'cached target cannot bypass disabled option')
print('ARM_MM_DISABLED_OPTION_BLOCKS_CACHED_TARGET_DURING_WRITE_OK')

check(relay.outgoing(u,relay.CLOCK)==bytes(24),'disabled sender publishes only an empty cancellation')
before=r(relay.CLOCK+32)
for i in range(5):
 w(BUS+Bus.mod_heartbeat.offset,beat+80+i*4);call('mm_relay_gameplay_publish')
check(r(relay.CLOCK+32)==before,'disabled sender stops clock publication after cancellation')
print('ARM_MM_DISABLED_TIME_PUBLISHER_STOPS_SENDING_CLOCK_DATA_OK')

for sender in (0,1):
 for accepting in (0,1):
  setup();call('mm_relay_gameplay_init');call('modrelay_config_init')
  relay.config(u,'profile.session',struct.pack('<i',42));relay.config(u,'sync.time',struct.pack('<I',accepting))
  payload=struct.pack('<6I',2,0x7000,0,0,0,1) if sender else bytes(24)
  relay.push(u,relay.CLOCK,payload);tick()
  check(bool(clock()[6])==bool(sender and accepting),'both MM peers must enable clock synchronization')
print('ARM_MM_TIME_FOUR_SOURCE_RECEIVER_OPTION_COMBINATIONS_OK')

# A later day wins even if an earlier day has a numerically later hour;
# every peer may have different legacy cycle metadata.
setup();call('mm_relay_gameplay_init');call('modrelay_config_init')
relay.config(u,'profile.session',struct.pack('<i',42));relay.config(u,'sync.time',struct.pack('<I',1))
relay.push(u,relay.CLOCK,struct.pack('<6I',2,0xf000,1,2,3,1),peer=3,slot=1)
relay.push(u,relay.CLOCK,struct.pack('<6I',3,0x5000,4,5,6,1),peer=4,slot=2)
tick()
check(r(BUS+Bus.time_target.offset+8)==3 and r(BUS+Bus.time_target.offset+12)==0x5000,'day and time alone choose the most advanced peer')
check(clock()[6],'a later day from another cycle starts native catch-up')
print('ARM_MM_LATEST_DAY_AND_TIME_ACROSS_DIFFERENT_CYCLES_OK')

# Check the publisher directly with a deliberately stale valid clock. Menus
# can stop native clock updates before the transport stops being serviced.
for label,address,width in [('cutscene',CTX+0xaac,2),('pause',CTX+0xc529,1),
                            ('transition',CTX+0xc85a,1),('message',MSG+0x13f4,2),
                            ('no gameplay context',0x690a1c,4)]:
 setup();call('mm_relay_gameplay_init');call('modrelay_config_init')
 relay.config(u,'profile.session',struct.pack('<i',42));relay.config(u,'sync.time',struct.pack('<I',1))
 tick()
 check(struct.unpack('<6I',relay.outgoing(u,relay.CLOCK))[-1]==1,label+' starts with an active clock')
 (h if width==2 else b if width==1 else w)(address,1 if width!=4 else 0)
 w(BUS+Bus.mod_heartbeat.offset,104);call('mm_relay_gameplay_publish')
 check(relay.outgoing(u,relay.CLOCK)==bytes(24),label+' cancels without sending day/time')
 sequence=r(relay.CLOCK+32)
 for beat in (108,112,116):
  w(BUS+Bus.mod_heartbeat.offset,beat);call('mm_relay_gameplay_publish')
 check(r(relay.CLOCK+32)==sequence,label+' stops clock packets while outside gameplay')
 (h if width==2 else b if width==1 else w)(address,0 if width!=4 else CTX)
 w(BUS+Bus.mod_heartbeat.offset,120);tick()
 check(struct.unpack('<6I',relay.outgoing(u,relay.CLOCK))[-1]==1,label+' resumes publication in gameplay')
print('ARM_MM_NO_DAY_TIME_PUBLICATION_IN_PAUSE_CUTSCENE_MESSAGE_OR_TRANSITION_OK')
