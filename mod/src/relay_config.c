#include "relay_config.h"
#include <modrelay/config.h>
#include <modrelay/nickname.h>
#include <modrelay/language.h>
#include <modrelay/options.h>
#include "hub.h"
#include "game_data/relay_config_address.h"
#include "game_data/relay_choices.h"
#include "game_data/draw_distance.h"
#include "game_data/enemy_sync.h"
#include "game_data/nameplates.h"
#include "game_data/party.h"
#include "relay_gameplay.h"

#define CONFIG ((mr_config_bus *)RELAY_CONFIG_ADDRESS)
#define DISTANCE ((volatile mr_distance_bus *)MP_DISTANCE_ADDRESS)
#define NAMES ((volatile mr_nameplate_bus *)MP_NAMES_ADDRESS)
#define GAME ((const volatile SharedMemoryBus *)MP_GUEST_ADDRESS)
#define ENEMIES ((const volatile EnemySyncBus *)MP_ENEMY_ADDRESS)
#define COUNT(array) (sizeof(array) / sizeof(*(array)))

_Static_assert(MP_DISTANCE_ADDRESS + sizeof(mr_distance_bus) <= RELAY_CONFIG_ADDRESS,
               "Draw distance/configuration overlap");
_Static_assert(RELAY_CONFIG_ADDRESS + sizeof(mr_config_bus) <= MP_PARTY_ADDRESS,
               "Configuration/party overlap");

enum Setting { NamesEnabled, NamesScale, TimeSync, SongSync, EnemySync, DrawDistance, ItemButtons,
               Nickname, Session, PoseValid, Scene, ClockDay, ClockTime, ClockCatchup,
               EnemyCount, EnemyDeaths, GameCompatible, ChoiceStart };
// Then the chat, the two names, the Hub's language and the remote Hub.
_Static_assert(ChoiceStart + COUNT(relay_enemy_choices) + COUNT(relay_song_choices) + 5 <= MR_CONFIG_CAPACITY,
               "Too many configuration settings");

void modrelay_config_init(void) {
    mr_config_init(CONFIG, "zelda-mm-3ds");
    if (mr_config_define(CONFIG, "names.enabled", MR_CONFIG_BOOL, mr_config_bool(true)) &&
        mr_config_define(CONFIG, "names.scale", MR_CONFIG_FLOAT, mr_config_float(1)) &&
        mr_config_define(CONFIG, "sync.time", MR_CONFIG_BOOL, mr_config_bool(true)) &&
        mr_config_define(CONFIG, "sync.songs", MR_CONFIG_BOOL, mr_config_bool(true)) &&
        mr_config_define(CONFIG, "sync.enemies", MR_CONFIG_BOOL, mr_config_bool(true)) &&
        mr_config_define(CONFIG, "comfort.draw_distance", MR_CONFIG_FLOAT, mr_config_float(1)) &&
        mr_config_define(CONFIG, "comfort.item_buttons", MR_CONFIG_BOOL, mr_config_bool(true)) &&
        mr_config_define(CONFIG, MR_NICKNAME_KEY, MR_CONFIG_STRING, (mr_config_value){0}) &&
        mr_config_define(CONFIG, MR_SESSION_KEY, MR_CONFIG_INT, mr_config_int(0)) &&
        mr_config_define(CONFIG, MR_POSE_VALID_KEY, MR_CONFIG_BOOL, mr_config_bool(false)) &&
        mr_config_define(CONFIG, "diagnostic.scene", MR_CONFIG_INT, mr_config_int(-1)) &&
        mr_config_define(CONFIG, "diagnostic.clock_day", MR_CONFIG_INT, mr_config_int(0)) &&
        mr_config_define(CONFIG, "diagnostic.clock_time", MR_CONFIG_STRING, (mr_config_value){0}) &&
        mr_config_define(CONFIG, "diagnostic.clock_catchup", MR_CONFIG_BOOL, mr_config_bool(false)) &&
        mr_config_define(CONFIG, "diagnostic.enemy_count", MR_CONFIG_INT, mr_config_int(0)) &&
        mr_config_define(CONFIG, "diagnostic.enemy_deaths", MR_CONFIG_INT, mr_config_int(0)) &&
        mr_config_define(CONFIG, MR_GAME_COMPATIBLE_KEY, MR_CONFIG_BOOL, mr_config_bool(true)) &&
        mr_config_define_choices(CONFIG, relay_enemy_choices, COUNT(relay_enemy_choices)) &&
        mr_config_define_choices(CONFIG, relay_song_choices, COUNT(relay_song_choices)) &&
        mr_chat_init(MM_CHAT, CONFIG)) {
        // The system's name, until the player chooses one in the Hub.
        mr_config_slot *custom;
        mr_config_publish(mr_profile_define_custom(CONFIG, &custom), mr_3ds_system_nickname());
        // The language of the game's Hub, the player's choice.
        mr_language_define(CONFIG, MR_LANGUAGE_ENGLISH);
        // What a remote Hub (on an emulator) is driven through, from the game's Hub.
        mr_remote_init(MM_REMOTE, CONFIG);
        mr_config_seal(CONFIG);
    }
}

void mm_relay_publish_pose_status(int valid, int scene) {
    if (mr_config_load(&CONFIG->magic[0]) != MR_CONFIG_MAGIC_0) return;
    mr_config_slot *pose = &CONFIG->slots[PoseValid];
    mr_config_slot *stage = &CONFIG->slots[Scene];
    if (pose->applied.boolean != (unsigned)valid) mr_config_publish(pose, mr_config_bool(valid));
    if (stage->applied.integer != scene) mr_config_publish(stage, mr_config_int(scene));
}

static void publish_count(unsigned index, uint32_t count) {
    mr_config_slot *slot = &CONFIG->slots[index];
    if ((uint32_t)slot->applied.integer != count) mr_config_publish(slot, mr_config_int((int32_t)count));
}

void mm_relay_publish_gameplay_status(void) {
    if (mr_config_load(&CONFIG->magic[0]) != MR_CONFIG_MAGIC_0) return;
    publish_count(ClockDay, GAME->clock.day);
    unsigned minute = GAME->clock.time * 1440u / 65536u, hour = minute / 60u;
    minute %= 60u;
    mr_config_value time = {0};
    time.text[0] = '0' + hour / 10u;
    time.text[1] = '0' + hour % 10u;
    time.text[2] = ':';
    time.text[3] = '0' + minute / 10u;
    time.text[4] = '0' + minute % 10u;
    mr_config_slot *clock = &CONFIG->slots[ClockTime];
    for (unsigned i = 0; i < 5; ++i)
        if (clock->applied.text[i] != time.text[i]) { mr_config_publish(clock, time); break; }
    mr_config_slot *catchup = &CONFIG->slots[ClockCatchup];
    uint32_t accelerating = GAME->clock.accelerating != 0;
    if (catchup->applied.boolean != accelerating)
        mr_config_publish(catchup, mr_config_bool(accelerating));
    publish_count(EnemyCount, ENEMIES->local.count);
    publish_count(EnemyDeaths, ENEMIES->deaths);
}

bool mm_item_buttons_enabled(void) {
    return mr_config_load(&CONFIG->magic[0]) != MR_CONFIG_MAGIC_0 || CONFIG->slots[ItemButtons].applied.boolean;
}
bool mm_time_sync_enabled(void) {
    return mr_config_load(&CONFIG->magic[0]) == MR_CONFIG_MAGIC_0 &&
           CONFIG->slots[TimeSync].applied.boolean == 1;
}

void modrelay_config_tick(void) {
    if (mr_config_load(&CONFIG->magic[0]) != MR_CONFIG_MAGIC_0) return;
    // The settings; the slots after them (chat, names) have their own owners.
    for (unsigned i = 0; i < ChoiceStart + COUNT(relay_enemy_choices) + COUNT(relay_song_choices); ++i) {
        mr_config_slot *slot = &CONFIG->slots[i];
        mr_config_value value;
        // From the Hub DLL or the game's Hub.
        if (!mr_option_take(slot, &value)) continue;
        switch (i) {
        case NamesEnabled: mr_nameplate_set(NAMES, value.boolean, NAMES->scale_percent); break;
        case NamesScale:
            if (value.number < 0.5f || value.number > 3.0f) continue;
            mr_nameplate_set(NAMES, NAMES->enabled, (unsigned)(value.number * 100.0f + 0.5f));
            break;
        case DrawDistance:
            if (value.number < 1.0f || value.number > 5.0f) continue;
            mr_distance_set(DISTANCE, (unsigned)(value.number * 100.0f + 0.5f));
            break;
        case ItemButtons: break;
        case TimeSync: mm_relay_set_time(value.boolean); break;
        case SongSync: mm_relay_set_songs(value.boolean); break;
        case EnemySync: mm_relay_set_enemies(value.boolean); break;
        case Nickname: mm_relay_set_name(value.text); break;
        case Session:
            if (value.integer < 0) continue;
            mm_relay_set_session((uint32_t)value.integer);
            break;
        case PoseValid: case Scene: case ClockDay: case ClockTime: case ClockCatchup:
        case EnemyCount: case EnemyDeaths: case GameCompatible: continue;
        default:
            if (i < ChoiceStart + COUNT(relay_enemy_choices))
                mm_relay_set_choice(0, relay_enemy_choices[i - ChoiceStart].bit, value.boolean);
            else
                mm_relay_set_choice(1, relay_song_choices[i - ChoiceStart - COUNT(relay_enemy_choices)].bit, value.boolean);
            break;
        }
        mr_config_publish(slot, value);
    }
    // The name chosen in the Hub, or the system's.
    mr_3ds_publish_nickname((mr_config_slot *)mr_config_find(CONFIG, MR_SYSTEM_NICKNAME_KEY),
                            (mr_config_slot *)mr_config_find(CONFIG, MR_CUSTOM_NICKNAME_KEY));
    mr_language_update((mr_config_slot *)mr_config_find(CONFIG, MR_HUB_LANGUAGE_KEY));
}
