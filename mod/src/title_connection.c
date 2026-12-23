/* Connection button on the EUR0 file-select screen. The three-file screen
 * keeps the sub-menu's Copy button loaded but off screen: this moves it to the
 * bottom right, repaints its label and adds it to the native navigation.
 * A or a tap opens the keyboard for the server address, or disconnects. */
#include "relay_config.h"
#include <modrelay/pica_texture.h>
#include <stdbool.h>
#include <stdint.h>
#include "connection.h"
#include "connection_labels.h"
#include "menu_connection.h"

#define U8(a) (*(uint8_t *)(uintptr_t)(a))
#define U16(a) (*(uint16_t *)(uintptr_t)(a))
#define U32(a) (*(uint32_t *)(uintptr_t)(a))
#define F32(a) (*(float *)(uintptr_t)(a))

/* MenuFileSelecterState */
enum { MenuLayout = 0x1c, MenuPopup = 0x30, MenuCopyButton = 0x3c, MenuCursor = 0x5a0,
       MenuCursorMove = 0x5a8, MenuCursorShape = 0x5ac, MenuScreen = 0x5bc,
       MenuNextScreen = 0x5bd, MenuIndex = 0x5c8, MenuConfirming = 0x5d2 };
/* Layout pane: position, then one bit per changed and per zero component. */
enum { PaneParent = 8, PaneX = 0x3c, PaneY = 0x40, PaneChanged = 0x84, PaneZero = 0x88,
       PanePosition = 0x300 };
/* Native button: its touch state follows the hit pane wherever it moves. */
enum { ButtonTouch = 0x178, ButtonInside = 0x179, ButtonFace = 0x1b0 };
enum { TouchPressed = 1, TouchReleased = 0xff };
enum { PlayerPlaying = 8 };
enum { InputTouchLock = 0x1c, InputButtonLock = 0x20, InputPressed = 0x34 };
enum { PadA = 1, PadB = 2, PadUp = 0x40000040, PadDown = 0x80000080 };
enum { SoundMove = 0x10007a5, SoundConfirm = 0x10007a7 };
enum { CapturedButton = 0x656010, LastFile = 2 };

/* The sub-menu shows Copy at (68,120) inside start_g, which waits at x=320. */
/* The file select atlas: RGBA8, 512 pixels wide. */
enum { AtlasWidth = 512 };
enum { NativeX = 68, NativeY = 120, StartOffscreen = 320, ButtonX = 232, ButtonY = 203 };
/* Face art: every language keeps its text inside these rows, and the first
 * six body columns are plain stone. */
enum { FaceWidth = 80, FaceHeight = 34, TextTop = 11, TextBottom = 27, BodyLeft = 4,
       BodyRight = 76, PlainColumns = 6, LabelLeft = 7, LabelTop = 12 };
/* Eight rows of the 512-texel RGBA atlas. */
enum { TileRowBytes = 512 * 8 * 4 };

typedef struct {
    uint32_t copy_group, start_group;
    uint32_t focus, painted, wrap_to_button;
} TitleState;
#define STATE ((TitleState *)(uintptr_t)0x007fd000u)

extern void mm_player_frame(uint32_t player, float frame);

void mm_title_init(void) {
    *STATE = (TitleState){0};
}

static uint32_t find_pane(uint32_t layout, const char *name) {
    return ((uint32_t (*)(uint32_t, const char *))0x13be78)(layout, name);
}

static void play_sound(uint32_t sound) {
    ((void (*)(uint32_t))0x2006e4)(sound);
}

static void move_pane(uint32_t pane, float x, float y) {
    F32(pane + PaneX) = x;
    F32(pane + PaneY) = y;
    U32(pane + PaneChanged) |= PanePosition;
    U32(pane + PaneZero) = (U32(pane + PaneZero) & ~(uint32_t)PanePosition) |
        (x == 0.0f ? 0x100u : 0u) | (y == 0.0f ? 0x200u : 0u);
}

static bool button_shown(void) {
    return STATE->copy_group && F32(STATE->copy_group + PaneX) == (float)(ButtonX - NativeX - StartOffscreen);
}

unsigned mm_menu_label_ink(unsigned label, int x, int y) {
    if (x < 0 || x >= LabelWidth || y < 0 || y >= LabelHeight) return 0;
    return (label_masks[label][y][x / 2] >> ((x & 1) ? 0 : 4)) & 15;
}

static unsigned outline(unsigned label, int x, int y) {
    unsigned widest = 0;
    for (int dy = -2; dy <= 2; ++dy) for (int dx = -2; dx <= 2; ++dx) {
        if ((dx < 0 ? -dx : dx) + (dy < 0 ? -dy : dy) > 2) continue;
        const unsigned sample = mm_menu_label_ink(label, x + dx, y + dy);
        if (sample > widest) widest = sample;
    }
    return widest;
}

static uint8_t *texel(uint32_t pixels, unsigned x, unsigned y) {
    return (uint8_t *)(uintptr_t)(pixels + mr_pica_texel(AtlasWidth, x, y) * 4);
}

/* Rewrites the text rows of the Copy face in the texture the GPU samples:
 * label 0 restores the game's art, the others draw a mm_menu_label label over
 * plain stone. The loader keeps its own copy of the pixels, which stays
 * untouched and serves as the source. Texels are stored A, B, G, R, in rows
 * of 8x8 tiles that are written back for the GPU. */
static void paint_label(uint32_t menu, unsigned label) {
    static const uint8_t ink_colour[] = {232, 232, 232}, outline_colour[] = {57, 32, 18};
    const uint32_t geometry = U32(U32(U32(menu + MenuCopyButton) + ButtonFace) + 0x28);
    const uint32_t texture = U32(geometry + 0x10), descriptor = U32(texture + 0x4c);
    if (U32(texture + 4) != 0x62787463 || U32(descriptor + 0x10) != 0x01000200) return;
    const uint32_t source = U32(descriptor + 0x14), pixels = U32(descriptor + 0x20);
    const unsigned left = (unsigned)(F32(geometry + 0x28) * 512.0f);
    const unsigned top = (unsigned)(F32(geometry + 0x2c) * 256.0f);
    if (left > 512 - FaceWidth || top > 256 - FaceHeight) return;
    for (unsigned y = TextTop; y < TextBottom; ++y) for (unsigned x = BodyLeft; x < BodyRight; ++x) {
        const unsigned from = label ? BodyLeft + (x - BodyLeft) % PlainColumns : x;
        const uint8_t *in = texel(source, left + from, top + y);
        uint8_t *out = texel(pixels, left + x, top + y);
        const unsigned text = label ? mm_menu_label_ink(label - 1, (int)x - LabelLeft, (int)y - LabelTop) : 0;
        const unsigned edge = label ? outline(label - 1, (int)x - LabelLeft, (int)y - LabelTop) : 0;
        out[0] = in[0];
        for (unsigned i = 0; i < 3; ++i) {
            const unsigned shaded = (in[1 + i] * (15 - edge) + outline_colour[i] * edge + 7) / 15;
            out[1 + i] = (uint8_t)((shaded * (15 - text) + ink_colour[i] * text + 7) / 15);
        }
    }
    const unsigned first = (top + TextTop) / 8, last = (top + TextBottom - 1) / 8;
    mm_menu_flush(pixels + first * TileRowBytes, (last - first + 1) * TileRowBytes);
    STATE->painted = label;
}

/* The cursor takes the shape the sub-menu gives it on Copy, moved with the button. */
static void focus_button(uint32_t menu) {
    STATE->focus = 1;
    // Settle the cursor on its file first: a finished move animation still
    // offsets the pane until the native placement clears it.
    ((void (*)(uint32_t, uint32_t))0x5b78cc)(menu, U32(menu + MenuIndex));
    mm_player_frame(U32(menu + MenuCursorShape), 2.0f);
    move_pane(U32(menu + MenuCursor), ButtonX - NativeX, ButtonY - NativeY);
}

/* The native placement only sets the cursor's height, so the sideways
 * offset has to be taken back here. */
static void release_cursor(uint32_t menu) {
    const uint32_t cursor = U32(menu + MenuCursor);
    STATE->focus = 0;
    mm_player_frame(U32(menu + MenuCursorShape), 0.0f);
    move_pane(cursor, 0.0f, F32(cursor + PaneY));
}

static void return_to_file(uint32_t menu) {
    release_cursor(menu);
    ((void (*)(uint32_t, uint32_t))0x5b78cc)(menu, U32(menu + MenuIndex));
}

/* Runs before the native three-file handler, after the touch dispatch.
 * Returns true when that handler must not see this frame's input. */
bool mm_title_before(uint32_t menu, uint32_t context) {
    STATE->wrap_to_button = 0;
    if (!U32(menu + MenuLayout) || !button_shown()) return false;
    // A native handler moved the cursor to a file, for instance on a tap.
    if (STATE->focus && F32(U32(menu + MenuCursor) + PaneY) != (float)(ButtonY - NativeY))
        release_cursor(menu);

    const uint32_t button = U32(menu + MenuCopyButton);
    if (U8(button + ButtonTouch) == TouchPressed && !STATE->focus) focus_button(menu);
    if (U8(button + ButtonTouch) == TouchReleased && U8(button + ButtonInside)) {
        mm_menu_toggle_connection();
    }

    // The native handler ignores the pad under these conditions.
    const uint32_t input = U32(U32(context + 4) + 0x16c);
    if (U8(menu + MenuConfirming) || U8(U32(menu + MenuPopup) + 0x175) ||
        U8(U32(menu + MenuCursorMove) + PlayerPlaying) ||
        U16(input + InputTouchLock) || U16(input + InputButtonLock)) return false;
    const uint32_t pressed = U32(input + InputPressed);
    if (STATE->focus) {
        if (pressed & PadA) {
            mm_menu_toggle_connection();
            return true;
        }
        if ((pressed & PadB) || U32(CapturedButton)) return false;
        if (pressed & PadUp) {
            return_to_file(menu);
            play_sound(SoundMove);
            return true;
        }
        // Down wraps to the first file the native way, from the last one.
        if (pressed & PadDown) return_to_file(menu);
        return false;
    }
    if ((pressed & (PadA | PadB)) || U32(CapturedButton)) return false;
    if ((pressed & PadDown) && U32(menu + MenuIndex) == LastFile) {
        focus_button(menu);
        play_sound(SoundMove);
        return true;
    }
    // Up from the first file wraps natively to the last one, then to the button.
    STATE->wrap_to_button = (pressed & PadUp) && U32(menu + MenuIndex) == 0;
    return false;
}

void mm_title_after(uint32_t menu) {
    // The gameplay hooks do not run on this screen.
    modrelay_config_tick();
    mm_connection_poll();
    const uint32_t layout = U32(menu + MenuLayout);
    if (!layout) return;
    if (!button_shown()) {
        // A new menu, or the button was handed back: nothing of ours remains.
        STATE->copy_group = find_pane(layout, "btn_copy_g");
        STATE->start_group = STATE->copy_group ? U32(STATE->copy_group + PaneParent) : 0;
        STATE->focus = STATE->painted = 0;
        if (!STATE->start_group) return;
    }
    const bool available = !U8(menu + MenuScreen) && !U8(menu + MenuNextScreen) &&
        F32(STATE->start_group + PaneX) == (float)StartOffscreen;
    if (!available) {
        // The sub-menu slides start_g in and needs its Copy button back.
        if (button_shown()) {
            if (STATE->focus) return_to_file(menu);
            move_pane(STATE->copy_group, 0.0f, 0.0f);
            paint_label(menu, 0);
        }
        return;
    }
    if (!button_shown())
        move_pane(STATE->copy_group, ButtonX - NativeX - StartOffscreen, ButtonY - NativeY);
    const unsigned label = mm_menu_label();
    if (STATE->painted != label) paint_label(menu, label);
    if (STATE->wrap_to_button && U32(menu + MenuIndex) == LastFile) focus_button(menu);
}
