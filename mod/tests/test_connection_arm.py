"""Execute the native connection, its APT hook and the lane routing on the built module; no live process access."""
import json,struct,subprocess
from fixture_paths import ROOT,GAME_CODE,read_ips
from unicorn import Uc,UC_ARCH_ARM,UC_MODE_ARM,UC_HOOK_CODE,UC_HOOK_INTR
from unicorn import arm_const as a
u=Uc(UC_ARCH_ARM,UC_MODE_ARM);u.ctl_set_cpu_model(a.UC_CPU_ARM_1176)
u.mem_map(0x100000,0x1410000);u.mem_write(0x100000,(GAME_CODE/'exefs/code.bin').read_bytes())
u.mem_map(0x8000000,0x100000)
patch=(ROOT/'dist/EU/Emulator/0004000000125600/code.ips').read_bytes()
for offset,data in read_ips(patch):u.mem_write(0x100000+offset,data)
nm=subprocess.check_output(['C:/devkitPro/devkitARM/bin/arm-none-eabi-nm.exe','-n',str(ROOT/'build/mod.elf')],text=True)
sym={p[-1]:int(p[0],16)for line in nm.splitlines()if len(p:=line.split())==3}
layout=json.loads((ROOT/'dist/EU/Emulator/layout.json').read_text())
u.reg_write(a.UC_ARM_REG_C1_C0_2,0xf<<20);u.reg_write(a.UC_ARM_REG_FPEXC,0x40000000)
u.reg_write(a.UC_ARM_REG_C13_C0_3,0x8090000)
STOP=0x80ff000;SP=0x80fe000;GFX=0x8001000;APT=0x8002000
CONN=int(json.loads((ROOT/'dist/EU/Emulator/manifest.json').read_text())['connection_address'],16)
POSE=0xcd8000;NAME=0xb60000;CONFIG=0xbe1000
def w(p,v):u.mem_write(p,struct.pack('<I',v&0xffffffff))
def r(p):return struct.unpack('<I',u.mem_read(p,4))[0]
def check(ok,why):
 if not ok:raise AssertionError(why)
def fnv(text):
 h=2166136261
 for c in text.encode():h=((h^c)*16777619)&0xffffffff
 return h

# Thread creation succeeds; every other system call fails, so the keyboard
# reports itself unavailable.
threads=[];svcs=[]
def svc(uc,intno,data):
 number=struct.unpack('<I',uc.mem_read(uc.reg_read(a.UC_ARM_REG_PC)-4,4))[0]&0xffffff
 svcs.append(number)
 if number==8:threads.append(uc.reg_read(a.UC_ARM_REG_R1))
 uc.reg_write(a.UC_ARM_REG_R0,0 if number==8 else 0xffffffff)
svc_hook=u.hook_add(UC_HOOK_INTR,svc)
calls=[]
def native(uc,pc,size,data):
 r0=uc.reg_read(a.UC_ARM_REG_R0)
 if pc==0x1d71ac:calls.append('graphics');uc.reg_write(a.UC_ARM_REG_R0,GFX)
 elif pc==0x131990:calls.append(('finish',r0))
 elif pc==0x129ba0:calls.append(('update',r0))
 elif pc==0x129cf0:calls.append(('validate',r0,uc.reg_read(a.UC_ARM_REG_R1)))
 elif pc==0x2006e4:calls.append(('sound',r0))
 elif pc in(0x123e78,0x124090):calls.append(('apt',pc));uc.emu_stop();return
 else:return
 uc.reg_write(a.UC_ARM_REG_PC,uc.reg_read(a.UC_ARM_REG_LR))
for pc in(0x1d71ac,0x131990,0x129ba0,0x129cf0,0x2006e4,0x123e78,0x124090):u.hook_add(UC_HOOK_CODE,native,begin=pc,end=pc)
def call(pc,*args):
 u.reg_write(a.UC_ARM_REG_SP,SP);u.reg_write(a.UC_ARM_REG_LR,STOP)
 for i,v in enumerate(args):u.reg_write(a.UC_ARM_REG_R0+i,v)
 u.emu_start(sym.get(pc,pc),STOP,count=5_000_000)

# The game's APT thread enters the hook for its parameter callback.
check(struct.unpack('<I',u.mem_read(0x123e74,4))[0]>>24==0xea,'APT callback load branches to the hook')
def apt(active):
 calls.clear();w(CONN,active);w(APT+4,0x1234);u.reg_write(a.UC_ARM_REG_R4,APT)
 u.emu_start(0x123e74,STOP,count=100)
 return calls[-1][1]
check(apt(0)==0x123e78 and u.reg_read(a.UC_ARM_REG_R1)==0x1234,'parameters reach the game normally')
check(apt(1)==0x124090,'parameters left to the keyboard while it runs')
w(CONN,0)

# The game maps all remaining memory as its heap: the keyboard page and the
# SOC buffer are taken off its end before the mapping.
check(struct.unpack('<I',u.mem_read(0x104398,4))[0]>>24==0xea,'heap size branches to the hook')
calls.clear();u.reg_write(a.UC_ARM_REG_R0,0x2000000)
u.hook_add(UC_HOOK_CODE,lambda uc,pc,size,data:uc.emu_stop(),begin=0x10439c,end=0x10439c)
u.emu_start(0x104398,STOP,count=100)
check(u.reg_read(a.UC_ARM_REG_PC)==0x10439c,'heap setup continues natively')
check(u.reg_read(a.UC_ARM_REG_R0)==0x2000000-0x161000 and u.reg_read(a.UC_ARM_REG_R4)==0x2000000-0x181000,
      'heap and its allocator shrink by the reserve')
check(r(CONN+4)==0x8000000+0x2000000-0x161000,'reserved pages start where the heap now ends')

LINK=CONN+12
def link(field):return LINK+layout['link_'+field+'_offset']
call('modrelay_config_init');call('mm_network_init');call('mm_relay_gameplay_init')
TRANSPORT=r(sym['mm_transport'])
check(CONN<TRANSPORT<CONN+0x1000,'transport lives in the connection reserve')
threads.clear()

# The button starts the connection: the next game frame opens the keyboard.
calls.clear();call('mm_menu_toggle_connection')
check(calls==[('sound',0x10007a7)],'confirm sound')
check(r(CONN+8)==1 and r(link('thread')) and r(link('keyboard'))==1,'session ready and keyboard requested')
check(len(threads)==1 and threads[0]==sym['link_thread'],'link thread created')
lanes=[r(TRANSPORT+layout['transport_lanes_offset']+i*layout['transport_lane_size'])for i in range(6)]
check(lanes[:3]==[POSE,NAME,0] and all(lanes[3:]),'pose, name, clock, enemy and song lanes bound')
calls.clear();call('mm_connection_poll')
check(calls==['graphics',('finish',GFX),('update',0x3fff),('validate',0x3fff,1)],'keyboard bracketed like the game\'s own')
check(r(link('keyboard'))==0 and r(link('request'))==0,'cancelled keyboard leaves the link alone')

# The buttons stay during a Hub session, which leaves nothing to connect:
# without the game's Hub, a press does not ask for an address.
call('mm_menu_available');check(u.reg_read(a.UC_ARM_REG_R0)==1,'available without a Hub session')
w(CONFIG+16,1);w(CONFIG+32,fnv('profile.session'));w(CONFIG+52,7)
call('mm_menu_available');check(u.reg_read(a.UC_ARM_REG_R0)==1,'available during a Hub session')
call('mm_menu_toggle_connection')
check(r(link('keyboard'))==0 and r(link('request'))==0,'no connection asked during a Hub session')
w(CONFIG+16,0)

# Lanes follow the transport: shared memory for the Hub, mailboxes on the network.
def outbox(bus):return r(bus+32)
network_pose=r(TRANSPORT+layout['transport_lanes_offset']+4)
network_name=r(TRANSPORT+layout['transport_lanes_offset']+layout['transport_lane_size']+4)
before=outbox(POSE);call('mm_network_unavailable')
check(outbox(POSE)==before+2 and outbox(network_pose)==0x80000001,'Hub mode writes shared memory')
call('mm_menu_label');check(u.reg_read(a.UC_ARM_REG_R0)==1,'Multiplayer face, offline')
w(TRANSPORT+layout['transport_mode_offset'],1);w(TRANSPORT+layout['transport_self_offset'],0x80000005)
call('mm_menu_label');check(u.reg_read(a.UC_ARM_REG_R0)==1,'Multiplayer face, connected too')
before=outbox(POSE);call('mm_network_unavailable')
check(outbox(POSE)==before and outbox(network_pose)==0x80000002,'network mode writes the network mailbox')
call('mm_relay_gameplay_publish')
check(outbox(NAME)==0 and outbox(network_name)==0x80000002,'name published on the network under our own session')

# The in-game Hub edits the custom slot, not the external Hub's nickname
# command. Its accepted name must update the already connected clone too.
import relay_fixture as relay
call('modrelay_config_init') # earlier Hub-session checks temporarily replaced this catalogue
def config_slot(key):
 for i in range(r(CONFIG+16)):
  slot=CONFIG+32+i*68
  if r(slot)==fnv(key):return slot
 raise AssertionError('missing slot '+key)
def published_name():return bytes(u.mem_read(network_name+32+16,48)).split(b'\0',1)[0]
account=bytes(u.mem_read(config_slot('profile.system_nickname')+20,48)).split(b'\0',1)[0]
def choose_name(text):
 relay.config(u,'profile.custom_nickname',text)
 call('modrelay_config_tick')
 call('mm_relay_gameplay_publish')
for text in ('Navi','Épona','Link'*6):
 before=outbox(network_name);choose_name(text.encode('utf8'))
 check(published_name()==text.encode('utf8') and outbox(network_name)==before+2,'connected rename reaches clone: '+text)
 before=outbox(network_name);call('mm_relay_gameplay_publish')
 check(outbox(network_name)==before,'unchanged name is not republished every frame')
choose_name(b'')
check(published_name()==account,'reset to account name reaches connected clone')
# An unavailable mailbox must not consume the pending rename.
binding=TRANSPORT+layout['transport_lanes_offset']+layout['transport_lane_size']+4
w(binding,0);choose_name(b'Tatl');w(binding,network_name)
call('mm_relay_gameplay_publish')
check(published_name()==b'Tatl','failed name publication is retried')
# In memory mode the external Hub supplies the effective name (including
# Steam's name); the console/account slot must not override it.
w(TRANSPORT+layout['transport_mode_offset'],0)
relay.config(u,'profile.session',struct.pack('<i',17))
relay.config(u,'profile.nickname',b'SteamName')
call('modrelay_config_tick');call('mm_relay_gameplay_publish')
check(bytes(u.mem_read(NAME+32+16,48)).split(b'\0',1)[0]==b'SteamName','external Hub name keeps priority in memory mode')
relay.config(u,'profile.session',struct.pack('<i',0));call('modrelay_config_tick')
w(TRANSPORT+layout['transport_mode_offset'],1);call('mm_relay_gameplay_publish')
check(published_name()==b'Tatl','return to native network restores in-game name')

# Painted textures are written back through the game's GSP session.
svcs.clear();w(0x6b0828,0x1234);call('mm_menu_flush',0x14100000,0x4000)
check(svcs==[0x32] and struct.unpack('<5I',u.mem_read(0x8090080,20))==(0x80082,0x14100000,0x4000,0,0xffff8001),
      'GSP FlushDataCache for the painted range')

# Closing the game: the network thread closes an open socket and shuts the
# service down before the game's close routine continues.
SOC,MEMORY=0x77,0x78
native_state=r(TRANSPORT+layout['transport_driver_offset'])
w(native_state+16,SOC);w(native_state+20,MEMORY);w(native_state+24,0x8040000);w(native_state+28,3)
u.mem_write(TRANSPORT+layout['transport_opened_offset'],b'\1')
w(link('exit'),1);w(link('exited'),0)
order=[]
def closing(uc,intno,data):
 number=struct.unpack('<I',uc.mem_read(uc.reg_read(a.UC_ARM_REG_PC)-4,4))[0]&0xffffff
 r0=uc.reg_read(a.UC_ARM_REG_R0)
 if number==0x32:order.append(('request',r0,r(0x8090080)))
 elif number==0x23:order.append(('close',r0))
 elif number==0x0a:order.append('sleep');uc.emu_stop()
 uc.reg_write(a.UC_ARM_REG_R0,0)
u.hook_del(svc_hook);u.hook_add(UC_HOOK_INTR,closing)
u.reg_write(a.UC_ARM_REG_SP,SP);u.reg_write(a.UC_ARM_REG_LR,STOP);u.reg_write(a.UC_ARM_REG_R0,LINK)
u.emu_start(sym['link_thread'],STOP,count=200_000)
check(order[-1]=='sleep' and r(link('exited'))==1,'link thread closes the session, then parks')
check(order.index(('close',MEMORY))<order.index(('request',SOC,0x190000))<order.index(('close',SOC)),
      'socket buffer released, service shut down, then its session closed')
check(('request',SOC,0xb0042)in order and r(native_state+16)==0,'socket closed')

def close_routine(exited):
 w(link('exited'),exited);order.clear();calls.clear()
 u.reg_write(a.UC_ARM_REG_SP,SP);u.reg_write(a.UC_ARM_REG_LR,0x1234)
 for i,v in enumerate((11,22,33)):u.reg_write(a.UC_ARM_REG_R0+i,v)
 u.emu_start(0x1244b0,STOP,count=200_000)
 sleeps=0
 while u.reg_read(a.UC_ARM_REG_PC)!=0x1244b4:
  sleeps+=1;u.emu_start(u.reg_read(a.UC_ARM_REG_PC),STOP,count=200_000)
 check([u.reg_read(a.UC_ARM_REG_R0+i)for i in range(3)]==[11,22,33] and u.reg_read(a.UC_ARM_REG_SP)==SP-40 and
       r(SP-4)==0x1234,'close routine continues with its arguments and frame')
 return sleeps
u.hook_add(UC_HOOK_CODE,lambda uc,pc,size,data:uc.emu_stop(),begin=0x1244b4,end=0x1244b4)
check(struct.unpack('<I',u.mem_read(0x1244b0,4))[0]>>24==0xea,'close routine branches to the hook')
check(close_routine(1)==0,'closed session: no wait')
check(close_routine(0)==50,'stuck network thread: bounded wait')
print('CONNECTION_OK')
