/* Layout and atlas helpers shared by the Multiplayer buttons drawn with the
 * game's layout engine (notebook, Quest Status). */
#ifndef MM_MENU_LAYOUT_H
#define MM_MENU_LAYOUT_H
#include <stdint.h>

/* The layout's pane of that name, or 0. */
uint32_t mm_layout_find_pane(uint32_t layout, const char *name);
/* The 4x4 block holding (x, y) of an ETC1A4 atlas of that width. */
uint8_t *mm_atlas_block(uint32_t pixels, unsigned width, unsigned x, unsigned y);
/* A text block base for mr_etc1a4_paint_text: one base colour with the widest
 * modifier table gives four levels, the stone's own tint (base - 47), a dark
 * outline, a soft edge and white ink. */
uint32_t mm_text_base(const uint8_t *stone);

#endif
