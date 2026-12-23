#ifndef MM_NAMEPLATES_H
#define MM_NAMEPLATES_H
#include "game_data/protocol.h"
void mm_nameplates_init(void);
void mm_nameplates_remove(unsigned slot);
void mm_nameplates_draw(unsigned slot,uint32_t player,uint32_t context,uint32_t environment,const PoseChannel *pose);
#endif
