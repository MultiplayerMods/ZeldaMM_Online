#ifndef MM_ITEM_BUTTONS_H
#define MM_ITEM_BUTTONS_H
#include <stdint.h>

/* The player update's copy of the touch buttons I and II, with ZL and ZR. */
void mm_item_buttons_copy(uint32_t source, uint32_t touch);
/* The pad reader's copy of ZL and ZR onto L and R, when the option is off. */
void mm_item_buttons_shoulders(uint32_t status);

#endif
