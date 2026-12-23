"""Execute committed-song adapters and native confirmation/stone callbacks.
Engine allocation/audio/graphics/save I/O are mocked. No live Citra access.
"""
import runpy,sys,struct
from pathlib import Path
sys.path.insert(0,str(Path(__file__).parent))
fixture=runpy.run_path(str(Path(__file__).with_name('test_time_arm.py')))
globals().update({k:fixture[k]for k in ['u','a','w','h','b','r','rh','call','setup','CTX','MSG','PLAYER','BUS','SP','STOP','check','sym','bits']})
from unicorn import UC_HOOK_CODE
from protocol import Bus,Song,SongBus,ReceivedSong
import relay_fixture as relay
SB=BUS+Bus.songs.offset;W=MSG+0x1000;STONE=0x8050000
flags=set();spawns=[];next_actor=0x8060000;message_mode=None;events=[]
def ret(uc,value=0):uc.reg_write(a.UC_ARM_REG_R0,value);uc.reg_write(a.UC_ARM_REG_PC,uc.reg_read(a.UC_ARM_REG_LR))
def pop_native(uc,registers,value=0):
 sp=uc.reg_read(a.UC_ARM_REG_SP);saved=struct.unpack('<'+'I'*len(registers),uc.mem_read(sp,4*len(registers)))
 for reg,v in zip(registers,saved):uc.reg_write(reg,v)
 uc.reg_write(a.UC_ARM_REG_SP,sp+4*len(registers));uc.reg_write(a.UC_ARM_REG_R0,value);uc.reg_write(a.UC_ARM_REG_PC,uc.reg_read(a.UC_ARM_REG_LR))
def mock(uc,pc,size,data):
 global next_actor
 if pc==0x220750: # the new wrapper and original displaced push have run
  ctx=uc.reg_read(a.UC_ARM_REG_R1);actor_id=uc.reg_read(a.UC_ARM_REG_R2);sp=uc.reg_read(a.UC_ARM_REG_SP)
  stack=struct.unpack('<4I',uc.mem_read(sp+16,16));params=stack[2]
  xyz=[uc.reg_read(a.UC_ARM_REG_S0+i)for i in range(3)]
  actor=next_actor;next_actor+=0x300;h(actor,actor_id);h(actor+0x1c,params)
  spawns.append((actor_id,params,xyz,stack));pop_native(uc,[a.UC_ARM_REG_R4,a.UC_ARM_REG_R5,a.UC_ARM_REG_R6,a.UC_ARM_REG_LR],actor)
 elif pc==0x606a94:
  # Preserve native callback stack contract; only UI engine itself is omitted.
  check(r(uc.reg_read(a.UC_ARM_REG_SP)+24)==0x12345678,'window fifth stack argument preserved')
  if message_mode is not None:h(CTX+0x8366,message_mode)
  pop_native(uc,[a.UC_ARM_REG_R4,a.UC_ARM_REG_R5,a.UC_ARM_REG_R6,a.UC_ARM_REG_R7,a.UC_ARM_REG_R8,a.UC_ARM_REG_LR])
 elif pc==0x176bc4:ret(uc,int(uc.reg_read(a.UC_ARM_REG_R1)in flags))
 elif pc==0x494bd4:flags.add(uc.reg_read(a.UC_ARM_REG_R1));ret(uc)
 elif pc==0x1b03b4:ret(uc,0x805d000)
 elif pc==0x1691bc:ret(uc,0x805c000)
 elif pc==0x2edc70:ret(uc)
 elif pc in [0x1c5034,0x1af034,0x1ae498,0x1d8c5c,0x1d1a1c,0x20ea14,0x22b728,
             0x1c48ac,0x1c92a8,0x1c9f20,0x1f28e8,0x192008,0x1c135c,0x226210,0x54af94,0x20441c]:
  events.append((pc,uc.reg_read(a.UC_ARM_REG_R0),uc.reg_read(a.UC_ARM_REG_R1),uc.reg_read(a.UC_ARM_REG_R2)));ret(uc)
u.hook_add(UC_HOOK_CODE,mock)
def reset():
 global next_actor,message_mode
 setup();call('mm_song_init');spawns.clear();events.clear();flags.clear();next_actor=0x8060000;message_mode=None
 w(MSG+0x2c,W);u.mem_write(W,bytes(0xa34));w(W+0x444,CTX);h(CTX+0xc470,12);h(CTX+0xc460,4)
 w(SB+SongBus.enabled.offset,1);w(SB+SongBus.origin_lo.offset,123);w(SB+SongBus.origin_hi.offset,456)
 w(0x6b0a34,1);w(0x656b3c,0x805e000);w(0x805d010,1);w(0x805d00c,1)
def song(kind,song_id,**kw):
 e=Song();e.kind=kind;e.song=song_id;e.day=1;e.scene=111;e.room=0;e.form=4
 for k,v in kw.items():setattr(e,k,v)
 return e
def outgoing():return r(SB+SongBus.outgoing_write.offset)
def queued(e):
 entry=ReceivedSong();entry.peer_lo=99;entry.sequence=1;entry.event=e
 wr=r(SB+SongBus.incoming_write.offset);u.mem_write(SB+SongBus.incoming.offset+(wr%16)*struct.calcsize('<18I'),bytes(entry));w(SB+SongBus.incoming_write.offset,wr+1)
def pump():call('mm_song_window_before',W)
def stone():
 u.mem_write(STONE,bytes(0x300));h(STONE,0xa1);h(STONE+0x1c,3);b(STONE+3,0);b(STONE+0x255,9);b(STONE+0x256,94)
 for i,f in enumerate([100.,200.,300.]):w(STONE+8+i*4,bits(f));w(STONE+0x24+i*4,bits(f))
 w(STONE+0x250,0x56b3cc);w(CTX+0x20c0+6*12,1);w(CTX+0x20c0+6*12+4,STONE)
reset();h(CTX+0x8366,0x13);w(CTX+0x34,1);w(W+0x430,1);call(0x60415c,W,1)
check(outgoing()==0 and r(0x7751e8)==0,'cancel does not emit or change time speed')
h(CTX+0x8366,0x13);w(W+0x430,0);call(0x60415c,W,1)
check(outgoing()==1 and r(0x7751e8)==0xffffffff,'native confirmation emits exact accepted speed once')
source=Song.from_buffer_copy(u.mem_read(SB+SongBus.outgoing.offset,60));check(source.kind==2 and source.time==0xffffffff,'absolute speed on event')
# Receiving a speed change bypasses all prompt creation and preserves the local controls.
reset();queued(source);h(CTX+0xaac,3);pump();check(not spawns and r(SB+SongBus.incoming_read.offset)==0,'pause defers confirmed effect')
h(CTX+0xaac,0);pump();check(spawns[0][0:2]==(0x122,0x19) and not outgoing(),'speed cinema uses native effect, no echo')
check(r(W+0x3f4)==0 and r(0x7751e8)==0xffffffff,'no confirmation message on receiving player')
check(any(x[0]==0x22b728 and x[3]==0x13 for x in events),'native player cinematic action requested')
# Double-time metadata arrives before the native effect actor is constructed.
reset();e=song(3,13,time=0xe000);queued(e);pump()
check(rh(0x7892ca)==0xe000 and spawns[0][0:2]==(0x122,0x1a),'double time keeps native cinematic and selected hour')
check(rh(0x7751f8)==0x8000,'adapter does not set main clock directly')
call('mm_song_effect_ended',0x8060000,CTX);check(rh(CTX+0x8366)==4,'headless double-time cleanup restores neutral ocarina state')
reset();queued(song(4,9,action=0x20));pump();check(spawns[0][0:2]==(0x15f,0x20),'soaring uses native selected destination effect')
# A player without the ocarina (inventory slot 0 empty) takes no song effect:
# the native effects read the missing ocarina and crash.
for e in (song(1,6,time=0x8000,action=7,target_home=(1,2,3)),source,song(3,13,time=0xe000),song(4,9,action=0x20)):
 reset();b(0x775354,0xff);queued(e);pump()
 check(not spawns and r(SB+SongBus.incoming_read.offset)==1 and r(SB+SongBus.ignored.offset)==1,'no song effect without the ocarina')
b(0x775354,0)
# Full native source stone callback and shared bus source event.
reset();stone();h(CTX+0x8366,3);h(CTX+0x836a,10);call(0x2a79b8,STONE,CTX)
check(spawns[0][0:2]==(0x10,7) and 94 in flags and outgoing()==1,'actual native stone effect captured after fairy flag commit')
e=Song.from_buffer_copy(u.mem_read(SB+SongBus.outgoing.offset,60));check(e.kind==5 and e.target_id==0xa1 and e.target_flag==94,'stable targeted stone identity')
check(spawns[0][2][0]==bits(100.) and spawns[0][2][2]==bits(300.),'spawn trampoline preserves source floating coordinates')
reset();stone();w(STONE+0x250,0x123456);queued(e);pump()
check(not spawns and r(SB+SongBus.incoming_read.offset)==0,'busy stone defers without resetting native action')
w(STONE+0x250,0x56b3cc);pump();check(len(spawns)==1,'deferred stone executes when native action becomes ready')
# Persistent actors retain their own room identity independently of current room.
reset();stone();b(STONE+3,255);e.target_variant=9|(255<<8);queued(e);pump()
check(len(spawns)==1,'persistent stone room255 matches its transmitted actor identity')
e.target_variant=9
reset();stone();queued(e);pump();check(len(spawns)==1 and 94 in flags and not outgoing(),'remote native stone callback creates fairy without local proximity or echo')
queued(e);pump();check(len(spawns)==1,'native fairy flag prevents duplicate reward')
reset();stone();e.scene=110;queued(e);pump();check(not spawns and r(SB+SongBus.ignored.offset)==1,'different scene never activates local trigger')
e.scene=111;e.target_id=0xcb;queued(e);pump();check(not spawns,'untrusted non-whitelisted actor never invoked')
# Native musical tag commits only once, including simultaneous peer events.
reset();stone();h(STONE,0x8e);h(STONE+0x1c,0x41);w(STONE+0x250,0x2ac3e8)
h(CTX+0x8366,3);h(CTX+0x836a,10);call(0x2ac3e8,STONE,CTX)
check(outgoing()==1 and r(STONE+0x250)!=0x2ac3e8,'native storm tag commit captured')
tag=Song.from_buffer_copy(u.mem_read(SB+SongBus.outgoing.offset,60))
reset();stone();h(STONE,0x8e);h(STONE+0x1c,0x41);w(STONE+0x250,0x2ac3e8)
queued(tag);pump();advanced=r(STONE+0x250)
check(advanced!=0x2ac3e8 and r(SB+SongBus.applied.offset)==1,'remote native tag advances its action')
queued(tag);pump();check(r(STONE+0x250)==advanced and r(SB+SongBus.ignored.offset)==1,'already advanced tag ignores duplicate peer effect')
# Source generic successful replay emits only at successful transition, no note events.
reset();h(CTX+0x8366,1);h(CTX+0x836a,10);message_mode=3;w(SP,0x12345678);call(0x606a90,W,0,0,0)
check(outgoing()==1,'successful native window update publishes completed song')
w(SP,0x12345678);call(0x606a90,W,0,0,0);check(outgoing()==1,'unchanged successful state does not re-emit')
# Source rewind confirmation executes native save preparation and publishes cycle token.
reset();h(CTX+0x8366,0x12);w(W+0x430,0);w(CTX+0x34,1);call(0x60415c,W,1)
check(outgoing()==1 and r(W+0x3dc)==14,'rewind emitted only after accepted native preparation')
e=Song.from_buffer_copy(u.mem_read(SB+SongBus.outgoing.offset,60));check(e.kind==1 and list(e.target_home)==[123,456,1],'rewind event carries cycle identity')
reset();queued(e);pump();check(r(CTX+0xc529)&255==0x14 and rh(0x778876)==0xfff7,'remote confirmation schedules native rewind transition')
check(r(W+0x3dc)==0 and rh(CTX+0x8366)==0x16,'no message to close after a remote rewind: the window stays idle')
check(list(struct.unpack('<3I',u.mem_read(SB+SongBus.cycle.offset,12)))==[123,456,1] and not outgoing(),'remote cycle changes with no network echo')
# Different peers confirming the same parent cycle coalesce instead of repeating the reset.
e.target_home[0]=124;queued(e);before=len(events);pump();check(len(events)==before,'same parent rewind coalesces during transition')
print('ARM_CONFIRMED_SONGS_CANCEL_NO_REMOTE_PROMPTS_QUEUES_NATIVE_EFFECTS_STONE_IDENTITY_AND_REWIND_CYCLE_OK')

# Selection is enforced on the native game thread, before any gameplay deferral.
reset()
selection=SB+SongBus.selection.offset
default_mask=r(selection)
check(not(default_mask&((1<<7)|(1<<8))) and default_mask&(1<<10),'native default keeps personal songs local')
for song_id in (7,8):
 reset();h(CTX+0x8366,1);h(CTX+0x836a,song_id);message_mode=3;w(SP,0x12345678);call(0x606a90,W,0,0,0)
 check(outgoing()==0,'unchecked source song never enters network queue')
 reset();queued(song(6,song_id));pump()
 check(r(SB+SongBus.ignored.offset)==1 and not events,'unchecked received song has no native effect')
reset();h(CTX+0x148,111);w(selection,default_mask|(1<<8));queued(song(6,8));pump()
check(r(SB+SongBus.applied.offset)==1 and r(SB+SongBus.ignored.offset)==0,'explicitly checked Epona reaches native handler')
reset();queued(song(2,12,time=0xffffffff));h(CTX+0xaac,3);pump()
check(r(SB+SongBus.incoming_read.offset)==0,'selected song waits through pause')
w(selection,default_mask&~(1<<12));pump()
check(r(SB+SongBus.incoming_read.offset)==1 and not spawns,'unchecking consumes already queued song even while paused')
w(selection,default_mask);h(CTX+0xaac,0);pump()
check(not spawns and r(0x7751e8)==0,'rechecking never resurrects discarded effect')
reset();w(selection,default_mask&~(1<<6));h(CTX+0x8366,0x12);w(W+0x430,0);w(CTX+0x34,1);call(0x60415c,W,1)
check(outgoing()==0 and r(SB+SongBus.cycle_seq.offset)==0,'local-only rewind never publishes a shared cycle')
print('MM_SONG_SELECTION_DEFAULTS_SOURCE_RECEIVER_PAUSED_QUEUE_AND_CYCLE_OK')

# Source and receiver share only ModRelay messages. The peer baseline permits
# a song committed after joining and ignores a replayed snapshot.
reset();call('mm_relay_gameplay_init');call('modrelay_config_init')
relay.config(u,'profile.session',struct.pack('<i',42));call('modrelay_config_tick')
relay.push(u,relay.SONG,struct.pack('<9I',77,0,0,42,0,0,0,0,0))
call('mm_relay_gameplay_receive');call('mm_relay_gameplay_publish')
check(struct.unpack_from('<5I',relay.outgoing(u,relay.SONG))==(42,0,0,77,0),
      'recipient baseline announced by the guest')
event=song(2,12,time=0xffffffff)
packet=struct.pack('<9I',77,1,1,42,0,0,0,0,0)+bytes(event)
relay.push(u,relay.SONG,packet)
call('mm_relay_gameplay_receive');pump()
check(len(spawns)==1 and spawns[0][0:2]==(0x122,0x19) and not outgoing(),
      'ModRelay confirmed song reaches native effect without a prompt or echo')
relay.push(u,relay.SONG,packet);call('mm_relay_gameplay_receive');pump()
check(r(SB+SongBus.incoming_write.offset)==1,'repeated ModRelay song snapshot cannot replay the effect')
print('ARM_MODRELAY_SONG_HISTORY_AND_NATIVE_EFFECT_OK')

# Turning off publication cancels already queued reliable history too.
reset();call('mm_relay_gameplay_init');call('modrelay_config_init')
relay.config(u,'profile.session',struct.pack('<i',42));call('modrelay_config_tick')
event=song(2,12,time=0xffffffff)
u.mem_write(SB+SongBus.outgoing.offset,bytes(event));w(SB+SongBus.outgoing_write.offset,1)
call('mm_relay_gameplay_publish')
check(struct.unpack_from('<3I',relay.outgoing(u,relay.SONG))[2]==1,'enabled source publishes selected song')
relay.config(u,'sync.songs',struct.pack('<I',0));call('modrelay_config_tick');call('mm_relay_gameplay_publish')
check(len(relay.outgoing(u,relay.SONG))==36,'disabled sender cancels history without song data')
relay.push(u,relay.SONG,struct.pack('<9I',77,1,1,42,0,0,0,0,0)+bytes(event))
call('mm_relay_gameplay_receive');pump()
check(not spawns,'enabled remote cannot override receiver song opt-out')
relay.config(u,'sync.songs',struct.pack('<I',1));call('modrelay_config_tick');call('mm_relay_gameplay_receive');pump()
check(not spawns,'reenabling never replays an event discarded while disabled')
u.mem_write(SB+SongBus.outgoing.offset+len(bytes(event)),bytes(event));w(SB+SongBus.outgoing_write.offset,2)
call('mm_relay_gameplay_publish')
check(struct.unpack_from('<3I',relay.outgoing(u,relay.SONG))[2]==1,'source resumes with new events only')
relay.config(u,'song.inverted_time',struct.pack('<I',0));call('modrelay_config_tick');call('mm_relay_gameplay_publish')
check(len(relay.outgoing(u,relay.SONG))==36,'per-song opt-out cancels unchecked queued history')
print('ARM_MM_SONG_GLOBAL_AND_INDIVIDUAL_OPT_OUT_HISTORY_CANCELLED_OK')

# Every Milk Bar demonstration and playable part owns the local ocarina
# state machine. Even ordinary recognized songs or remote global effects
# must not enter that scripted session; queued effects must never linger.
for action in range(0x3f,0x47):
 for form in (4,1,2,3):
  reset();h(CTX+0x148,0x15);h(CTX+0x8368,action);b(PLAYER+0x1ff,form)
  h(CTX+0x8366,1);call('mm_song_window_before',W)
  h(CTX+0x8366,3);h(CTX+0x836a,10);call('mm_song_window_after',W)
  check(outgoing()==0,'concert demonstration/prompt never emits an ambient song')
  h(0x8060000,0x122);h(0x8060000+0x1c,0x1a);call('mm_song_spawned',0x8060000,CTX)
  check(outgoing()==0,'concert never emits a confirmed global effect')
  h(CTX+0x8366,4);h(CTX+0x836a,255)
  for e in (song(2,12,time=0xffffffff),song(3,13,time=0xe000),song(4,9,action=0x20)):
   queued(e)
  before=bytes(u.mem_read(CTX+0x8364,8));pump()
  check(not spawns and r(SB+SongBus.incoming_read.offset)==3,'all queued remote effects discarded during every concert part')
  check(bytes(u.mem_read(CTX+0x8364,8))==before,'native concert ocarina state preserved')
  h(CTX+0x8368,1);h(CTX+0x836a,255);pump()
  check(not spawns,'leaving concert does not replay deferred effects')
# A recognized concert part is also excluded during an action transition.
for part in range(15,19):
 reset();h(CTX+0x148,0x15);h(CTX+0x8368,1);h(CTX+0x836a,part)
 queued(song(3,13,time=0xe000));pump()
 check(not spawns and r(SB+SongBus.incoming_read.offset)==1,'every Wind Fish part protected across action transitions')
# Older peers cannot replay a concert disguised as a standard ambient song.
reset();h(CTX+0x148,0x15)
queued(song(6,10,scene=0x15,action=0x45));pump()
check(not spawns and r(SB+SongBus.ignored.offset)==1,'legacy peer concert event rejected')
# Normal music still works in the bar outside the concert and elsewhere.
for scene,action in ((0x15,1),(111,0x45)):
 reset();h(CTX+0x148,scene);h(CTX+0x8368,action)
 queued(song(3,13,time=0xe000));pump()
 check(spawns and spawns[0][0:2]==(0x122,0x1a),'ordinary music outside the concert retains native effects')
print('ARM_MM_ALL_MILK_BAR_CONCERT_PARTS_NO_SEND_NO_REPLAY_NO_DEFERRED_EFFECTS_OK')
