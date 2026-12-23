.syntax unified
.arch armv6k
.fpu vfpv2
.arm
.section .text.bootstrap,"ax",%progbits
.global mm_bootstrap
.type mm_bootstrap,%function
mm_bootstrap:
    push {r0-r12,lr}
    mrs r12,cpsr
    push {r12,lr}
    bl mm_check_rom
    cmp r0,#0
    beq mm_reject_rom
#ifdef MM_LUMA
    adr r0,mm_luma_code_ranges
    mov r1,#3
    bl mr_luma_enable_code
    cmp r0,#0
    bne mm_luma_startup_error
#endif
    pop {r12,lr}
    msr cpsr_f,r12
    pop {r0-r12,lr}
    bl original_init
    push {r0-r12,lr}
    mrs r12,cpsr
    push {r12,lr}
    vpush {d0-d15}
    vmrs r12,fpscr
    push {r12,lr}
    bl mm_init
    pop {r12,lr}
    vmsr fpscr,r12
    vpop {d0-d15}
    pop {r12,lr}
    msr cpsr_f,r12
    pop {r0-r12,lr}
    ldr lr,=0x00100004
    ldr pc,=0x00100004
.ltorg

#ifdef MM_LUMA
/* Luma loads the module into the data segment. Set RX on the payload and on
 * the menu range only: the visual state page between them stays writable. */
.global mm_luma_code_ranges
mm_luma_code_ranges:
    .word 0x007cf000,0x11000
    .word 0x007e1000,0x1c000
    .word mr_imgui_code_start,mr_imgui_code_size
mm_luma_startup_error:
    adr r0,mm_luma_error_text
    mov r1,#mm_luma_error_size
    b mr_luma_abort
mm_luma_error_text:
    .ascii "[MM3D Online] Cannot map mod code RX.\n"
.equ mm_luma_error_size, . - mm_luma_error_text
.align 2
.ltorg
#endif

.section .text.hooks,"ax",%progbits
.macro SAVE
    push {r0-r12,lr}
    mrs r12,cpsr
    push {r12,lr}
    vpush {d0-d15}
    vmrs r12,fpscr
    push {r12,lr}
.endm
.macro RESTORE
    pop {r12,lr}
    vmsr fpscr,r12
    vpop {d0-d15}
    pop {r12,lr}
    msr cpsr_f,r12
    pop {r0-r12,lr}
.endm

.global mm_enemy_spawn_hook
.type mm_enemy_spawn_hook,%function
mm_enemy_spawn_hook:
    SAVE
    bl enemies_spawn
    RESTORE
    push {r4-r10,lr}
    ldr pc,=0x00191218
.ltorg

.global mm_enemy_destroy_hook
.type mm_enemy_destroy_hook,%function
mm_enemy_destroy_hook:
    SAVE
    bl enemies_kill
    RESTORE
    push {r4-r10,lr}
    ldr pc,=0x00191398
.ltorg

/* The pad reader's copy of ZL onto L and ZR onto R (0x1166c8-0x116714),
 * made only while ZL and ZR do not use I and II (src/item_buttons.c). */
.global mm_shoulder_hook
.type mm_shoulder_hook,%function
mm_shoulder_hook:
    SAVE
    mov r0,r6
    bl mm_item_buttons_shoulders
    RESTORE
    ldr pc,=0x00116718
.ltorg

.global mm_player_hook
.type mm_player_hook,%function
mm_player_hook:
    SAVE
    bl mm_player_begin
    RESTORE
    push {r4,lr}
    bl player_trampoline
    SAVE
    bl mm_player_end
    RESTORE
    pop {r4,pc}
player_trampoline:
    push {r4-r11,lr}
    ldr pc,=0x001f903c
.ltorg

.global mm_model_hook
.type mm_model_hook,%function
mm_model_hook:
    push {r4,lr}
    mov r4,r0
    bl model_trampoline
    SAVE
    mov r0,r4
    bl mm_model_after
    RESTORE
    pop {r4,pc}
model_trampoline:
    push {r4,lr}
    ldr pc,=0x002240f0
.ltorg

.global mm_skeleton_hook
.type mm_skeleton_hook,%function
mm_skeleton_hook:
    SAVE
    mov r0,r4
    bl mm_skeleton_after
    RESTORE
    ldr r0,[r4,#0x98]
    ldr pc,=0x00224134
.ltorg

.global mm_destroy_hook
.type mm_destroy_hook,%function
mm_destroy_hook:
    SAVE
    bl mm_player_destroy
    RESTORE
    push {r4-r10,lr}
    ldr pc,=0x001f71f0
.ltorg

.global mm_free_hook
.type mm_free_hook,%function
mm_free_hook:
    SAVE
    bl mm_model_destroy
    RESTORE
    cmp r1,#0
    ldr pc,=0x001ee6c8
.ltorg

/* Observe the entire native clock update, including frames where it freezes. */
.global mm_time_begin_hook
.type mm_time_begin_hook,%function
mm_time_begin_hook:
    SAVE
    bl mm_time_begin
    RESTORE
    push {r4,r5,r12,lr}
    mov r4,r0
    ldr r5,[sp,#16]
    sub sp,sp,#8
    str r5,[sp]
    bl mm_time_trampoline
    add sp,sp,#8
    SAVE
    mov r0,r4
    bl mm_time_end
    RESTORE
    pop {r4,r5,r12,pc}
mm_time_trampoline:
    push {r0-r12,lr}
    ldr pc,=0x00172820
.ltorg

.global mm_time_advance_hook
.type mm_time_advance_hook,%function
mm_time_advance_hook:
    SAVE
    mov r0,r4
    bl mm_time_advance
    RESTORE
    ldr pc,=0x00172a68
.ltorg

/* This routine receives its native schedule step in s0. SAVE keeps all other
 * registers, stack arguments and FP flags; only the saved s0 is replaced. */
.global mm_time_npc_hook
.type mm_time_npc_hook,%function
mm_time_npc_hook:
    sub sp,sp,#4 /* native prologue has pushed 13 registers */
    SAVE
    vmov r0,s0
    bl mm_time_npc_speed
    str r0,[sp,#8]
    RESTORE
    add sp,sp,#4
    mov r4,r1
    ldr pc,=0x00316900
.ltorg

.global mm_song_choice_hook
.type mm_song_choice_hook,%function
mm_song_choice_hook:
    SAVE
    bl mm_song_choice_before
    RESTORE
    push {r4,lr}
    mov r4,r0
    bl mm_song_choice_trampoline
    SAVE
    mov r0,r4
    bl mm_song_choice_after
    RESTORE
    pop {r4,pc}
mm_song_choice_trampoline:
    .word 0xe92d47f0
    ldr pc,=0x00604160
.ltorg

.global mm_song_window_hook
.type mm_song_window_hook,%function
mm_song_window_hook:
    SAVE
    bl mm_song_window_before
    RESTORE
    push {r4,r5,r12,lr}
    mov r4,r0
    ldr r5,[sp,#16]
    sub sp,sp,#8
    str r5,[sp]
    bl mm_song_window_trampoline
    add sp,sp,#8
    SAVE
    mov r0,r4
    bl mm_song_window_after
    RESTORE
    pop {r4,r5,r12,pc}
mm_song_window_trampoline:
    .word 0xe92d41f0
    ldr pc,=0x00606a94
.ltorg

.global mm_song_spawn_hook
.type mm_song_spawn_hook,%function
mm_song_spawn_hook:
    push {r4,r5,r6,r7,r12,lr}
    mov r4,r1
    sub sp,sp,#16
    ldr r5,[sp,#40]
    ldr r6,[sp,#44]
    ldr r7,[sp,#48]
    ldr r12,[sp,#52]
    str r5,[sp,#0]
    str r6,[sp,#4]
    str r7,[sp,#8]
    str r12,[sp,#12]
    bl mm_song_spawn_trampoline
    add sp,sp,#16
    SAVE
    mov r1,r4
    bl mm_song_spawned
    RESTORE
    pop {r4,r5,r6,r7,r12,pc}
mm_song_spawn_trampoline:
    .word 0xe92d4070
    ldr pc,=0x00220750
.ltorg

.global mm_song_gossip_hook
.type mm_song_gossip_hook,%function
mm_song_gossip_hook:
    SAVE
    mov r2,#1
    bl mm_song_actor_before
    RESTORE
    push {r4,r5,r12,lr}
    mov r4,r0
    mov r5,r1
    bl mm_song_gossip_trampoline
    SAVE
    mov r0,r4
    mov r1,r5
    bl mm_song_actor_after
    RESTORE
    pop {r4,r5,r12,pc}
mm_song_gossip_trampoline:
    .word 0xe92d4ff0
    ldr pc,=0x002a79bc
.ltorg

.global mm_song_storm_tag_hook
.type mm_song_storm_tag_hook,%function
mm_song_storm_tag_hook:
    SAVE
    mov r2,#2
    bl mm_song_actor_before
    RESTORE
    push {r4,r5,r12,lr}
    mov r4,r0
    mov r5,r1
    bl mm_song_storm_tag_trampoline
    SAVE
    mov r0,r4
    mov r1,r5
    bl mm_song_actor_after
    RESTORE
    pop {r4,r5,r12,pc}
mm_song_storm_tag_trampoline:
    .word 0xe2811c83
    ldr pc,=0x002ac3ec
.ltorg

.global mm_song_oath_tag_hook
.type mm_song_oath_tag_hook,%function
mm_song_oath_tag_hook:
    SAVE
    mov r2,#3
    bl mm_song_actor_before
    RESTORE
    push {r4,r5,r12,lr}
    mov r4,r0
    mov r5,r1
    bl mm_song_oath_tag_trampoline
    SAVE
    mov r0,r4
    mov r1,r5
    bl mm_song_actor_after
    RESTORE
    pop {r4,r5,r12,pc}
mm_song_oath_tag_trampoline:
    .word 0xe92d4010
    ldr pc,=0x002ac448
.ltorg

.global mm_song_effect_end_hook
.type mm_song_effect_end_hook,%function
mm_song_effect_end_hook:
    push {r4,r5,r12,lr}
    mov r4,r0
    mov r5,r1
    bl mm_song_effect_end_trampoline
    SAVE
    mov r0,r4
    mov r1,r5
    bl mm_song_effect_ended
    RESTORE
    pop {r4,r5,r12,pc}
mm_song_effect_end_trampoline:
    .word 0xe92d43f0
    ldr pc,=0x003a9840
.ltorg

.global mm_song_warp_end_hook
.type mm_song_warp_end_hook,%function
mm_song_warp_end_hook:
    push {r4,r5,r12,lr}
    mov r4,r0
    mov r5,r1
    bl mm_song_warp_end_trampoline
    SAVE
    mov r0,r4
    mov r1,r5
    bl mm_song_effect_ended
    RESTORE
    pop {r4,r5,r12,pc}
mm_song_warp_end_trampoline:
    .word 0xe92d40f0
    ldr pc,=0x003a9c54
.ltorg

/* MM animation utilities use the game's VFP calling convention. */
.section .text.mm_enemy_resource,"ax",%progbits
.global mm_enemy_resource
.type mm_enemy_resource,%function
mm_enemy_resource:
    vmov s0,r2
    ldr ip,=0x513b6c
    bx ip
.size mm_enemy_resource,.-mm_enemy_resource
.section .text.mm_enemy_anim_segment,"ax",%progbits
.global mm_enemy_anim_segment
.type mm_enemy_anim_segment,%function
mm_enemy_anim_segment:
    vmov s1,r3
    ldr ip,[sp]
    vmov s2,ip
    cmp ip,#0
    ldreq ip,=0xbf800000
    ldrne ip,=0x3f800000
    vmov s0,ip
    mov ip,#0
    vmov s3,ip
    ldr ip,=0x46be34
    bx ip
.size mm_enemy_anim_segment,.-mm_enemy_anim_segment

.section .text.mm_enemy_trig,"ax",%progbits
.global mm_enemy_sin
.type mm_enemy_sin,%function
mm_enemy_sin:
    push {r4,lr}
    ldr ip,=0x2294a8
    blx ip
    vmov r0,s0
    pop {r4,pc}
.size mm_enemy_sin,.-mm_enemy_sin
.global mm_enemy_cos
.type mm_enemy_cos,%function
mm_enemy_cos:
    push {r4,lr}
    ldr ip,=0x229470
    blx ip
    vmov r0,s0
    pop {r4,pc}
.size mm_enemy_cos,.-mm_enemy_cos

/* Preserve local mesh calls; only the transmitted shadow drops camera masks. */
.global mm_visibility_begin_hook
.type mm_visibility_begin_hook,%function
mm_visibility_begin_hook:
    SAVE
    mov r0,r4
    bl mm_visibility_begin
    RESTORE
    ldr r0,=0x129bc
    ldr pc,=0x0020d284
.ltorg
.global mm_visibility_show_hook
.type mm_visibility_show_hook,%function
mm_visibility_show_hook:
    SAVE
    mov r3,lr
    mov r2,#1
    bl mm_visibility_change
    RESTORE
    ldr r0,[r0,#0xa0]
    ldr pc,=0x0021ac18
.ltorg
.global mm_visibility_hide_hook
.type mm_visibility_hide_hook,%function
mm_visibility_hide_hook:
    SAVE
    mov r3,lr
    mov r2,#0
    bl mm_visibility_change
    RESTORE
    ldr r0,[r0,#0xa0]
    ldr pc,=0x0021ac28
.ltorg
/* MM common actor culling: s0 is the forward distance, s1/s2 remain native extents. */
.global mm_distance_actor_hook
.type mm_distance_actor_hook,%function
mm_distance_actor_hook:
    SAVE
    mov r1,r0
    vmov r0,s0
    bl draw_distance_actor
    str r0,[sp,#8]
    RESTORE
    vadd.f32 s0,s0,s1
    ldr pc,=0x00190ea8
.ltorg


/* Only grass DRAW calls: native distance^2 -> distance^2 / scale^2.
 * The original per-group cutoff and per-blade alpha curve stay intact. */
.macro MM_DISTANCE_GRASS name, resume
.global \name
.type \name,%function
\name:
    bl 0x001cf23c
    ldr lr,=\resume
    SAVE
    vmov r0,s0
    mov r1,r7
    bl draw_distance_grass_squared
    str r0,[sp,#8]
    RESTORE
    ldr pc,=\resume
.ltorg
.endm
MM_DISTANCE_GRASS mm_distance_grass_group_hook,0x00436c24
MM_DISTANCE_GRASS mm_distance_grass_blade_hook,0x00436ec0

/* Rock draw callbacks consume a private linear-depth fade after actor culling. */
.macro MM_DISTANCE_ROCK name, resume
.global \name
.type \name,%function
\name:
    vldr s0,[r4,#0xf8]
    SAVE
    vmov r0,s0
    mov r1,r4
    bl draw_distance_rock_depth
    str r0,[sp,#8]
    RESTORE
    ldr pc,=\resume
.ltorg
.endm
MM_DISTANCE_ROCK mm_distance_rock_small_hook,0x00518290
MM_DISTANCE_ROCK mm_distance_rock_large_hook,0x00534ea4
MM_DISTANCE_ROCK mm_distance_bombrock_hook,0x0048728c
MM_DISTANCE_ROCK mm_distance_hammerrock_hook,0x004876f0
MM_DISTANCE_ROCK mm_distance_bombrock_pieces_hook,0x004a8018

.global mm_distance_hugerock_hook
.type mm_distance_hugerock_hook,%function
mm_distance_hugerock_hook:
    ldr r0,[r4,#0xf8]
    SAVE
    mov r1,r4
    bl draw_distance_rock_depth
    str r0,[sp,#144] /* saved r0, with every VFP register unchanged */
    RESTORE
    ldr pc,=0x004dbdc0
.ltorg

.global mm_horse_update_hook
.type mm_horse_update_hook,%function
mm_horse_update_hook:
    push {r4-r6,lr}
    mov r4,r0
    mov r5,r1
    bl horse_update_trampoline
    SAVE
    mov r0,r4
    mov r1,r5
    bl mm_network_horse_updated
    RESTORE
    pop {r4-r6,pc}
horse_update_trampoline:
    push {r4-r11,lr}
    ldr pc,=0x002b5d88
.ltorg

/* Replaces the call to the three-file handler of the file-select menu. */
.global mm_title_hook
.type mm_title_hook,%function
mm_title_hook:
    bl mm_title_before
    cmp r0,#0
    moveq r0,r4
    moveq r1,r7
    ldreq r12,=0x005b8964
    blxeq r12
    mov r0,r4
    bl mm_title_after
    ldr pc,=0x005bb9b4

/* The game's APT thread, woken by a parameter, loads its callback here.
 * While the connection keyboard runs, the parameters belong to it: skip the
 * callback and the signal to the main thread, which nothing would consume. */
.global mm_apt_parameter_hook
.type mm_apt_parameter_hook,%function
mm_apt_parameter_hook:
    ldr r12,=0x01071000  @ Connection.keyboard_active
    ldr r12,[r12]
    cmp r12,#0
    ldrne pc,=0x00124090
    ldr r1,[r4,#4]
    ldr pc,=0x00123e78
.ltorg

/* The game maps all remaining memory as its heap, then keeps 0x20000 bytes
 * of it outside its main allocator. Map 0x161000 bytes less for the keyboard,
 * SOC and ImGui's linear GPU memory. These pages are physically available. */
.global mm_reserve_native_heap
.type mm_reserve_native_heap,%function
mm_reserve_native_heap:
    sub r0,r0,#0x100000
    sub r0,r0,#0x1000
    sub r0,r0,#0x60000
    add r1,r0,#0x08000000
    ldr r12,=0x01071004  @ Connection.native_heap
    str r1,[r12]
    sub r4,r0,#0x20000
    ldr pc,=0x0010439c
.ltorg

/* The game's close routine tells the system the game closes, then ends the
 * process. End the network session first. */
.global mm_close_application_hook
.type mm_close_application_hook,%function
mm_close_application_hook:
    push {r0-r4,lr}
    bl mm_connection_exit
    pop {r0-r4,lr}
    push {r4-r12,lr}
    ldr pc,=0x001244b4
.ltorg

/* Sets an animation player's frame, which the game takes in s0. */
.global mm_player_frame
.type mm_player_frame,%function
mm_player_frame:
    vmov s0,r1
    ldr pc,=0x00192ae0
.ltorg

/* Entries of the notebook bottom-screen layout's own vtable. The update
 * receives the frame step in s0; the touch dispatch also gets the touch
 * flag in r1 and the touch position in s1/s2. Both continue natively. */
.global mm_notebook_update_hook
.type mm_notebook_update_hook,%function
mm_notebook_update_hook:
    SAVE
    bl mm_notebook_update
    RESTORE
    ldr pc,=0x00161bfc
.ltorg

.global mm_notebook_touch_hook
.type mm_notebook_touch_hook,%function
mm_notebook_touch_hook:
    SAVE
    vmov r2,s1
    vmov r3,s2
    bl mm_notebook_touch
    RESTORE
    ldr pc,=0x005fd3e8
.ltorg

/* The same entries of the layout class most pause screens share: the Quest
 * Status button acts on its own layout only. */
.global mm_quest_update_hook
.type mm_quest_update_hook,%function
mm_quest_update_hook:
    SAVE
    bl mm_quest_update
    RESTORE
    ldr pc,=0x00161bfc
.ltorg

.global mm_quest_touch_hook
.type mm_quest_touch_hook,%function
mm_quest_touch_hook:
    SAVE
    vmov r2,s1
    vmov r3,s2
    bl mm_quest_touch
    RESTORE
    ldr pc,=0x005fd3e8
.ltorg
