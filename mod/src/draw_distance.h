#ifndef MM_DRAW_DISTANCE_H
#define MM_DRAW_DISTANCE_H
#include <stdint.h>
void draw_distance_init(void);
uint32_t draw_distance_scale(uint32_t bits);
uint32_t draw_distance_actor(uint32_t bits,uint32_t context);
uint32_t draw_distance_grass_squared(uint32_t bits,uint32_t context);
uint32_t draw_distance_rock_depth(uint32_t bits,uint32_t actor);
#endif
