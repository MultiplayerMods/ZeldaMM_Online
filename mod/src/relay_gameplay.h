#ifndef MM_RELAY_GAMEPLAY_H
#define MM_RELAY_GAMEPLAY_H

#include <stdint.h>

/* 2: pose format 6 (materials sent only when they change). */
#define MM_RELAY_PROTOCOL 2u
#define MM_RELAY_AUX_MASK ((1u << 1) | (1u << 3) | (1u << 4) | (1u << 5))
#define MM_RELAY_LANES 4u

struct mr_memory_bus;
void mm_relay_gameplay_init(void);
/* Name, clock, enemy and song lanes, for the transport to bind. */
void mm_relay_lanes(struct mr_memory_bus *lanes[MM_RELAY_LANES]);
void mm_relay_gameplay_receive(void);
void mm_relay_gameplay_publish(void);
void mm_relay_set_session(uint32_t session);
void mm_relay_set_time(uint32_t enabled);
void mm_relay_set_enemies(uint32_t enabled);
void mm_relay_set_songs(uint32_t enabled);
void mm_relay_set_choice(int song, unsigned bit, uint32_t enabled);
void mm_relay_set_name(const char *name);
void mm_relay_name_for_pose(unsigned slot, uint32_t peer, uint32_t epoch);

#endif
