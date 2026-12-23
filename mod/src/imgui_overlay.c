/* MM EUR0 supplies its native nngx entry points to the shared ImGui backend.
 * Addresses and the 0x1c-byte request ABI were checked in Ghidra and in Citra.
 * MM reuses its VRAM targets: draw as the bottom transfer is queued, before
 * the CPU generates later passes. Frame-end rendering is too late here. */
#include "imgui_overlay.h"
#include "connection.h"
#include "hub.h"
#include "game_data/relay_config_address.h"
#include <modrelay/imgui_3ds.h>
#include <modrelay/ui/game_hub.h>
#include <zelda3ds/hub_style.h>

enum { ImguiZone = 0x1470000, ImguiZoneSize = 0x100000, GpuMemory = 0x60000 };

static void invalidate_state(void) {
    ((void (*)(uint32_t))0x129ba0)(0x3fff);
}

void mm_imgui_init(void) {
    const mr_imgui_3ds_setup setup = {
        0x10002000, 0x6b0828, (void *)ImguiZone, ImguiZoneSize, GpuMemory,
        0x7b2700, 0x1366f4, 0x14882c, invalidate_state, 0
    };
    /* MM leaves its native reserve unmapped, so its GPU pages are already
     * available for linear allocation. No CPU-heap release callback is needed. */
    mr_imgui_3ds_install(&setup);
    /* The link asks for the server's address itself; the Hub's keyboard
     * types the chat's messages and the player's name. */
    const mr_game_hub_setup hub = {(const void *)MM_PROFILE_ADDRESS, (mr_config_bus *)RELAY_CONFIG_ADDRESS,
                                   mm_link(), zelda3ds_hub_style(), "fr", MM_CHAT->magic[0] ? MM_CHAT : 0,
                                   mm_text_keyboard, MM_REMOTE->magic[0] ? MM_REMOTE : 0};
    mr_game_hub_start(&hub);
}

__attribute__((section(".text.hooks")))
void mm_imgui_transfer_hook(uint32_t list, uint32_t source, uint32_t input_width, uint32_t input_height,
    uint32_t input_format, uint32_t destination, uint32_t output_width, uint32_t output_height,
    uint32_t output_format, uint32_t mode, uint32_t flags, uint32_t layout) {
    typedef void (*Transfer)(uint32_t, uint32_t, uint32_t, uint32_t, uint32_t, uint32_t,
                            uint32_t, uint32_t, uint32_t, uint32_t, uint32_t, uint32_t);
    ((Transfer)0x148bf8)(list, source, input_width, input_height, input_format, destination,
                       output_width, output_height, output_format, mode, flags, layout);
    if (output_width == 240 && output_height == 320)
        mr_imgui_3ds_present_before_transfer();
}

__attribute__((section(".text.hooks"))) int mm_imgui_touch_hook(void *reader, uint8_t *status) {
    const int count = ((int (*)(void *, uint8_t *))0x122678)(reader, status);
    const uint16_t x = (uint16_t)(status[0] | status[1] << 8);
    const uint16_t y = (uint16_t)(status[2] | status[3] << 8);
    if (count && mr_imgui_3ds_block_touch(status[4] != 0, x, y)) status[4] = 0;
    return count;
}

__attribute__((section(".text.hooks"))) int mm_imgui_pad_hook(void *reader, uint32_t *status) {
    /* MM's reader merges old/new-3DS input before this return: circle pad and
     * C-stick at +0/+4, held/pressed/released at +8/+12/+16. Native history is
     * updated before filtering, so a held button is not replayed on release. */
    const int count = ((int (*)(void *, uint32_t *))0x121e08)(reader, status);
    if (count && mr_imgui_3ds_pad_captured())
        for (unsigned i = 0; i < 5; ++i) status[i] = 0;
    return count;
}
