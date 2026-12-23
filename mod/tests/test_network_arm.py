"""Run actual built MM ARM hooks against two independent visual resource fixtures.
Native allocation/file/GPU calls are mocked; no Citra process is accessed.
"""
import struct,subprocess,json,ctypes as c
from fixture_paths import ROOT,GAME_CODE,read_ips
from protocol import Pose,Bus,Model
from unicorn import Uc,UC_ARCH_ARM,UC_MODE_ARM,UC_HOOK_CODE,UC_HOOK_INTR
from unicorn import arm_const as a
layout=json.loads((ROOT/'dist/EU/Emulator/layout.json').read_text())
assert c.sizeof(Pose)==layout['pose_size'] and c.sizeof(Bus)==layout['bus_size'] and c.sizeof(Model)==layout['model_size']
assert Bus.local_skeleton.offset==layout['local_offset']
u=Uc(UC_ARCH_ARM,UC_MODE_ARM);u.ctl_set_cpu_model(a.UC_CPU_ARM_1176)
u.mem_map(0x100000,0x1410000);u.mem_write(0x100000,(GAME_CODE/'exefs/code.bin').read_bytes())
patch=(ROOT/'dist/EU/Emulator/0004000000125600/code.ips').read_bytes()
for offset,data in read_ips(patch):u.mem_write(0x100000+offset,data)
nm=subprocess.check_output(['C:/devkitPro/devkitARM/bin/arm-none-eabi-nm.exe','-n',str(ROOT/'build/mod.elf')],text=True)
sym={p[-1]:int(p[0],16)for line in nm.splitlines()if len(p:=line.split())==3}
assert 'mm_render_model'not in sym,'local X+15 renderer removed'
u.mem_map(0x8000000,0x100000);u.mem_map(0x8300000,0x1000);u.mem_map(0x8400000,0x10000)
u.reg_write(a.UC_ARM_REG_C13_C0_3,0x8300000)
u.hook_add(UC_HOOK_INTR,lambda cpu,*_:cpu.reg_write(a.UC_ARM_REG_R0,0xffffffff))
u.reg_write(a.UC_ARM_REG_C1_C0_2,0xf<<20);u.reg_write(a.UC_ARM_REG_FPEXC,0x40000000)
manifest=json.loads((ROOT/'dist/EU/Emulator/manifest.json').read_text())
STATE=0x7e0000;BUS=0xa00000;PARTY=int(manifest['party_address'],16);RELAY=int(manifest['relay_pose_address'],16)
PEER_SLOT=RELAY+32+16+c.sizeof(Pose)
P=0x8000000;C=0x8010000;SRC=0x8020000;DST=0x8021000
CMB=0x8022000;MESH=0x8023000;DMESH=0x8024000;SKEL=0x8025000;DSKEL=0x8026000
FINAL=0x8027000;DFINAL=0x8028000;MAT=0x8060000;DMAT=0x8070000;HOLDER=0x802b000;DHOLDER=0x802c000
TEX=0x802d000;DTEX=0x802e000;VT=0x8030000;SVT=VT+0x100;TVT=VT+0x200;AVT=VT+0x300
HEAP=0x8031000;HVT=HEAP+0x100;ENV=0x8034000;TRACK=0x8033800;DTRACK=0x8033900
RCMB=0x8050000;RDATA=0x8051000;LOCAL_ARRAY=0x8052000;CMBDATA=0x8053000;RCMBDATA=0x8054000
SCMAB=0x8055000;RCMAB=0x8056000;SBANK=0x8057000;RBANK=0x8058000
NOP=0x8300000;CALC=NOP+4;SUBMIT=NOP+8;DTOR=NOP+12;FREE=NOP+16;ANIMATE=NOP+20;STOP=NOP+0xf00;SP=0x840f000
events=[];submits=[];expected_cmb=0
def w(p,v):u.mem_write(p,struct.pack('<I',v))
def r(p):return struct.unpack('<I',u.mem_read(p,4))[0]
def byte(p,v):u.mem_write(p,bytes([v]))
def f(p,v):u.mem_write(p,struct.pack('<f',v))
def rf(p):return struct.unpack('<f',u.mem_read(p,4))[0]
def bits(v):return struct.unpack('<I',struct.pack('<f',v))[0]
def ret(v=None):
    if v is not None:u.reg_write(a.UC_ARM_REG_R0,v)
    u.reg_write(a.UC_ARM_REG_PC,u.reg_read(a.UC_ARM_REG_LR))
def check(ok,msg):
    if not ok:raise AssertionError(msg)
def callback(uc,address,size,_):
    r0=uc.reg_read(a.UC_ARM_REG_R0);r1=uc.reg_read(a.UC_ARM_REG_R1);r2=uc.reg_read(a.UC_ARM_REG_R2)
    if address in (NOP,sym['svcOutputDebugString']):ret()
    elif address==sym['svcCreateThread']:ret(0)
    elif address==sym['mr_zero_words']:u.mem_write(r0,bytes(r1));ret()
    elif address==sym['mr_copy_words']:u.mem_write(r0,bytes(u.mem_read(r1,r2)));ret()
    elif address in (0x1f1bf8,0x1ccfbc):ret(HEAP)
    elif address==0x4c01cc:
        slot=u.mem_read(r0,1)[0];entry=r0+4+slot*0xac
        u.mem_write(entry,struct.pack('<H',r1));w(entry+4,RDATA);w(entry+8,0x1000)
        byte(r0,slot+1);byte(r0+1,slot+1);events.append(('load',r1));ret(slot)
    elif address==0x1f5c00:check(r1==expected_cmb and r2==1,'stable body CMB index resolved locally');ret(RCMB)
    elif address==0x1f28ac:check(r1==0,'CMAB bank index resolved locally');ret(RCMAB)
    elif address==0x1fd904:
        check(r1==RCMB and r1!=CMB,'remote owns CMB manager independent from local human form')
        check(r2==ENV,'remote lighting uses current scene environment')
        w(DMESH+0x10,ENV);events.append('alloc');ret(DST)
    elif address==0x20aaa8:
        check(r0==DST,'only the remote private model is drawn');uc.reg_write(a.UC_ARM_REG_PC,0x2240ec)
    elif address==CALC:
        if r0==DSKEL:u.mem_write(DFINAL,bytes(144))
        ret()
    elif address==ANIMATE:
        if r0==DTRACK:u.mem_write(DMESH+0x100,b'\x00\x00\x00')
        ret()
    elif address==SUBMIT:
        if r0==DMESH:
            check(r(DST+0x98)==0,'private CMAB not allowed to overwrite received values')
            check(bytes(u.mem_read(DMAT+0x178,8))==struct.pack('<II',4,RBANK),'material texture bank rebound to local native resource; no foreign pointer')
            submits.append({'x':rf(DST+0x24),'bone_x':rf(DFINAL+12),'second_bone_x':rf(DFINAL+48+12),'visibility':bytes(u.mem_read(DMESH+0x100,3)).hex()})
        ret()
    elif address==DTOR:events.append(('destroy',r0));ret()
    elif address==FREE:
        for offset in (4,8):
            base=r(0x727598+offset)
            if not base:continue
            for lane in range(3):
                queue=base+lane*0x408
                if r(queue)==0x63c0a8 and r(queue+4)<=256:
                    check(all(r(queue+8+i*4)!=r1 for i in range(r(queue+4))),
                          'model removed from deferred native callbacks before allocator free')
        events.append(('free',r1));ret()
    elif address==0x1e477c:events.append('archive-free');ret()
    elif address==0x1daf18:check(r0==0x72f7f0 and r1==RDATA,'native owned raw data release');events.append('data-release');ret()
u.hook_add(UC_HOOK_CODE,callback)
def call(name,*args):
    u.reg_write(a.UC_ARM_REG_SP,SP);u.reg_write(a.UC_ARM_REG_LR,STOP)
    for i,v in enumerate(args):u.reg_write(a.UC_ARM_REG_R0+i,v)
    u.emu_start(sym[name]if isinstance(name,str)else name,STOP,count=3000000)
    check(u.reg_read(a.UC_ARM_REG_PC)==STOP,'ARM call completed: '+str(name))
    check(u.reg_read(a.UC_ARM_REG_SP)==SP,'ARM stack balanced')
def bus():return Bus.from_buffer_copy(bytes(u.mem_read(BUS,c.sizeof(Bus))))
def setup():
    events.clear();submits.clear();call('mm_init')
    u.mem_write(0x8080000,bytes(177*4))
    for off in (0x4a8,0x11db0,0x11db4,0x11db8,0x11e18,0x12674,0x1267c,0x129bc):w(P+off,0)
    w(0x690a1c,C);w(C+0x86ac,0);byte(C+0xc4ca,0);byte(C+0xc529,0);byte(C+0xc85a,0)
    w(C+0x20dc,P);u.mem_write(C+0x148,struct.pack('<H',111));byte(C+0xaac,0);byte(C+0xc260,0)
    u.mem_write(P,struct.pack('<HBB',0,2,0));byte(P+0x1ff,4);byte(P+0x1fc,0x4f);byte(P+0x1f8,2);w(P+0x368,SRC)
    w(VT,DTOR);w(VT+12,NOP);w(SVT+8,CALC);w(TVT+12,NOP);w(AVT+12,ANIMATE)
    w(TRACK,AVT);w(DTRACK,AVT);w(HEAP,HVT);w(HVT+0x18,FREE)
    for res,raw in [(CMB,CMBDATA),(RCMB,RCMBDATA)]:
        w(res+4,raw);w(raw+0x30,0x100);w(raw+0x108,10)
        w(res+0x24,res+0x100);w(res+0x100,res+0x200);w(res+0x208,3)
        w(res+0x14,res+0x300);w(res+0x300,res+0x400);w(res+0x408,42)
    w(HOLDER,CMB);w(HOLDER+4,MAT);w(DHOLDER,RCMB);w(DHOLDER+4,DMAT)
    for model,mesh,skel,final,holder,tex in [(SRC,MESH,SKEL,FINAL,HOLDER,TEX),(DST,DMESH,DSKEL,DFINAL,DHOLDER,DTEX)]:
        w(model,VT);w(model+0x90,skel);w(model+0x94,TRACK if model==SRC else DTRACK);w(model+0x98,tex)
        w(model+0x9c,holder);w(model+0xa0,mesh);w(model+0xa4,0)
        w(mesh,0x63bcc4);w(mesh+0x3c,3);w(mesh+0x40,mesh+0x100);w(mesh+0x10,ENV)
        w(skel,SVT);w(skel+0x1c,final);w(tex,TVT)
    w(0x63bcc4+0x2c,SUBMIT);u.mem_write(MESH+0x100,b'\x01\x00\x01')
    for off in (0x18,0x48):u.mem_write(SRC+off,struct.pack('<12f',1,0,0,100,0,1,0,20,0,0,1,-30))
    for off in (0xc,0x10,0x14):f(SRC+off,1)
    f(P+0x24,100);f(P+0x28,20);f(P+0x2c,-30)
    for i in range(3):u.mem_write(FINAL+i*48,struct.pack('<12f',1,0,0,100+i,0,1,0,20,0,0,1,-30))
    u.mem_write(MAT,bytes(42*0x180));u.mem_write(DMAT,bytes(42*0x180));w(MAT+0x178,4);w(MAT+0x17c,SBANK)
    # Goron material mixes unit0 animated CMAB[0] with static CMB[7].
    w(MAT,8);w(MAT+0x12c,2);w(MAT+0x130,0);w(MAT+0x148,7)
    w(DMAT+0x178,0);w(DMAT+0x17c,0)
    w(SCMAB+0x14,4);w(SCMAB+0x18,SBANK);w(RCMAB+0x14,4);w(RCMAB+0x18,RBANK)
    oc=C+0x9438;byte(oc,1);entry=oc+4;u.mem_write(entry,struct.pack('<H',0x11));w(entry+8,0x1000)
    archive=entry+0x10;w(archive+0x1c,0);w(archive+0xc,LOCAL_ARRAY+0x100);w(LOCAL_ARRAY+0x100,177);w(archive+0x60,0x8080000);w(0x8080000,CMB)
    w(archive+0x34,1);w(LOCAL_ARRAY+0x110,1);w(archive+0x70,LOCAL_ARRAY+0x20);w(LOCAL_ARRAY+0x20,SCMAB)
    w(BUS+Bus.mod_heartbeat.offset,100)
def frame():
    call('mm_player_begin',P,C);call(0x2240ec,SRC)
    # Late hand/equipment choice happens after the native body pipeline.
    u.mem_write(MESH+0x100,b'\x00\x01\x01');call('mm_player_end')
def compact_pose(p,included=True,material_hash=1):
    def materials(model):
        count=model.material_count
        return bytes(model.materials)[:count*376]+bytes(model.material_banks)[:count*8]
    def compact_model(model):
        return bytes(model)[:Model.materials.offset]+materials(model)
    result=bytes(p)[:Pose.materials.offset]
    if not p.valid:return result
    # Material hash, then whether the records follow.
    records=materials(p) if included else b''
    return (result+struct.pack('<II',material_hash,int(included))+records+b''.join(compact_model(m) for m in p.attachments[:p.attachment_count])+
            struct.pack('<I',p.horse_valid)+(compact_model(p.horse) if p.horse_valid else b''))
def send(p=None,kind=1,**materials):
    seq=r(PEER_SLOT)+2
    payload=compact_pose(p,**materials) if p is not None else b''
    packet=struct.pack('<4I',seq,len(payload),1 if payload else 0,kind if payload else 0)+payload
    history=RELAY+32+(4+(seq//2)%3)*(16+c.sizeof(Pose))
    u.mem_write(history,packet)
    u.mem_write(PEER_SLOT,packet)
CAPTURED=0x800000  # the mod's own capture, first in its network state
def local_pose():
    # The bus leaves the primary materials out: take them from the capture.
    p=Pose.from_buffer_copy(bytes(bus().local_skeleton));n=p.material_count
    captured=Pose.from_buffer_copy(bytes(u.mem_read(CAPTURED,c.sizeof(Pose))))
    c.memmove(c.addressof(p.materials),c.addressof(captured.materials),n*376)
    c.memmove(c.addressof(p.material_banks),c.addressof(captured.material_banks),n*8)
    return p
def remote_from_local():
    p=local_pose();p.age=1;p.object_id=0x14c;p.cmb_index=0
    p.seq=8;p.source_seq=8;p.source_epoch=2;p.heartbeat=100
    p.render_matrix[3]=p.root_matrix[3]=p.position_bits[0]=bits(600)
    for i in range(p.limb_count):p.limbs[i][3]=bits(600+i)
    return p
setup();source_before=bytes(u.mem_read(SRC,0xd4));frame();b=bus()
check(b.local_skeleton.valid==1 and b.local_skeleton.age==4,'game exports human pose on stable bus')
check(b.local_skeleton.mesh_visible[0]==6,'capture includes late resolved hand selection')
check(b.local_skeleton.object_id==0x11 and b.local_skeleton.material_count==42,'all 42 human materials captured beyond the former 32 limit')
check(not submits and 'alloc'not in events,'no local clone without a remote player')
p=remote_from_local();send(p);frame()
check(len(submits)==1 and submits[-1]['x']==600 and submits[-1]['bone_x']==600,'foreign Goron pose drawn at actual remote world position; no debug offset')
check(submits[-1]['visibility']=='000101','received hand meshes restored after private visibility animator')
check(r(P+0x368)==SRC and u.mem_read(P+0x1ff,1)==b'\x04','local human form/model unchanged')
check(bytes(u.mem_read(SRC,0xd4))==source_before,'source model untouched by network rendering')
check(r(DST+0x98)==DTEX,'native private CMAB ownership restored after render')
# Writer overlap must retain the complete cached pose rather than flicker.
w(PEER_SLOT,r(PEER_SLOT)+1);frame();check(len(submits)==2,'odd remote sequence preserves cached complete pose')
w(PEER_SLOT,r(PEER_SLOT)+1)
# Matrix smoothing belongs to the game, not the Hub.
p.seq=10;p.source_seq=10;p.heartbeat=102;p.render_matrix[3]=p.position_bits[0]=bits(620)
for i in range(3):p.limbs[i][3]=bits(620+i)
w(BUS+Bus.mod_heartbeat.offset,122);send(p);frame()
check(submits[-1]['x']==600 and submits[-1]['bone_x']==600,'late packet keeps the displayed endpoint')
w(BUS+Bus.mod_heartbeat.offset,124);frame()
check(600<submits[-1]['x']<620 and 600<submits[-1]['bone_x']<620,'late root and bones interpolate together')
check(abs(submits[-1]['second_bone_x']-submits[-1]['bone_x']-1)<0.01,
      'compact history preserves matrix stride beyond the first limb')
p.source_seq=12;p.render_matrix[3]=p.position_bits[0]=bits(630);send(p)
p.source_seq=14;p.render_matrix[3]=p.position_bits[0]=bits(640);send(p)
w(BUS+Bus.mod_heartbeat.offset,126);frame()
check(620<submits[-1]['x']<630,'first pose of a burst survives: rendered toward 630')
w(BUS+Bus.mod_heartbeat.offset,128);frame()
check(630<submits[-1]['x']<640,'second pose is consumed on the next update: toward 640')
# Different scene / room and explicit departure retire models. Hub membership
# preserves the latest pose even if a sender stops drawing or delivering poses.
p.seq+=2;p.scene=110;send(p);before=len(submits);frame();check(len(submits)==before and bus().model_count==0,'different scene hides remote')
p.scene=111;p.room=1;p.seq+=2;send(p);frame();check(len(submits)==before,'different room hides remote')
p.room=0;p.seq+=2;send(p);frame();check(len(submits)==before+1,'same scene and room remote respawns')
w(BUS+Bus.mod_heartbeat.offset,1000);frame();check(len(submits)==before+2,'connected peer retains its last complete pose without traffic')
def cached_sources():
    return [r(CAPTURED+(2+i)*c.sizeof(Pose)+Pose.source_seq.offset) for i in range(3)]
p.seq+=2;p.source_seq+=2;send(p,included=False);frame()
check(p.source_seq in cached_sources(),'a pose without material records reuses the last ones received')
p.seq+=2;p.source_seq+=2;send(p,included=False,material_hash=3);frame()
check(p.source_seq not in cached_sources(),'an unknown material hash waits for its records')
p.seq+=2;p.source_seq+=2;send(p,material_hash=3);frame()
check(p.source_seq in cached_sources(),'records with a new hash are taken')
send();frame();check(bus().model_count==0,'disconnect removes remote without a local substitute')
p.source_seq=16;send(p,kind=0x00ffffff);frame()
check(submits[-1]['x']==690,'loopback clone is shifted 50 units')
send();frame()
# Selecting the animated bank on unit1 makes index7 invalid in a bank of4.
p.seq+=2;p.materials[0][0]=0x88;send(p);before=len(submits);frame()
check(len(submits)==before,'each texture unit checked against its selected bank')
p.materials[0][0]=8
# Invalid native texture index is rejected before GPU/model allocation.
p.seq+=2;p.materials[0][0x12c//4]=1;p.materials[0][0x130//4]=99;send(p);before=len(submits);frame()
check(len(submits)==before,'texture selectors checked against local resource bounds')
call('mm_player_destroy',P)
check('archive-free'in events and 'data-release'in events,'owned archive and raw retain released')
check(events.index(('free',DST))<events.index('archive-free')<events.index('data-release'),'private models released before their native resources')
check(events.count(('free',DST))==events.count('alloc'),'each remote instance freed once')
# Concert/instrument teardown can destroy an already submitted clone before
# the native frame callbacks consume it. Use the actual native queue append.
setup();frame();send(remote_from_local());frame()
queues=[0x80e0000+group*0x1000+lane*0x408 for group in range(2) for lane in range(3)]
w(0x727598+4,0x80e0000);w(0x727598+8,0x80e1000)
for queue in queues:
 w(queue,0x63c0a8);w(queue+4,0)
 for model in (SRC,DST,SRC+4,DST):call(0x224314,queue,model)
call('mm_network_reset')
for queue in queues:
 check(r(queue+4)==2 and r(queue+8)==SRC and r(queue+12)==SRC+4,
       'same-frame teardown removes all clone references while preserving native order')
 check(r(queue+16)==0 and r(queue+20)==0,'freed clone references also cleared from queue tails')
check(events.count(('free',DST))==1,'queued clone freed once after removal from every render lane')
# The shared release path also covers nameplate models. Other queued models
# remain intact, including a full native 256-entry vector.
for queue in queues:w(queue+4,0)
queue=queues[0]
for i in range(256):call(0x224314,queue,DST if i%2 else SRC)
call('mm_release_remote_model',DST)
check(r(queue+4)==128 and all(r(queue+8+i*4)==SRC for i in range(128)),
      'full queue safely compacted before releasing a remote/nameplate model')
w(0x727598+4,0);w(0x727598+8,0)
# Goron protection uses the alternate skeleton at +0x474, not the upright
# body or rolling ball. Exercise its final pose, materials and remote draw.
setup();byte(P+0x1ff,1);w(P+0x368,DST);w(P+0x4a8,SRC);w(P+0x11db0,0x400000)
w(0x8080000,0);w(0x8080000+1*4,CMB)
frame();guard=local_pose()
check(guard.valid==1 and guard.age==1 and guard.cmb_index==1 and guard.attachment_count==0,
      'Goron guard replaces the primary body rather than becoming an orphan accessory')
check(guard.material_count==42 and guard.limb_count==3 and guard.limbs[1][3]==bits(101),
      'guard retains its native final skeleton and complete materials')
setup();expected_cmb=1;frame();guard.source_seq=18;guard.seq=18;guard.source_epoch=10;guard.heartbeat=100
send(guard);frame()
check(bus().model_count==1 and len(submits)==1,'human observer renders the guarded Goron with its own native resource')
call('mm_player_destroy',P);expected_cmb=0
# Goron rolling uses a distinct native CMB, not the main player's skeleton.
setup();byte(P+0x1ff,1);w(P+0x368,DST);w(P+0x12674,SRC);w(P+0x11db8,0x1000)
w(0x8080000,0);w(0x8080000+2*4,CMB)
w(CMB+0x208,2);w(CMB+0x408,2);w(MESH+0x3c,2)
frame();rolling=local_pose()
check(rolling.valid==1 and rolling.age==1 and rolling.cmb_index==2 and rolling.limb_count==2,
      'Goron ball exported as the primary model with its own two-bone skeleton')
check(rolling.attachment_count==0,'ball is not duplicated as an accessory')
check(r(P+0x368)==DST,'native body ownership unchanged while ball is displayed')
# Rolling has native precedence even if the protection flag remains set.
w(P+0x4a8,DST);w(P+0x11db0,0x400000);frame()
check(local_pose().valid and local_pose().cmb_index==2,'rolling wins over guard during state transitions')
# Spikes/trails are submitted in addition to the ball and retain their own CMBs.
w(0x8080000+3*4,RCMB)
call('mm_player_begin',P,C);call(0x2240ec,SRC);call('mm_model_after',DST);call('mm_player_end')
check(bus().local_skeleton.valid and bus().local_skeleton.attachment_count==1 and
      bus().local_skeleton.attachments[0].cmb_index==3,'rolling accessory captured separately from the ball')
# Remote owns and renders the alternate resource, even with a human local actor.
setup();expected_cmb=2;frame();rolling.attachment_count=0;rolling.source_seq=20;rolling.seq=20;rolling.source_epoch=10
rolling.heartbeat=100;rolling.object_id=0x14c
w(RCMB+0x208,2);w(RCMB+0x408,2);w(DMESH+0x3c,2)
send(rolling);frame()
check(bus().model_count==1,
      'human observer renders the remote Goron ball independently of local form')
call('mm_player_destroy',P);expected_cmb=0
# Returning to upright Goron selects the ordinary body again.
setup();byte(P+0x1ff,1);w(P+0x11db8,0);frame()
check(bus().local_skeleton.valid and bus().local_skeleton.cmb_index==0,
      'standing Goron resumes native body capture without retaining the ball')
# Fully submerged Deku still submits the four-bone flower, without its body.
setup();byte(P+0x1ff,3);w(P+0x368,DST);w(P+0x1267c,SRC)
w(P+0x11db8,0x100);f(P+0x11e18,-3900)
w(0x8080000,0);w(0x8080000+3*4,CMB)
w(CMB+0x208,4);w(CMB+0x408,1);w(MESH+0x3c,2)
frame();flower=local_pose()
check(flower.valid==1 and flower.age==3 and flower.cmb_index==3 and flower.limb_count==4,
      'submerged Deku publishes actual native flower as primary visual')
check(flower.attachment_count==0 and r(P+0x368)==DST,'flower not duplicated and native body ownership untouched')
# A human observer resolves and renders this separate resource normally.
setup();expected_cmb=3;frame();flower.source_seq=22;flower.seq=22;flower.source_epoch=11
flower.heartbeat=100;flower.object_id=0x154
w(RCMB+0x208,4);w(RCMB+0x408,1);w(DMESH+0x3c,2)
send(flower);frame()
check(bus().model_count==1,
      'human observer sees remote Deku flower with its independent skeleton')
call('mm_player_destroy',P);expected_cmb=0
# Native boundary and action flags prevent forcing the flower during emergence.
for sink,flags,form in [(-3899,0x100,3),(-3900,0,3),(-3900,0x100,4)]:
    setup();byte(P+0x1ff,form);w(P+0x1267c,DST);w(P+0x11db8,flags);f(P+0x11e18,sink)
    frame();check(bus().local_skeleton.valid and bus().local_skeleton.cmb_index==0,
                  'body remains primary outside exact submerged Deku state')
# The flower remains an accessory alongside the body on emergence/flight.
setup();byte(P+0x1ff,3);w(P+0x1267c,DST);w(P+0x11db8,0x100);f(P+0x11e18,-3899)
w(0x8080000+3*4,RCMB)
call('mm_player_begin',P,C);call('mm_model_after',DST);call(0x2240ec,SRC);call('mm_player_end')
check(bus().local_skeleton.valid and bus().local_skeleton.cmb_index==0 and
      bus().local_skeleton.attachment_count==1,'entry and emergence retain body plus flower accessory')
# Mirror third-person visibility while original first-person masks still execute.
def native_visibility(model,mesh,visible,caller,via_selector=False):
    u.reg_write(a.UC_ARM_REG_SP,SP);u.reg_write(a.UC_ARM_REG_LR,caller)
    u.reg_write(a.UC_ARM_REG_R0,P if via_selector else model)
    u.reg_write(a.UC_ARM_REG_R1,mesh);u.reg_write(a.UC_ARM_REG_R2,visible)
    u.emu_start(0x219c20 if via_selector else (0x21ac14 if visible else 0x21ac24),caller,count=100000)
    check(u.reg_read(a.UC_ARM_REG_PC)==caller and u.reg_read(a.UC_ARM_REG_SP)==SP,
          'visibility hook runs original native setter and preserves caller/stack')
for form in (3,4):
    setup();byte(P+0x1ff,form);w(P+0x129bc,2)
    call('mm_player_begin',P,C);call('mm_visibility_begin',P)
    native_visibility(SRC,0,0,0x2233b8)  # prefix clipping, Mojo view
    native_visibility(SRC,2,0,0x200940,True) # first-person limb callback
    native_visibility(SRC,1,1,0x20ac70) # native equipment selection still applies
    native_visibility(SRC,2,0,0x20ad20)
    native_visibility(SRC,1,0,0x200940,True)
    local_mask=bytes(u.mem_read(MESH+0x100,3))
    call(0x2240ec,SRC);call('mm_player_end')
    aimed=bus().local_skeleton
    check(aimed.valid==1 and aimed.mesh_visible[0]==3,
          'Mojo/bow/hookshot distant body restored while preserving selected equipment variants')
    check(bytes(u.mem_read(MESH+0x100,3))==local_mask==bytes(3),
          'capture leaves original local first-person body completely clipped')
    # Only this frame's native body may use the shadow; busy remote rendering
    # and attachments cannot modify it.
    before=bytes(u.mem_read(STATE+60,28))
    call('mm_visibility_change',DST,0,1,0x20ac70)
    check(bytes(u.mem_read(STATE+60,28))==before,'other model cannot alter local shadow')
    # Leaving aim immediately returns to actual native visibility.
    w(P+0x129bc,0);call('mm_player_begin',P,C)
    u.mem_write(MESH+0x100,b'\x00\x00\x01');call(0x2240ec,SRC);call('mm_player_end')
    check(bus().local_skeleton.mesh_visible[0]==4,'aim exit discards previous shadow immediately')
# Run the pre-clipping hook itself and verify its displaced instruction/flags.
setup();w(P+0x129bc,2);call('mm_player_begin',P,C)
u.reg_write(a.UC_ARM_REG_R4,P);u.reg_write(a.UC_ARM_REG_SP,SP)
u.reg_write(a.UC_ARM_REG_LR,STOP)
old_flags=u.reg_read(a.UC_ARM_REG_CPSR)&0xf0000000
u.emu_start(0x20d280,0x20d284,count=100000)
check(u.reg_read(a.UC_ARM_REG_R0)==0x129bc and u.reg_read(a.UC_ARM_REG_R4)==P and
      u.reg_read(a.UC_ARM_REG_SP)==SP and u.reg_read(a.UC_ARM_REG_CPSR)&0xf0000000==old_flags,
      'pre-camera hook replays native instruction and preserves flags/registers/stack')
# Pause leases survive both invalid menu draws and a fully suspended renderer.
setup();frame();saved=bytes(bus().local_skeleton)
for flag in (0xaac,0x86ac):
    w(C+0xaac,0);w(C+0x86ac,0);w(C+flag,3)
    w(BUS+Bus.mod_heartbeat.offset,1000);call('mm_network_presence_tick')
    check(bus().presence.valid==1 and bus().presence.heartbeat==1000,'native menu renews last gameplay pose beyond render timeout')
    # mm_player_begin suppresses capture for pause flag +aac; no valid draw.
    if flag==0xaac:
        call('mm_player_begin',P,C);call('mm_player_end')
        check(bytes(bus().local_skeleton)==saved,'menu draw cannot replace gameplay pose with an invalid snapshot')
    for off,size,value in [(0x148,2,110),(0xc260,1,1),(0x20dc,4,0),(0xc4ca,1,1)]:
        old=bytes(u.mem_read(C+off,size));u.mem_write(C+off,value.to_bytes(size,'little'));call('mm_network_presence_tick')
        check(bus().presence.valid==0,'scene/room/actor/transition invalidates pause lease')
        u.mem_write(C+off,old)
    for off,size,value in [(0x1ff,1,1),(0x368,4,DST)]:
        old=bytes(u.mem_read(P+off,size));u.mem_write(P+off,value.to_bytes(size,'little'));call('mm_network_presence_tick')
        check(bus().presence.valid==0,'form and model replacement cannot retain old pose')
        u.mem_write(P+off,old)
w(C+0xaac,0);w(C+0x86ac,0);call('mm_network_presence_tick')
check(bus().presence.valid==0,'ordinary gameplay or a stopped renderer outside pause never renews lease')
frame();check(bus().local_skeleton.valid==1 and bus().local_skeleton.seq!=Pose.from_buffer_copy(saved).seq,'gameplay resumes normal capture')
w(C+0xaac,3);call('mm_network_reset');call('mm_network_presence_tick')
check(bus().presence.valid==0 and bus().local_skeleton.valid==0,'teardown invalidates paused presence immediately')
result={'passed':True,'checks':['Actual ARM hooks and original model pipeline','No local clone','Late hand/equipment capture','Real human model count: 42 materials',
'Foreign form with independent owned native resource','Exact remote root and final pose without offset','CMAB texture bank identity resolved to local resources','Goron mixed static and animated texture units',
'Source unchanged','Odd-write snapshot overlap preserves visibility','Game-side root and skeleton smoothing','Scene and room visibility','Goron ball and rolling accessories, human observer and upright return',
'Submerged Deku flower, human observer, entry/emergence and native boundary guards','First-person Mojo/bow/hookshot visibility shadow, native setter hooks, equipment and local view unchanged','Explicit pause lease with suspended renderer, scene/room/form/teardown guards','Connected snapshots persist while departures remove remotes','Invalid texture selectors rejected','Models destroyed before owned native archives']}
(ROOT/'build/arm-test-results.json').write_text(json.dumps(result,indent=2)+'\n');print(json.dumps(result,indent=2))
