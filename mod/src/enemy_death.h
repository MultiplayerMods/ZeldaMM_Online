#ifndef MM_ENEMY_DEATH_H
#define MM_ENEMY_DEATH_H
#include <stdint.h>
/* Health and death of each enemy kind, by catalog type. */
int mm_enemy_health_read(uint32_t type,uint32_t actor,uint32_t *health);
int mm_enemy_health_write(uint32_t type,uint32_t actor,uint32_t health);
int mm_enemy_die(uint32_t type,uint32_t actor,uint32_t context);
int mm_enemy_die_extra(uint32_t type,uint32_t actor,uint32_t context);
int mm_enemy_die_boss(uint32_t type,uint32_t actor,uint32_t context);
#endif
