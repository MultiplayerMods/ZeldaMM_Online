#ifndef MM_SONG_SYNC_H
#define MM_SONG_SYNC_H
#include <stdint.h>
void mm_song_init(void);
void mm_song_window_before(uint32_t window);
void mm_song_window_after(uint32_t window);
void mm_song_choice_before(uint32_t window);
void mm_song_choice_after(uint32_t window);
void mm_song_spawned(uint32_t actor,uint32_t context);
void mm_song_actor_before(uint32_t actor,uint32_t context,uint32_t handler);
void mm_song_actor_after(uint32_t actor,uint32_t context);
void mm_song_effect_ended(uint32_t actor,uint32_t context);
#endif
