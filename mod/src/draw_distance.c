#include "draw_distance.h"
#include <modrelay/config.h>
#include "game_data/draw_distance.h"
#include "visual.h"
#define BUS ((volatile mr_distance_bus *)MP_DISTANCE_ADDRESS)
#define VS ((volatile MMVisualState *)MM_STATE_ADDRESS)
_Static_assert(MP_DISTANCE_ADDRESS>=0xbc0000+123144,"Names/distance overlap");
_Static_assert(MP_DISTANCE_ADDRESS+sizeof(mr_distance_bus)<=0xbe1000,"Distance reserve overflow");
void draw_distance_init(void){mr_distance_init(BUS);}
uint32_t draw_distance_scale(uint32_t bits){return mr_distance_scale(BUS,bits);}
uint32_t draw_distance_actor(uint32_t bits,uint32_t context){
    return context && context==VS->context?draw_distance_scale(bits):bits;
}
/* The projection is deliberately native: MM's fog depends on its depth mapping. */
uint32_t draw_distance_grass_squared(uint32_t bits,uint32_t context){
    if(!context || context!=VS->context || (bits&0x80000000u) || bits>=0x7f800000u)return bits;
    union {uint32_t bits;float value;} distance,factor;
    distance.bits=bits;factor.bits=draw_distance_scale(0x3f800000u);
    if(factor.value==1.0f)return bits;
    distance.value/=factor.value*factor.value;return distance.bits;
}

/* Per-object visual fade checks; never change Actor.projectedPos or physics. */
uint32_t draw_distance_rock_depth(uint32_t bits,uint32_t actor){
    if(!VS->context || VS->context!=*(volatile uint32_t *)0x690a1c ||
       (bits&0x80000000u) || bits>=0x7f800000u)return bits;
    unsigned type=*(const uint16_t *)actor;
    if(type!=0x7c && type!=0x67 && type!=0xa9 && type!=0x106)return bits;
    union {uint32_t bits;float value;} depth,factor;
    depth.bits=bits;factor.bits=draw_distance_scale(0x3f800000u);
    if(factor.value==1.0f)return bits;
    depth.value/=factor.value;return depth.bits;
}
