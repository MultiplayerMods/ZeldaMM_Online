/* Capture the native player's final visuals. Only network peers are drawn. */
#include <modrelay/words.h>
#include "relay_config.h"
#include "draw_distance.h"
#include <3ds/svc.h>
#include "visual.h"
#include "network.h"
#include "time_sync.h"
#include "song_sync.h"
#include "enemies.h"
#include "relay_gameplay.h"
#include "connection.h"
#include "imgui_overlay.h"
#define U32(a) (*(uint32_t *)(uintptr_t)(a))
#define U16(a) (*(uint16_t *)(uintptr_t)(a))
#define U8(a) (*(uint8_t *)(uintptr_t)(a))
#define STATE ((MMVisualState *)(uintptr_t)MM_STATE_ADDRESS)
static int pointer(uint32_t p){return p>=0x00100000u && p<0x40000000u && !(p&3u);}
void mm_init(void) {
    mr_zero_words(STATE,sizeof(*STATE));
    STATE->enabled=1;
    mm_network_init();draw_distance_init();mm_time_init();mm_song_init();enemies_init();
    mm_relay_gameplay_init();mm_title_init();mm_notebook_init();mm_quest_init();
    modrelay_config_init();
    mm_imgui_init();
    static const char message[]="MM Online: visual network bus ready\n";
    svcOutputDebugString(message,sizeof(message)-1);
}
void mm_player_begin(uint32_t player,uint32_t context) {
    modrelay_config_tick();mm_connection_poll();
    STATE->in_player=0;STATE->pending_primary=0;STATE->visibility_model=0;mm_network_begin();
    if(!STATE->enabled || !pointer(context) || !pointer(player) || U16(player)!=0 ||
       U8(player+2)!=2 || U32(context+0x20dc)!=player)return;
    uint32_t scene=U16(context+0x148),form=U8(player+0x1ff),primary=U32(player+0x368);
    if(STATE->context && (STATE->context!=context || STATE->scene!=scene)) mm_network_unavailable();
    if(STATE->context!=context || STATE->player!=player || STATE->scene!=scene ||
       STATE->form!=form || STATE->primary!=primary)mm_network_reset();
    STATE->context=context;STATE->player=player;STATE->scene=scene;STATE->form=form;STATE->primary=primary;
    STATE->captured_appearance.form=form;STATE->captured_appearance.held_item=U8(player+0x1fc);
    STATE->captured_appearance.shield=U8(player+0x1f8);STATE->captured_appearance.mask=U8(player+0x20b);
    ++STATE->frame;STATE->source_seen=0;
    STATE->in_player=(U8(context+0xaac)&1u)?0u:1u;
}
void mm_player_end(void) {
    STATE->in_player=0;
    /* Final hand/equipment mesh selection occurs after the body skeleton draw. */
    if(STATE->pending_primary && STATE->enabled)
        mm_network_capture(STATE->pending_primary,1);
    STATE->pending_primary=0;mm_network_end();
    mm_relay_gameplay_publish();
}
void mm_model_after(uint32_t model) {
    mm_network_horse_capture(model);
    if(!STATE->in_player || STATE->busy || !pointer(model))return;
    ++STATE->source_seen;
    /* Native Goron draw replaces the body with the rolling CMB (+12674).
     * Its final matrices already include the roll; keep the native body pointer
     * for ownership/lighting and capture the actually submitted visual instead.
     * Spikes and trails remain independent accessory invocations. */
    uint32_t primary=STATE->primary;
    if(STATE->form==1 && (U32(STATE->player+0x11db8)&0x1000u))
        primary=U32(STATE->player+0x12674);
    /* Player_Draw's guard branch (EUR0 0x1f9748) uses the separate
     * skeleton at +0x474, whose model is +0x34 into that structure.
     * It replaces the upright body while stateFlags1 has 0x400000 set;
     * rolling above takes precedence, just as in the native draw. */
    else if(STATE->form==1 && (U32(STATE->player+0x11db0)&0x400000u))
        primary=U32(STATE->player+0x4a8);
    /* Fully burrowed Deku hides the body at the native -3900 boundary.
     * The flower is still drawn, with its own four-bone CMB (+1267c).
     * During entry/emergence/flight the body remains primary and the flower
     * is an accessory, exactly as in the native player draw. */
    if(STATE->form==3 && (U32(STATE->player+0x11db8)&0x40100u) &&
       *(float *)(uintptr_t)(STATE->player+0x11e18)<=-3900.0f)
        primary=U32(STATE->player+0x1267c);
    if(model==primary)STATE->pending_primary=model;
    else mm_network_capture(model,0); /* preserve each transient accessory invocation */
}
void mm_skeleton_after(uint32_t model){mm_network_skeleton(model);}
void mm_player_destroy(uint32_t player) {
    if(STATE->player!=player)return;
    STATE->in_player=0;STATE->pending_primary=0;mm_network_reset();
    mm_network_unavailable();
    mm_time_reset();enemies_reset();
    STATE->context=STATE->player=STATE->primary=0;
}
void mm_model_destroy(uint32_t unused,uint32_t model) {
    (void)unused;if(STATE->busy || !model)return;
    if(model==STATE->primary){STATE->pending_primary=0;mm_network_reset();}
}

/* Mirror equipment visibility before camera clipping. The original native calls
 * always run: only this value-only shadow ignores first-person camera masks. */
void mm_visibility_begin(uint32_t player) {
    STATE->visibility_model=0;
    if(!STATE->in_player || STATE->busy || player!=STATE->player ||
       !(U32(player+0x129bc)&2u) || !pointer(STATE->primary))return;
    uint32_t n=((uint32_t (*)(uint32_t))0x21b694)(STATE->primary);
    if(!n || n>128)return;
    for(unsigned i=0;i<4;i++)STATE->visibility_mask[i]=0;
    for(unsigned i=0;i<n;i++)if(((int (*)(uint32_t,uint32_t))0x20bd10)(STATE->primary,i))
        STATE->visibility_mask[i/32]|=1u<<(i%32);
    STATE->visibility_count=n;STATE->visibility_frame=STATE->frame;
    STATE->visibility_model=STATE->primary;
}
void mm_visibility_change(uint32_t model,uint32_t mesh,uint32_t visible,uint32_t caller) {
    if(!STATE->in_player || STATE->busy || model!=STATE->visibility_model ||
       STATE->visibility_frame!=STATE->frame || mesh>=STATE->visibility_count)return;
    /* Direct limb overrides and the native prefix-clipping loop are camera
     * masks. Calls from equipment selectors keep updating the shadow normally. */
    if((caller>=0x200748u && caller<0x200958u) || caller==0x2233b8u)return;
    uint32_t bit=1u<<(mesh%32);
    if(visible)STATE->visibility_mask[mesh/32]|=bit;
    else STATE->visibility_mask[mesh/32]&=~bit;
}
