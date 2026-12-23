/* MM3D engine adapter of the shared enemy runtime (zelda3ds/enemy_runtime.h). */
#include "enemy_death.h"
#include "game_data/protocol.h"
#include "game_data/enemy_sync.h"
#include "time_sync.h"
#define MP_ENEMY_STATE_ADDRESS 0x00b58000u
#define MP_ENEMY_LEDGER_MAX 256u
#define MP_ENEMY_LIST(context,category) ((context)+0x20c4+(category)*12)
#define MP_ENEMY_NEXT 0x134
#define MP_ENEMY_DESTROYED 0x138
#define U32(a) (*(uint32_t *)(uintptr_t)(a))
#define U8(a) (*(uint8_t *)(uintptr_t)(a))
static uint32_t enemy_profile_type(uint32_t actor) {
    uint32_t profile=U32(actor+0x148);
    if(profile<0x657768 || profile>=0x657768+0x253*0x20 || ((profile-0x657768)&31u))return 0xffff;
    uint32_t type=(profile-0x657768)/0x20;
    return *(uint16_t *)(uintptr_t)actor==type?type:0xffff;
}
static void enemy_zone(uint32_t context,uint32_t *scene,uint32_t *room,uint32_t *age) {
    if(context){*scene=*(uint16_t *)(context+0x148);*room=U8(context+0xc260);}
    *age=0;
}
static void enemy_zone_reset(void) {}
static void enemy_spawned(uint32_t type) {(void)type;}
static int enemy_health_read(uint32_t type,uint32_t actor,uint32_t *health) {
    return mm_enemy_health_read(type,actor,health);
}
static int enemy_health_write(uint32_t type,uint32_t actor,uint32_t health) {
    return mm_enemy_health_write(type,actor,health);
}
static int enemy_die(uint32_t type,uint32_t actor,uint32_t context) {
    return mm_enemy_die(type,actor,context)?1:0;
}
static int enemy_wait(uint32_t type,uint32_t actor,uint32_t context,uint32_t player,uint32_t pending,uint32_t lower) {
    (void)type;
    if(!mm_time_gameplay(context))return pending || lower;
    // Let any grabbing/swallowing enemy release Link before applying HP.
    return (pending || lower) && player && (U32(player+0x128)==actor || U32(player+0x12c)==actor);
}
#include <zelda3ds/enemy_runtime.h>
_Static_assert(sizeof(EnemyState)<=0x8000,"MM enemy ledger exceeds reserve");
_Static_assert(sizeof(EnemySyncBus)<=0x5000,"Enemy bus exceeds reserve");
