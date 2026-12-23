#ifndef MM_NETWORK_H
#define MM_NETWORK_H
#include <stdint.h>
void mm_network_init(void);
void mm_network_presence_tick(void);
void mm_network_begin(void);
void mm_network_capture(uint32_t model,int primary);
void mm_network_end(void);
void mm_network_reset(void);
void mm_network_unavailable(void);
int mm_network_skeleton(uint32_t model);

void mm_network_horse_capture(uint32_t model);
#endif
