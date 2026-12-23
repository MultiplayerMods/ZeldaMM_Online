"""Real Bombchu's original ARM explosion, hidden wait and respawn lifecycle."""
import test_enemies_arm as t
import struct
u,a=t.u,t.a
BOMB=t.ACTOR+0x14000;animation_done=False;bombs=[]
def native_helpers(uc,pc,size,data):
    if pc==0x22074c: # Native explosion actor creation (no controller or renderer).
        bombs.append(tuple(uc.reg_read(reg)for reg in [a.UC_ARM_REG_R0,a.UC_ARM_REG_R1,a.UC_ARM_REG_R2]))
        uc.reg_write(a.UC_ARM_REG_R0,BOMB);uc.reg_write(a.UC_ARM_REG_PC,uc.reg_read(a.UC_ARM_REG_LR))
    elif pc in (0x4b06a0,0x2274fc,0x51702c,0x22de54,0x22c438):
        uc.reg_write(a.UC_ARM_REG_R0,int(animation_done) if pc==0x22de54 else 0)
        uc.reg_write(a.UC_ARM_REG_PC,uc.reg_read(a.UC_ARM_REG_LR))
u.hook_add(t.UC_HOOK_CODE,native_helpers)
t.sym.update(rat_explode=0x3bbe00,rat_after_explosion=0x2a57c8,rat_wait=0x26ffb8)
def rat():
    global animation_done
    t.setup();t.call('enemies_reset');t.h(t.ACTOR,0x108)
    t.h(t.ACTOR+0x1c,0x8023);t.w(t.ACTOR+0x148,0x657768+0x108*32)
    t.w(t.ACTOR+0x140,0x3a536c);t.w(t.ACTOR+0x144,0x3a5104)
    t.w(t.ACTOR+0x630,0x55ef28);t.w(t.BUS+12,t.r(t.BUS+12)|4)
    t.call('enemies_spawn',t.ACTOR,t.CTX)
    t.h(t.ACTOR+0x1c,1) # MM's init normalizes the original map parameters.
    t.call('enemies_tick',t.CTX,t.PLAYER);animation_done=False
    assert t.local().entries[0].params==0x8023 and t.local().entries[0].health==1

def health():
    t.call('mm_enemy_health_read',0x108,t.ACTOR,t.PLAYER);return t.r(t.PLAYER)

def hidden_wait():
    t.call('rat_after_explosion',t.ACTOR,t.CTX)
    assert t.r(t.ACTOR+0x630)==0x26ffb8 and t.r(t.ACTOR+0x144)==0
    assert struct.unpack('<H',u.mem_read(t.ACTOR+0x638,2))[0]==300
    assert health()==0,'hidden respawn wait must be a dead life'
    for _ in range(5):t.call('enemies_tick',t.CTX,t.PLAYER)
    assert t.local().entries[0].health==0 and t.local().entries[0].generation==1

def respawn():
    global animation_done
    t.h(t.ACTOR+0x638,1);t.call('rat_wait',t.ACTOR,t.CTX)
    assert t.r(t.ACTOR+0x144)==0x3a5104 and health()==0,'restoring draw alone is not a new life'
    animation_done=True;t.call('rat_wait',t.ACTOR,t.CTX)
    assert t.r(t.ACTOR+0x630)==0x55ef28 and health()==1
    t.call('enemies_tick',t.CTX,t.PLAYER)
    assert t.local().entries[0].generation==2 and t.local().entries[0].health==1

# Source: real local explosion never writes Actor HP to zero.
rat();t.call('rat_explode',t.ACTOR,t.CTX)
assert u.mem_read(t.ACTOR+0xbb,1)==b'\1'
assert t.r(t.ACTOR+0x630)==0x2a57c8
assert health()==0,'native explosion must publish a zero-health snapshot'
t.call('enemies_tick',t.CTX,t.PLAYER)
assert t.local().entries[0].health==0
hidden_wait();respawn()
# Receiver: run the same native explosion once, not once per incoming frame.
rat();bombs.clear();t.remote();t.call('enemies_tick',t.CTX,t.PLAYER)
assert len(bombs)==1 and bombs[0][2]==9,'remote death creates one native explosion'
assert t.r(BOMB+0x2c0)==0 and t.r(t.ACTOR+0x630)==0x2a57c8
hidden_wait();assert len(bombs)==1
respawn()
for _ in range(5):t.call('enemies_tick',t.CTX,t.PLAYER)
assert len(bombs)==1,'old zero must not kill the new life'
f=t.remote();assert f.entries[0].generation==2
t.call('enemies_tick',t.CTX,t.PLAYER)
assert len(bombs)==2 and t.local().entries[0].generation==2,'a second remote death must explode the new life'
print('ARM_REAL_BOMBCHU_NATIVE_EXPLOSION_HIDDEN_WAIT_RESPAWN_AND_SECOND_REMOTE_KILL_OK')

# The non-respawning variant is destroyed normally instead of entering a wait.
rat();t.h(t.ACTOR+0x1c,0);t.call('rat_explode',t.ACTOR,t.CTX)
assert health()==0
t.call('rat_after_explosion',t.ACTOR,t.CTX)
assert t.r(t.ACTOR+0x140)==0 and health()==0
t.call('enemies_tick',t.CTX,t.PLAYER)
assert t.local().entries[0].health==0 and t.local().entries[0].generation==1
print('ARM_REAL_BOMBCHU_NON_RESPAWNING_VARIANT_NATIVE_DESTRUCTION_OK')
