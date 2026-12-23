#include <modrelay/words.h>
#include "relay_gameplay.h"
#include "game_data/enemy_sync.h"
#include "game_data/nameplates.h"
#include "game_data/protocol.h"
#include "game_data/time_sync.h"
#define MODRELAY_FREESTANDING_C
#include <modrelay/memory_bus.h>
#include "connection.h"
#include "time_sync.h"

enum { NameLane = 1, TimeLane = 3, EnemyLane = 4, SongLane = 5, Snapshot = 1 };
enum { RelayAddress = 0xb60000, StateAddress = 0xb68000, LimitAddress = 0xb90000 };
#define GAME ((volatile SharedMemoryBus *)MP_GUEST_ADDRESS)
#define ENEMIES ((volatile EnemySyncBus *)MP_ENEMY_ADDRESS)
#define SONGS (&GAME->songs)
#define NAMES ((volatile mr_nameplate_bus *)MP_NAMES_ADDRESS)

/* Keep the existing wire layout; the legacy cycle metadata is not a clock
 * synchronization condition. Only day/time choose the most advanced peer. */
typedef struct { uint32_t day, time, cycle[3], valid; } ClockFrame;
typedef struct { uint32_t session, baseline; } SongRecipient;
typedef struct {
    uint32_t session, through, count;
    SongRecipient recipients[MR_BUS_PEERS];
    SongEvent events[MP_SONG_CAPACITY];
} SongFrame;
typedef struct {
    uint32_t time_seq, time_tick, enemy_seq, song_seq, name_seq;
    uint32_t song_peer, song_done, name_peer, name_applied_peer, name_epoch;
    ClockFrame clock;
    SongFrame songs;
    char name[MR_CONFIG_TEXT_SIZE];
} RelayPeer;
typedef struct {
    /* The Hub's session, or our own peer id while on the network. */
    uint32_t session, hub_session, mode, time_enabled, enemies_enabled, songs_enabled;
    uint32_t enemy_mask[2], song_mask, last_publish;
    uint32_t name_dirty, song_dirty;
    uint32_t clock_announced, enemy_announced;
    char nickname[MR_CONFIG_TEXT_SIZE];
    char announced_name[MR_CONFIG_TEXT_SIZE];
    SongFrame history;
    EnemySnapshot enemy;
    RelayPeer peers[MR_BUS_PEERS];
} GameplayState;

#define NAME_BUS ((mr_memory_bus *)RelayAddress)
#define TIME_BUS ((mr_memory_bus *)(RelayAddress + MR_BUS_BYTES(MR_CONFIG_TEXT_SIZE)))
#define ENEMY_BUS ((mr_memory_bus *)(RelayAddress + MR_BUS_BYTES(MR_CONFIG_TEXT_SIZE) + MR_BUS_BYTES(sizeof(ClockFrame))))
#define SONG_BUS ((mr_memory_bus *)(RelayAddress + MR_BUS_BYTES(MR_CONFIG_TEXT_SIZE) + MR_BUS_BYTES(sizeof(ClockFrame)) + MR_BUS_BYTES(sizeof(EnemySnapshot))))
#define STATE ((GameplayState *)StateAddress)
#define ENEMY_HEADER ((uint32_t)offsetof(EnemySnapshot, entries))
#define SONG_HEADER ((uint32_t)offsetof(SongFrame, events))
/* A message from a player whose data may be used. */
#define ACCEPTED(slot, message) ((message).peer != 0)
_Static_assert(RelayAddress + MR_BUS_BYTES(MR_CONFIG_TEXT_SIZE) + MR_BUS_BYTES(sizeof(ClockFrame)) +
    MR_BUS_BYTES(sizeof(EnemySnapshot)) + MR_BUS_BYTES(sizeof(SongFrame)) <= StateAddress, "MM relay lanes overlap gameplay state");
_Static_assert(StateAddress + sizeof(GameplayState) <= LimitAddress, "MM relay gameplay state exceeds reserve");


static void init_lane(mr_memory_bus *bus, uint32_t capacity, uint32_t lane) {
    mr_bus_init_channel(bus, MR_BUS_BYTES(capacity), "zelda-mm-3ds", MM_RELAY_PROTOCOL, capacity, lane, 0);
}

void mm_relay_gameplay_init(void) {
    uint32_t *words = (uint32_t *)STATE;
    for (unsigned i = 0; i < sizeof(*STATE) / sizeof(*words); ++i) words[i] = 0;
    // The defaults of sync.time, sync.songs and sync.enemies (relay_config.c):
    // a setting reaches this state only when it changes.
    STATE->time_enabled = STATE->songs_enabled = STATE->enemies_enabled = 1;
    STATE->song_mask = MP_SONG_DEFAULT;
    STATE->enemy_mask[0] = mp_enemy_default_selection(0);
    STATE->enemy_mask[1] = mp_enemy_default_selection(1);
    STATE->name_dirty = 1;
    init_lane(NAME_BUS, MR_CONFIG_TEXT_SIZE, NameLane);
    init_lane(TIME_BUS, sizeof(ClockFrame), TimeLane);
    init_lane(ENEMY_BUS, sizeof(EnemySnapshot), EnemyLane);
    init_lane(SONG_BUS, sizeof(SongFrame), SongLane);
}

void mm_relay_lanes(mr_memory_bus *lanes[MM_RELAY_LANES]) {
    lanes[0] = NAME_BUS;
    lanes[1] = TIME_BUS;
    lanes[2] = ENEMY_BUS;
    lanes[3] = SONG_BUS;
}

static void enemy_controls(void) {
    uint32_t seq = mr_bus_next(ENEMIES->control_seq);
    ENEMIES->control_seq = seq - 1;
    mr_config_fence();
    ENEMIES->enabled = STATE->session && STATE->enemies_enabled;
    ENEMIES->session = STATE->session;
    ENEMIES->selection[0] = STATE->enemy_mask[0];
    ENEMIES->selection[1] = STATE->enemy_mask[1];
    mr_config_fence();
    ENEMIES->control_seq = seq;
}

static void apply_session(uint32_t session) {
    STATE->session = session;
    STATE->history.session = session;
    STATE->history.through = SONGS->outgoing_write;
    STATE->history.count = 0;
    STATE->song_dirty = STATE->name_dirty = 1;
    SONGS->outgoing_read = SONGS->outgoing_write;
    SONGS->incoming_read = SONGS->incoming_write;
    SONGS->origin_lo = session;
    SONGS->origin_hi = 0;
    for (unsigned i = 0; i < MR_BUS_PEERS; ++i) {
        STATE->peers[i].clock.valid = 0;
        STATE->peers[i].songs.session = 0;
        STATE->peers[i].song_done = 0;
        STATE->history.recipients[i].session = 0;
        ENEMIES->remote[i].seq = 0;
        STATE->peers[i].name_peer = 0;
    }
    mm_relay_set_songs(STATE->songs_enabled);
    enemy_controls();
    GAME->time_target.enabled = 0;
}

/* Network mailboxes count their own sequences: a change of transport starts
 * every reader again. */
static void update_session(void) {
    const uint32_t mode = mm_transport->mode;
    const uint32_t session = mode == MR_TRANSPORT_NETWORK ?
        mm_transport->self & 0x7fffffffu : STATE->hub_session;
    if (mode != STATE->mode) {
        STATE->mode = mode;
        for (unsigned i = 0; i < MR_BUS_PEERS; ++i) {
            RelayPeer *peer = &STATE->peers[i];
            peer->time_seq = peer->enemy_seq = peer->song_seq = peer->name_seq = 0;
        }
    } else if (session == STATE->session) {
        return;
    }
    apply_session(session);
}

void mm_relay_set_session(uint32_t session) {
    STATE->hub_session = session;
    update_session();
}

void mm_relay_set_time(uint32_t enabled) {
    STATE->time_enabled = enabled;
    if (!enabled) {
        mm_time_reset();
    }
}
void mm_relay_set_enemies(uint32_t enabled) {
    STATE->enemies_enabled = enabled;
    enemy_controls();
}
void mm_relay_set_songs(uint32_t enabled) {
    if (STATE->songs_enabled != enabled || !enabled) {
        STATE->history.count = 0;
        STATE->history.through = SONGS->outgoing_write;
        SONGS->outgoing_read = SONGS->outgoing_write;
        SONGS->incoming_read = SONGS->incoming_write;
        STATE->song_dirty = 1;
    }
    STATE->songs_enabled = enabled;
    SONGS->enabled = STATE->session && enabled;
    SONGS->selection = STATE->song_mask;
}

void mm_relay_set_choice(int song, unsigned bit, uint32_t enabled) {
    uint32_t *mask = song ? &STATE->song_mask : &STATE->enemy_mask[bit / 32u];
    uint32_t flag = 1u << (bit % 32u);
    if (enabled) *mask |= flag;
    else *mask &= ~flag;
    if (song) {
        SONGS->selection = *mask;
        /* Keep the contiguous, still-selected tail of reliable history.
         * Earlier entries must not leak a now-unchecked song to peers. */
        unsigned first = 0;
        SongFrame *history = &STATE->history;
        for (unsigned i = 0; i < history->count; ++i)
            if (!mp_song_selected(*mask, history->events[i].song)) first = i + 1;
        if (first) {
            for (unsigned i = first; i < history->count; ++i)
                mr_copy_words(&history->events[i - first], &history->events[i], sizeof(history->events[0]));
            history->count -= first;
            STATE->song_dirty = 1;
        }
    }
    else enemy_controls();
}

void mm_relay_set_name(const char *name) {
    unsigned i = 0;
    for (; i + 1 < sizeof(STATE->nickname) && name[i]; ++i) STATE->nickname[i] = name[i];
    for (; i < sizeof(STATE->nickname); ++i) STATE->nickname[i] = 0;
    STATE->name_dirty = 1;
}

static void receive_clock(unsigned slot, RelayPeer *peer, uint32_t tick) {
    if (!STATE->time_enabled) peer->clock.valid = 0;
    ClockFrame frame;
    mr_message message;
    if (mr_transport_receive(mm_transport, TIME_BUS, slot, peer->time_seq, &message, &frame, sizeof(frame)) !=
        MR_TRANSFER_OK) return;
    peer->time_seq = message.sequence;
    peer->clock.valid = 0;
    if (STATE->time_enabled && ACCEPTED(slot, message) && message.kind == Snapshot && message.size == sizeof(frame) &&
        frame.valid == 1 && frame.day >= 1 && frame.day <= 3 && frame.time <= 65535u) {
        mr_copy_shared_words(&peer->clock, &frame, sizeof(frame));
        peer->time_tick = tick;
    }
}

static void receive_enemy(unsigned slot, RelayPeer *peer, uint32_t tick) {
    EnemySnapshot *frame = &STATE->enemy;
    mr_message message;
    if (mr_transport_receive(mm_transport, ENEMY_BUS, slot, peer->enemy_seq, &message, frame, sizeof(*frame)) !=
        MR_TRANSFER_OK) return;
    peer->enemy_seq = message.sequence;
    volatile EnemySnapshot *target = &ENEMIES->remote[slot];
    if (!STATE->enemies_enabled || !ACCEPTED(slot, message) || message.kind != Snapshot || message.size < ENEMY_HEADER ||
        frame->count > MP_ENEMY_MAX || message.size != ENEMY_HEADER + frame->count * sizeof(frame->entries[0])) {
        target->seq = 0;
        return;
    }
    uint32_t seq = mr_bus_next(target->seq);
    target->seq = seq - 1;
    mr_config_fence();
    frame->heartbeat = tick;
    mr_copy_shared_words((volatile uint32_t *)target + 1, (uint32_t *)frame + 1, message.size - sizeof(seq));
    mr_config_fence();
    target->seq = seq;
}

static void receive_songs(unsigned slot, RelayPeer *peer) {
    /* One incoming snapshot per peer stays available while a native song
     * animation blocks the replay queue. Sequence bounds are guest-owned. */
    SongFrame *frame = &peer->songs;
    SongRecipient *recipient = &STATE->history.recipients[slot];
    SongFrame incoming;
    mr_message message;
    if (mr_transport_receive(mm_transport, SONG_BUS, slot, peer->song_seq, &message, &incoming, sizeof(incoming)) ==
        MR_TRANSFER_OK) {
        peer->song_seq = message.sequence;
        int valid = ACCEPTED(slot, message) && message.kind == Snapshot && message.size >= SONG_HEADER &&
            incoming.session && incoming.count <= MP_SONG_CAPACITY && incoming.count <= incoming.through &&
            message.size == SONG_HEADER + incoming.count * sizeof(incoming.events[0]);
        if (!valid || peer->song_peer != message.peer || frame->session != incoming.session) {
            peer->song_peer = valid ? message.peer : 0;
            peer->song_done = 0;
            frame->session = 0;
            recipient->session = valid ? incoming.session : 0;
            recipient->baseline = SONGS->outgoing_write;
            STATE->song_dirty = 1;
        }
        if (valid && (!frame->session || incoming.through >= frame->through))
            mr_copy_shared_words(frame, &incoming, message.size);
    }
    if (!frame->session) return;
    uint32_t baseline = frame->through;
    for (unsigned i = 0; i < MR_BUS_PEERS; ++i)
        if (frame->recipients[i].session == STATE->session && frame->recipients[i].baseline <= frame->through)
            baseline = frame->recipients[i].baseline;
    uint32_t first = frame->through - frame->count;
    if (peer->song_done < baseline) peer->song_done = baseline;
    if (peer->song_done < first) peer->song_done = first;
    while (peer->song_done < frame->through) {
        uint32_t index = peer->song_done - first;
        const SongEvent *event = &frame->events[index];
        if (SONGS->enabled && mp_song_valid(event) && mp_song_selected(SONGS->selection, event->song)) {
            uint32_t write = SONGS->incoming_write;
            if (write - SONGS->incoming_read >= MP_SONG_CAPACITY) break;
            volatile ReceivedSongEvent *out = &SONGS->incoming[write % MP_SONG_CAPACITY];
            out->peer_lo = peer->song_peer;
            out->peer_hi = 0;
            out->sequence = peer->song_done + 1;
            mr_copy_shared_words(&out->event, event, sizeof(*event));
            SONGS->incoming_write = write + 1;
        }
        ++peer->song_done;
    }
}

void mm_relay_gameplay_receive(void) {
    /* The seqlocks also protect the game hooks from debugger/diagnostic reads. */
    update_session();
    if (!STATE->session) return;
    uint32_t tick = GAME->mod_heartbeat;
    const ClockFrame *latest = NULL;
    uint32_t elapsed = 0;
    for (unsigned i = 0; i < MR_BUS_PEERS; ++i) {
        RelayPeer *peer = &STATE->peers[i];
        receive_clock(i, peer, tick);
        receive_enemy(i, peer, tick);
        receive_songs(i, peer);
    }
    for (unsigned i = 0; i < MR_BUS_PEERS; ++i) {
        RelayPeer *peer = &STATE->peers[i];
        ClockFrame *clock = &peer->clock;
        if (STATE->time_enabled && clock->valid && tick - peer->time_tick <= 30u) {
            uint32_t time = mp_time_elapsed(clock->day, clock->time);
            if (!latest || time > elapsed) { latest = clock; elapsed = time; }
        }
    }
    volatile TimeTarget *target = &GAME->time_target;
    uint32_t seq = mr_bus_next(target->seq);
    target->seq = seq - 1;
    mr_config_fence();
    target->enabled = latest != NULL;
    target->day = latest ? latest->day : 0;
    target->time = latest ? latest->time : 0;
    target->heartbeat = tick;
    mr_config_fence();
    target->seq = seq;
}

static void publish_songs(void) {
    SongFrame *frame = &STATE->history;
    while (SONGS->outgoing_read != SONGS->outgoing_write) {
        uint32_t read = SONGS->outgoing_read;
        const volatile SongEvent *event = &SONGS->outgoing[read % MP_SONG_CAPACITY];
        if (!SONGS->enabled || !mp_song_valid((const SongEvent *)event) ||
            !mp_song_selected(SONGS->selection, event->song)) {
            frame->count = 0;
            SONGS->outgoing_read = frame->through = read + 1;
            STATE->song_dirty = 1;
            continue;
        }
        if (frame->count == MP_SONG_CAPACITY) {
            for (unsigned i = 1; i < MP_SONG_CAPACITY; ++i)
                mr_copy_shared_words(&frame->events[i - 1], &frame->events[i], sizeof(frame->events[0]));
            --frame->count;
        }
        mr_copy_shared_words(&frame->events[frame->count++], &SONGS->outgoing[read % MP_SONG_CAPACITY], sizeof(frame->events[0]));
        SONGS->outgoing_read = frame->through = read + 1;
        STATE->song_dirty = 1;
    }
    if (STATE->song_dirty &&
        mr_transport_send(mm_transport, SONG_BUS, Snapshot, frame,
                          SONG_HEADER + frame->count * sizeof(frame->events[0])) == MR_TRANSFER_OK)
        STATE->song_dirty = 0;
}

void mm_relay_gameplay_publish(void) {
    update_session();
    if (!STATE->session) return;
    // The network knows this player by the console's user name.
    const char *name = STATE->nickname;
    if (STATE->mode == MR_TRANSPORT_NETWORK && mm_transport->nickname_slot)
        name = mm_transport->nickname_slot->applied.text;
    /* The in-game Hub changes the effective network name without calling
     * mm_relay_set_name (the external Hub's command). Track the actual name
     * accepted by the transport, so edits, account resets and failed sends
     * all update the clone's name lane as well as the chat profile. */
    for (unsigned i = 0; i < sizeof(STATE->announced_name); ++i)
        if (name[i] != STATE->announced_name[i]) { STATE->name_dirty = 1; break; }
    if (STATE->name_dirty &&
        mr_transport_send(mm_transport, NAME_BUS, Snapshot, name, sizeof(STATE->nickname)) == MR_TRANSFER_OK) {
        mr_copy_words(STATE->announced_name, name, sizeof(STATE->announced_name));
        STATE->name_dirty = 0;
    }
    publish_songs();
    uint32_t tick = GAME->mod_heartbeat;
    if (tick - STATE->last_publish < 3) return;
    STATE->last_publish = tick;
    const uint32_t clock_on = STATE->time_enabled && GAME->clock.valid &&
        tick - GAME->clock.heartbeat <= 30u && mm_time_publishable();
    if (clock_on || STATE->clock_announced) {
        ClockFrame clock = {0};
        if (clock_on) {
            clock.day = GAME->clock.day; clock.time = GAME->clock.time;
            for (unsigned i = 0; i < 3; ++i) clock.cycle[i] = SONGS->cycle[i];
            clock.valid = 1;
        }
        /* One empty cancellation replaces the server's last active snapshot.
         * Disabled or non-gameplay clients then publish no clock data. */
        if (mr_transport_send(mm_transport, TIME_BUS, Snapshot, &clock, sizeof(clock)) == MR_TRANSFER_OK)
            STATE->clock_announced = clock_on;
    }
    if (!STATE->enemies_enabled && !STATE->enemy_announced) return;
    EnemySnapshot *enemy = &STATE->enemy;
    uint32_t count = ENEMIES->local.count;
    if (count > MP_ENEMY_MAX) count = 0;
    uint32_t size = ENEMY_HEADER + count * sizeof(enemy->entries[0]);
    mr_copy_shared_words(enemy, &ENEMIES->local, size);
    if (!STATE->enemies_enabled || enemy->count != count || !enemy->enabled) {
        enemy->enabled = enemy->count = 0;
        size = ENEMY_HEADER;
    }
    if (mr_transport_send(mm_transport, ENEMY_BUS, Snapshot, enemy, size) == MR_TRANSFER_OK)
        STATE->enemy_announced = STATE->enemies_enabled != 0;
}

void mm_relay_name_for_pose(unsigned slot, uint32_t peer, uint32_t epoch) {
    RelayPeer *state = &STATE->peers[slot];
    mr_message message;
    mr_config_value incoming;
    uint32_t old_sequence = state->name_seq;
    if (mr_transport_receive(mm_transport, NAME_BUS, slot, old_sequence, &message, &incoming, sizeof(incoming)) ==
        MR_TRANSFER_OK) {
        state->name_seq = message.sequence;
        state->name_peer = 0;
        if (ACCEPTED(slot, message) && message.kind == Snapshot && message.size == sizeof(incoming) &&
            mr_config_valid(MR_CONFIG_STRING, &incoming)) {
            state->name_peer = message.peer;
            mr_copy_shared_words(state->name, incoming.text, sizeof(incoming));
        }
    }
    uint32_t source = (STATE->session && peer == state->name_peer && epoch) ? peer : 0;
    if (old_sequence == state->name_seq && state->name_applied_peer == source &&
        (!source || state->name_epoch == epoch)) return;
    state->name_applied_peer = source;
    state->name_epoch = epoch;
    mr_nameplate_frame *frame = (mr_nameplate_frame *)(uintptr_t)&NAMES->players[slot];
    uint32_t sequence = mr_bus_next(frame->seq);
    frame->seq = sequence - 1;
    frame->peer_lo = source;
    frame->peer_hi = 0;
    frame->source_epoch = epoch;
    if (!source || !mr_nameplate_mesh(state->name, frame)) frame->vertex_count = frame->index_count = 0;
    mr_config_fence();
    frame->seq = sequence;
}
