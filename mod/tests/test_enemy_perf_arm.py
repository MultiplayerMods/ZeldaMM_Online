"""Bounded game-side cost for a populated room and three remote players.
GPU/audio are mocked by the existing ARM fixture. Counts describe guest CPU
work in that fixture, not a Citra FPS prediction. No running game is accessed.
"""
from pathlib import Path
import sys
p=Path(__file__).with_name('test_enemies_arm.py').resolve();s=p.read_text();ns={'__file__':str(p),'__name__':'perf_fixture'}
sys.path.insert(0,str(p.parent))
exec(s[:s.index('setup();assert')].replace('count=300000','count=10000000'),ns)
from unicorn import UC_HOOK_BLOCK
u=ns['u'];w=ns['w'];h=ns['h'];b=ns['b'];call=ns['call'];CTX=ns['CTX'];ACTOR=ns['ACTOR'];BUS=ns['BUS'];REMOTE=ns['REMOTE'];Snapshot=ns['Snapshot'];c=ns['c'];local=ns['local']
ns['setup']()
for i in range(1,64):
 p=ACTOR+i*0x1000;u.mem_write(p,bytes(u.mem_read(ACTOR,0x1000)));w(p+8,0x42000000+i*0x10000);w(p+0x134,0);w(p-0x1000+0x134,p);call('enemies_spawn',p,CTX)
call('enemies_tick',CTX,ns['PLAYER']);assert local().count==64
counts=[0]
def count(uc,pc,size,data):counts[0]+=size//4
handle=u.hook_add(UC_HOOK_BLOCK,count)
for peers in range(4):
 for i in range(3):
  f=local();f.session=77+i;f.epoch=5;f.ack_session=42;f.ack_epoch=local().epoch;f.seq=2;f.heartbeat=100;f.enabled=int(i<peers)
  u.mem_write(REMOTE+i*c.sizeof(f),bytes(f))
 counts[0]=0;call('enemies_tick',CTX,ns['PLAYER'])
 assert counts[0]<100000, 'enemy tick must stay bounded with 64 enemies and up to 3 peers'
 if peers:assert local().ack_session==77
 if peers>1:assert local().ack_sessions[0]==78
 if peers>2:assert local().ack_sessions[1]==79
 print({'enemies':64,'remote_peers':peers,'ARM_block_instruction_estimate':counts[0]},flush=True)


# A reordered three-peer room still propagates a death and ignores an old-life
# zero after a newer generation, without pairing nearby but distinct spawns.
for i in range(3):
 f=local();f.session=77+i;f.epoch=5;f.ack_session=42;f.ack_epoch=local().epoch;f.seq=4;f.heartbeat=100;f.enabled=1
 if i==0:f.entries[9].health=0
 if i==1:f.entries[25].generation=2
 if i==2:f.entries[25].health=0
 ordered=[ns["Entry"].from_buffer_copy(bytes(e)) for e in f.entries[:f.count]][::-1]
 for j,e in enumerate(ordered):f.entries[j]=e
 u.mem_write(REMOTE+i*c.sizeof(f),bytes(f))
call('enemies_tick',CTX,ns['PLAYER'])
assert local().entries[9].health==0 and u.mem_read(ACTOR+9*0x1000+0xbb,1)==b'\0'
assert local().entries[8].health==1 and local().entries[10].health==1
assert local().entries[25].generation==2 and local().entries[25].health==1
assert u.mem_read(ACTOR+25*0x1000+0xbb,1)==b'\1'
assert ns['r'](BUS+18760)==1,'exactly one native death across three peers'
print('ARM_MM_64_ENEMIES_THREE_PEERS_INDEXED_COST_AND_NATIVE_MINIMA_OK')
