#ifndef MM_ENEMY_NATIVE_H
#define MM_ENEMY_NATIVE_H
#include <stdint.h>
#define U32(a) (*(uint32_t *)(uintptr_t)(a))
#define U16(a) (*(uint16_t *)(uintptr_t)(a))
#define U8(a) (*(uint8_t *)(uintptr_t)(a))
#define F32(a) (*(float *)(uintptr_t)(a))
#define CALL1(f,a) ((void (*)(uint32_t))(uintptr_t)(f))(a)
#define CALL2(f,a,b) ((void (*)(uint32_t,uint32_t))(uintptr_t)(f))(a,b)
#define CALL3(f,a,b,c) ((void (*)(uint32_t,uint32_t,uint32_t))(uintptr_t)(f))(a,b,c)
#define CALL4(f,a,b,c,d) ((void (*)(uint32_t,uint32_t,uint32_t,uint32_t))(uintptr_t)(f))(a,b,c,d)
static inline void notice(uint32_t a,uint32_t ctx,uint32_t sound) {
    CALL2(0x389ac0,ctx,a);U32(a+4)&=~1u;
    if(sound)CALL2(0x226210,a,sound);
}
static inline void filter(uint32_t a) {
    ((void (*)(uint32_t,uint32_t,uint32_t,uint32_t,uint32_t))0x51e214)(a,0x400000,0xa0,0,0x15);
}
static inline void animation(uint32_t util,uint32_t index,uint32_t end_offset,uint32_t actor) {
    CALL2(0x5153c8,util,index);
    if(end_offset)F32(actor+end_offset)=(float)((int (*)(uint32_t,uint32_t))0x240dd4)(util,index);
}
extern void mm_enemy_resource(uint32_t util,uint32_t resource,uint32_t morph);
extern void mm_enemy_anim_segment(uint32_t util,uint32_t index,uint32_t mode,uint32_t start,uint32_t end);
extern float mm_enemy_sin(uint32_t angle);
extern float mm_enemy_cos(uint32_t angle);
#endif
