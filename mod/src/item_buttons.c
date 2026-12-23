/* ZL and ZR use the items on I and II, as Y and X use theirs, on top of the
 * touch buttons. Each update, while its input is live, the player copies the
 * touch buttons from the bottom screen (0x20bd20) into an object it reads: a
 * byte of those held, then a byte of those pressed this frame (I bit 0, II
 * bit 1). The player's call to that copy comes here: ZL and ZR, from the pad
 * the player has just read, are added to the copy. The pad reader no longer
 * copies ZL and ZR onto L and R then. When the player turns the comfort
 * option off, ZL and ZR are L and R again, as natively. While the Hub is
 * open, ZL and ZR turn its tabs. */
#include <stdint.h>
#include "hub.h"
#include <modrelay/ui/game_hub.h>
#include "item_buttons.h"
#include "relay_config.h"

#define U8(a) (*(volatile uint8_t *)(uintptr_t)(a))
#define U32(a) (*(volatile uint32_t *)(uintptr_t)(a))

/* The player's pad: buttons held, then pressed. */
enum { Pad = 0x7ac22c, PadHeld = 8, PadPressed = 12, TouchHeld = 0, TouchPressed = 1 };
enum { ZL = 1u << 14, ZR = 1u << 15, ButtonI = 1, ButtonII = 2 };

static uint32_t items(uint32_t buttons) {
    return (buttons & ZL ? ButtonI : 0) | (buttons & ZR ? ButtonII : 0);
}

void mm_item_buttons_copy(uint32_t source, uint32_t touch) {
    ((void (*)(uint32_t, uint32_t))0x20bd20)(source, touch);
    if (!mm_item_buttons_enabled() || mr_game_hub_is_open()) return;
    U8(touch + TouchHeld) |= items(U32(Pad + PadHeld));
    U8(touch + TouchPressed) |= items(U32(Pad + PadPressed));
}

/* In place of the pad reader's copy of ZL onto L and ZR onto R, in the
 * buttons held, pressed and released. */
void mm_item_buttons_shoulders(uint32_t status) {
    if (mm_item_buttons_enabled()) return;
    for (unsigned word = 8; word <= 16; word += 4) {
        uint32_t buttons = U32(status + word);
        if (buttons & ZL) buttons |= 1u << 9;
        if (buttons & ZR) buttons |= 1u << 8;
        U32(status + word) = buttons;
    }
}
