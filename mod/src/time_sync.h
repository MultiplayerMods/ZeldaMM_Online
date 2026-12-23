#ifndef MM_TIME_SYNC_H
#define MM_TIME_SYNC_H
#include <stdint.h>
int mm_time_gameplay(uint32_t context);
int mm_time_publishable(void);
void mm_time_init(void);
void mm_time_reset(void);
void mm_time_begin(uint32_t context);
void mm_time_advance(uint32_t context);
void mm_time_end(uint32_t context);
uint32_t mm_time_npc_speed(uint32_t bits);
#endif
