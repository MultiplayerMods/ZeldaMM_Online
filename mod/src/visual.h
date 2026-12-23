#ifndef MM_VISUAL_H
#define MM_VISUAL_H
#include <stdint.h>
#define MM_STATE_ADDRESS 0x007e0000u
typedef struct {uint32_t form,held_item,shield,mask;} MMAppearance;
typedef struct {
    uint32_t enabled,frame,context,player,scene,form,primary;
    uint32_t in_player,busy,pending_primary,source_seen;
    MMAppearance captured_appearance;
    uint32_t visibility_frame,visibility_model,visibility_count,visibility_mask[4];
} MMVisualState;
_Static_assert(sizeof(MMVisualState)<=0x10000,"Visual state exceeds reserved memory");
void mm_init(void);
void mm_title_init(void);
void mm_notebook_init(void);
void mm_quest_init(void);
void mm_player_begin(uint32_t player,uint32_t context);
void mm_player_end(void);
void mm_player_destroy(uint32_t player);
void mm_model_destroy(uint32_t unused,uint32_t model);
void mm_release_remote_model(uint32_t model);
void mm_model_after(uint32_t model);
void mm_skeleton_after(uint32_t model);

void mm_visibility_begin(uint32_t player);
void mm_visibility_change(uint32_t model,uint32_t mesh,uint32_t visible,uint32_t caller);
#endif
