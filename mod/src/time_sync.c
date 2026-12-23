/* EUR0 native-clock adapter. No saved speed or day is ever replaced.
 * This runs on the game thread only, inside the native clock's permission gate. */
#include <modrelay/words.h>
#include "relay_config.h"
#include <modrelay/config.h>
#include "time_sync.h"
#include "enemies.h"
#include "game_data/protocol.h"
#include "game_data/time_sync.h"
#include "relay_gameplay.h"
#define U32(a) (*(volatile uint32_t *)(uintptr_t)(a))
#define U16(a) (*(volatile uint16_t *)(uintptr_t)(a))
#define U8(a) (*(volatile uint8_t *)(uintptr_t)(a))
#define BUS ((volatile SharedMemoryBus *)(uintptr_t)MP_GUEST_ADDRESS)
typedef struct {uint32_t context,scene,frame,active,allowed,native_step,step;TimeTarget target;} MMTimeState;
#define TS ((MMTimeState *)(uintptr_t)0x007ff000u)
static int pointer(uint32_t p){return p>=0x100000u && p<0x40000000u && !(p&3u);}
int mm_time_gameplay(uint32_t ctx) {
    if(!pointer(ctx) || U32(0x690a1c)!=ctx || U16(ctx+0xaac) || U16(ctx+0x86ac) ||
       U8(ctx+0xc4ca) || U8(ctx+0xc529) || U8(ctx+0xc85a) || U8(0x688654))return 0;
    uint32_t player=U32(ctx+0x20dc);
    if(!pointer(player) || U16(player)!=0 || U8(player+2)!=2)return 0;
    if(((int (*)(uint32_t))0x1e1108)(ctx) || ((int (*)(void))0x1f3d78)()!=-1)return 0;
    /* Native clock tolerates a few special message IDs; the online catch-up
     * does not: all active messages are outside normal gameplay. */
    uint32_t message=((uint32_t (*)(void))0x1c51d0)();
    if(!pointer(message) || !pointer(U32(message+0x2c)) || U16(U32(message+0x2c)+0x3f4))return 0;
    return 1;
}
int mm_time_publishable(void) {
    return mm_time_gameplay(U32(0x690a1c));
}
static int target(TimeTarget *out) {
    /* A network write in progress must not reset hysteresis at the start
     * threshold. Retain the last coherent command only until its own expiry. */
    for(unsigned attempt=0;attempt<3;attempt++) {
        uint32_t seq=BUS->time_target.seq;if(!seq || (seq&1u))continue;mr_config_fence();
        out->seq=seq;out->enabled=BUS->time_target.enabled;out->day=BUS->time_target.day;
        out->time=BUS->time_target.time;out->heartbeat=BUS->time_target.heartbeat;mr_config_fence();
        if(BUS->time_target.seq!=seq)continue;
        TS->target.seq=seq;TS->target.enabled=out->enabled;TS->target.day=out->day;
        TS->target.time=out->time;TS->target.heartbeat=out->heartbeat;
        break;
    }
    out->seq=TS->target.seq;out->enabled=TS->target.enabled;out->day=TS->target.day;
    out->time=TS->target.time;out->heartbeat=TS->target.heartbeat;
    return out->seq && out->enabled==1 && BUS->mod_heartbeat-out->heartbeat<=30u;
}
void mm_time_reset(void) {
    mr_zero_words(TS,sizeof(*TS));
}
void mm_time_init(void){mm_time_reset();}
void mm_time_begin(uint32_t ctx) {
    modrelay_config_tick();
    mm_relay_gameplay_receive();
    if(pointer(ctx))enemies_tick(ctx,U32(ctx+0x20dc));
    TS->allowed=TS->step=0;
    if(!pointer(ctx)){mm_time_reset();return;}
    uint32_t scene=U16(ctx+0x148);
    if(ctx!=TS->context || scene!=TS->scene)TS->active=0;
    TS->context=ctx;TS->scene=scene;TS->frame=U32(ctx+0x138);
}
void mm_time_advance(uint32_t ctx) {
    /* Exactly the original two additions, modulo u16, when not catching up. */
    uint32_t sctx=U32(0x66889c);
    uint32_t base=U16(sctx+0x32),extra=U16(0x7751e8);
    uint32_t native=(base+(base?extra:0u))&65535u;
    TimeTarget peer;peer.day=0;peer.time=0;uint32_t active=TS->active;
    uint32_t eligible=mm_time_sync_enabled() && mm_time_gameplay(ctx) && (base==1 || base==2) &&
        (extra==0 || extra==65535u) && target(&peer);
    uint32_t step=mp_time_step(U32(0x7751ec),U16(0x7751f8),peer.day,peer.time,native,eligible,&active);
    TS->active=active;TS->native_step=native;TS->step=step;TS->allowed=mm_time_gameplay(ctx) && base!=0;
    U16(0x7751f8)=(uint16_t)(U16(0x7751f8)+step);
    U16(0x77887a)=(uint16_t)(U16(0x77887a)+step);
}
void mm_time_end(uint32_t ctx) {
    if(!TS->allowed)TS->active=0;
    volatile GameClockState *c=&BUS->clock;uint32_t seq=(c->seq&~1u)+2;
    c->seq=seq-1;mr_config_fence();
    c->day=U32(0x7751ec);c->time=U16(0x7751f8);c->heartbeat=BUS->mod_heartbeat;
    c->gameplay=TS->allowed && mm_time_gameplay(ctx);c->valid=c->gameplay && c->day>=1 && c->day<=3;
    c->accelerating=c->valid && TS->active;c->step=TS->step;mr_config_fence();c->seq=seq;
    mm_relay_publish_gameplay_status();
    mm_relay_gameplay_publish();
}
uint32_t mm_time_npc_speed(uint32_t bits) {
    union {uint32_t bits;float value;} speed={.bits=bits};TimeTarget peer;
    if(mm_time_sync_enabled() && TS->active && TS->allowed && pointer(TS->context) && U32(TS->context+0x138)==TS->frame &&
       U16(TS->context+0x148)==TS->scene && mm_time_gameplay(TS->context) && target(&peer) && speed.value==(float)TS->native_step)
        speed.value=(float)TS->step;
    return speed.bits;
}
