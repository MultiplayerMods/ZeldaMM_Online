#include "enemy_death.h"
#include "game_data/enemy_catalog.h"
#include "enemy_native.h"
/* Enemies without a native HP byte expose one life, or a count of living
 * members for the moth swarm. A native fatal state is the zero-health value. */
static int virtual_state(uint32_t type,uint32_t a,uint32_t *value) {
    switch(type) {
    case 0x26:*value=U32(a+0x4ec)!=0x2a42e8 && U32(a+0x4ec)!=0x37c70c;return 1;
    case 0x37:
        if(!U32(a+0x29c))return -1;
        *value=0;
        for(unsigned i=0;i<3;i++)if(!U8(a+0x216+i*0x24))++*value;
        return 1;
    case 0x38:*value=U32(a+0x4f4)!=0x54dad0;return 1;
    case 0x4c: {
        uint32_t action=U32(a+0x3d0);
        *value=action!=0x5554fc && action!=0x33b5c4 && action!=0x335f08 && action!=0x3bcdd0;return 1;
    }
    case 0xf0:*value=U32(a+0x328)!=0x54eae8;return 1;
    case 0x108: {
        /* Real Bombchu keeps Actor.health at 1 after a local explosion. Its
         * explosion completion and hidden respawn wait are a dead life too.
         * Draw is restored before the emergence animation has completed. */
        uint32_t action=U32(a+0x630);
        *value=action!=0x2a7f74 && action!=0x2a57c8 && action!=0x26ffb8;
        return 1;
    }
    case 0x13d:*value=U32(a+0xa40)!=0x335d30;return 1;
    case 0x162:*value=U32(a+0x55c)!=0x54fa40;return 1;
    case 0x190:
        if(U32(a+0x140)!=0x4f4f18)return -1;
        *value=U32(a+0xefc)!=0x3bdc1c && U32(a+0xefc)!=0x3813dc;return 1;
    case 0x1cc: {
        unsigned count=U16(a+0x1c);if(count>20)return -1;
        *value=0;
        for(unsigned i=0;i<count;i++) {
            uint32_t moth=a+0x214+i*0x44;
            if(U8(moth+0x24)==1 && U16(moth+0x2a)<12)++*value;
        }return 1;
    }
    default:return 0;
    }
}
int mm_enemy_health_read(uint32_t type,uint32_t actor,uint32_t *health) {
    const EnemyType *kind=mp_enemy_type(type);if(!kind)return 0;
    if(!U32(actor+0x140)){*health=0;return 1;}
    int special=virtual_state(type,actor,health);if(special)return special>0;
    uint32_t value=U8(actor+0xbb);
    /* Bosses and several ordinary enemies subtract signed HP before clamping. */
    if(value>127)value=0;
    *health=value;return 1;
}
int mm_enemy_health_write(uint32_t type,uint32_t actor,uint32_t health) {
    if(!mp_enemy_supported(type) || health>127)return 0;
    if(type==0x37) {
        uint32_t current,collider=U32(actor+0x29c);
        if(!collider || virtual_state(type,actor,&current)<1 || health>current)return 0;
        for(unsigned i=0;i<3 && current>health;i++) {
            uint32_t effect=actor+0x214+i*0x24;
            if(U8(effect+2))continue;
            U8(collider+i*0x50+0x16)&=~3u;U8(collider+i*0x50+0x15)&=~3u;
            U32(effect+0x14)=0xbf800000;U8(effect+2)=1;
            U16(effect+0x1e)=U16(actor+0xc2);U16(effect+0x22)=0x5a;--current;
        }
        uint32_t parent=U32(actor+0x128);
        if(current<2 && U8(actor+0x1fd) && parent && U16(parent)==0x36) {
            U8(actor+0x1fd)=0;
            if(U16(parent+0x1c))--U16(parent+0x1c);
        }
    }
    if(type==0x1cc) {
        uint32_t current;if(virtual_state(type,actor,&current)<1 || health>current)return 0;
        unsigned count=U16(actor+0x1c);
        for(unsigned i=0;i<count && current>health;i++) {
            uint32_t moth=actor+0x214+i*0x44;
            if(U8(moth+0x24)!=1 || U16(moth+0x2a)>=12)continue;
            /* Start the same burn timer as the native torch collision. */
            U8(moth+0x24)=2;U16(moth+0x2a)=12;--current;
        }
    }
    U8(actor+0xbb)=(uint8_t)health;return 1;
}
