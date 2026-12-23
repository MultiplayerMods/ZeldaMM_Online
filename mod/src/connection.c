/* Native connection of the EUR0 game, as in Ocarina of Time 3D. The keyboard
 * runs on the game thread, bracketed like the game's own keyboard on the file
 * screen. The game's APT thread is hooked so it leaves the keyboard's
 * parameters alone. */
#include "connection.h"
#include "hub.h"
#include <modrelay/ui/game_hub.h>
#include "menu_connection.h"
#include "relay_gameplay.h"
#include "game_data/protocol.h"
#include "game_data/relay_config_address.h"
#include <modrelay/native.h>
#include <modrelay/nickname.h>
#include <modrelay/settings.h>

/* Just above the game thread (0x30). Below it, the link only runs while the
 * game waits, and every pose the game publishes in the middle of packing the
 * last one throws that work away: poses then leave seconds apart. */
enum { NetworkStack = 0x4000, NetworkPriority = 0x2f };
enum { Capacity = sizeof(PoseChannel), LaneReserve = 0x8000 };
/* The game's APT thread waits on this event before calling its parameter
 * callback. The keyboard reuses the game's GSP session. */
enum { AptParameterEvent = 0x7bff48, GspHandle = 0x6b0828, GxStateAll = 0x3fff };
enum { SoundConfirm = 0x10007a7 };

typedef struct {
    uint32_t keyboard_active;
    /* Heap pages the game leaves unmapped for the keyboard and SOC. */
    uint32_t native_heap;
    uint32_t initialized;
    mr_link link;
    mr_transport transport;
    mr_3ds_native native;
    uint32_t network_stack[NetworkStack / 4];
    uint8_t rx[Capacity + MR_RELAY_HEADER_SIZE], tx[Capacity + MR_RELAY_HEADER_SIZE];
    uint32_t mailboxes[(MR_BUS_BYTES(Capacity) + LaneReserve) / 4];
    /* Last server address and settings, in the game's save data. */
    mr_settings saved;
} Connection;

#define STATE ((Connection *)(uintptr_t)MM_CONNECTION_ADDRESS)
#define CONFIG ((const mr_config_bus *)RELAY_CONFIG_ADDRESS)
mr_transport *const mm_transport = &STATE->transport;
_Static_assert(offsetof(Connection, keyboard_active) == 0, "Update the APT hook");
_Static_assert(offsetof(Connection, native_heap) == 4, "Update the heap hook");
_Static_assert(offsetof(Connection, link) == 12, "Update the connection test");
_Static_assert(MM_CONNECTION_ADDRESS + sizeof(Connection) <= MM_CONNECTION_END,
               "Connection storage exceeds BSS");

_Static_assert(MM_CHAT_ADDRESS + sizeof(mr_chat) <= MM_REMOTE_ADDRESS &&
               MM_REMOTE_ADDRESS + sizeof(mr_remote) <= MM_CHAT_END && MM_CHAT_END <= MM_CONNECTION_ADDRESS,
               "Chat storage exceeds its reserve");

mr_link *mm_link(void) {
    return &STATE->link;
}

uint32_t mm_hub_session(void) {
    return mr_config_session(mr_config_find(CONFIG, MR_SESSION_KEY));
}

static void setup_native(void) {
    // The driver maps these pages itself while it uses them.
    STATE->native.use_reserved_memory = false;
    STATE->native.keyboard_address = STATE->native_heap ? STATE->native_heap : 0x0f000000;
    STATE->native.socket_address = STATE->native.keyboard_address + 0x1000;
    STATE->native.apt_parameter_event = AptParameterEvent;
    STATE->native.gsp_handle = GspHandle;
    STATE->native.keyboard_active = &STATE->keyboard_active;
}

static void init_connection(void) {
    mr_memory_bus *lanes[1 + MM_RELAY_LANES] = {MM_POSE_LANE};
    mm_relay_lanes(lanes + 1);
    STATE->initialized = 1;
    setup_native();
    mr_link_init(&STATE->link, mm_transport, mr_config_find(CONFIG, MR_SESSION_KEY), MM_POSE_LANE);
    mr_settings_bind_link(&STATE->saved, &STATE->link);

    const mr_transport_driver driver = mr_3ds_transport_driver(&STATE->native);
    if (!mr_transport_init(mm_transport, &driver, STATE->rx, STATE->tx, Capacity)) return;
    if (!mr_transport_bind_lanes(mm_transport, lanes, sizeof(lanes) / sizeof(lanes[0]),
                                 STATE->mailboxes, sizeof(STATE->mailboxes))) return;
    if (!mr_transport_set_source_title(mm_transport, "Majora's Mask 3D")) return;
    mr_transport_bind_nickname(mm_transport, mr_config_find(CONFIG, MR_SYSTEM_NICKNAME_KEY));
    if (MM_CHAT->magic[0]) mr_transport_bind_chat(mm_transport, MM_CHAT);
    mr_3ds_link_start(&STATE->link, (void *)((uintptr_t)(STATE->network_stack + NetworkStack / 4) & ~7u),
                      NetworkPriority);
}

/* The applet takes the GPU. Finish the command list in flight first, then
 * mark the whole GX state dirty and send it again, as the file screen does
 * around its own keyboard. */
static void open_keyboard(void (*keyboard)(void)) {
    ((void (*)(uint32_t))0x131990)(((uint32_t (*)(void))0x1d71ac)());
    keyboard();
    ((void (*)(uint32_t))0x129ba0)(GxStateAll);
    ((void (*)(uint32_t, uint32_t))0x129cf0)(GxStateAll, 1);
}

static void link_keyboard(void) {
    mr_link_keyboard(&STATE->link);
}

mr_transfer_status mm_text_keyboard(const mr_text_prompt *prompt, char *out, unsigned capacity) {
    return mr_3ds_text_keyboard(&STATE->native, prompt, out, capacity);
}

static void hub_keyboard(void) {
    mr_game_hub_update();
}

void mm_connection_poll(void) {
    if (!STATE->saved.name) {
        STATE->saved.storage = mr_3ds_storage_driver();
        STATE->saved.name = "modrelay.bin";
        STATE->saved.config = (mr_config_bus *)CONFIG;
    }
    mr_settings_update(&STATE->saved);
    // The Hub opened by its shortcut connects too.
    if (!STATE->initialized && mr_game_hub_is_open()) init_connection();
    mr_link_frame(&STATE->link);
    // A message or a name, from the Hub.
    if (mr_game_hub_keyboard_due()) {
        if (!STATE->initialized) setup_native();
        open_keyboard(hub_keyboard);
        return;
    }
    if (STATE->link.thread && mr_link_keyboard_due(&STATE->link)) open_keyboard(link_keyboard);
}

void mm_connection_exit(void) {
    mr_3ds_link_close(&STATE->link);
}

void mm_menu_flush(uint32_t address, uint32_t size) {
    mr_3ds_flush_data_cache(GspHandle, address, size);
}

bool mm_menu_available(void) {
    return true;
}

unsigned mm_menu_label(void) {
    return 1;
}

/* The Hub opens on its connection page, which connects and disconnects.
 * Without it, a connected session closes; otherwise the keyboard opens for the
 * server address, and an attempt still under way gives way to it. */
void mm_menu_toggle_connection(void) {
    ((void (*)(uint32_t))0x2006e4)(SoundConfirm);
    if (mr_game_hub_ready()) {
        if (!STATE->initialized) init_connection();
        mr_game_hub_open();
        return;
    }
    // A Hub session owns the link: without the game's Hub, the button does nothing.
    if (mm_hub_session()) return;
    if (!mr_link_open(&STATE->link)) {
        if (!STATE->initialized) init_connection();
        const volatile SharedMemoryBus *bus = (const volatile SharedMemoryBus *)MP_GUEST_ADDRESS;
        if (!STATE->link.thread || bus->thread_result != 0) return;
    }
    mr_link_toggle(&STATE->link);
}
