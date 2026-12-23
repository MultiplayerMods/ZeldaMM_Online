#ifndef MP_PROTOCOL_H
#define MP_PROTOCOL_H
#include <stdint.h>
#include <stddef.h>
#include <modrelay/players.h>
#include "song_events.h"
#define MP_MAX_LIMBS 32u
#define MP_LIMB_WORDS 13u
#define MP_POSE_FORMAT 6u
#define MP_FORM_HUMAN 4u
#define MP_MAX_ATTACHMENTS 7u
#define MP_MAX_VISUAL_MODELS (2u+MP_MAX_ATTACHMENTS)
#define MP_MAX_MESHES 128u
#define MP_MAX_POSE_MATERIALS 64u
#define MP_OBJECT_LIMIT 0x2a1u
#define MP_CMB_LIMIT 512u
#define MP_MATERIAL_WORDS (0x178u/4u)
#define MP_ARMATURE_APPLIED 1u
#define MP_ARMATURE_MISMATCH 3u
#define MP_ARMATURE_INVALID 4u
/* Each channel has exactly one writer. Odd seq means writing; even means complete.
 * Matrices/limb data are values, never process pointers. Age is part of the format. */
/* Stable archive/model indices; no process address is valid on the wire. */
typedef struct {
    uint32_t object_id,cmb_index,limb_count,mesh_count;
    uint32_t scale[3],render_matrix[12],limbs[MP_MAX_LIMBS][12];
    uint32_t mesh_visible[4],material_count;
    uint32_t materials[MP_MAX_POSE_MATERIALS][MP_MATERIAL_WORDS];
    uint32_t material_banks[MP_MAX_POSE_MATERIALS][2]; /* optional object / CMAB index */
} ModelPose;
typedef struct PoseChannel {
    uint32_t seq, valid, age, limb_count, scene, heartbeat, format;
    uint32_t source_seq, source_epoch, reserved; /* reserved must be zero */
    uint32_t limbs[MP_MAX_LIMBS][MP_LIMB_WORDS];
    uint32_t render_matrix[12]; /* MTX34: rotation, scale and world translation */
    uint32_t position_bits[3]; /* Actor.world.pos, same capture as the matrix */
    uint32_t root_valid, root_matrix[12]; /* after the source's native limb override */
    uint32_t mesh_count, mesh_visible[4]; /* discrete render groups, never pointers */
    uint32_t object_id,cmb_index,held_item,shield,mask,room;
    uint32_t scale[3],attachment_count;
    uint32_t material_count,materials[MP_MAX_POSE_MATERIALS][MP_MATERIAL_WORDS];
    uint32_t material_banks[MP_MAX_POSE_MATERIALS][2];
    ModelPose attachments[MP_MAX_ATTACHMENTS];
    uint32_t horse_valid;ModelPose horse; /* independent visual, no actor/controller pointers */
    uint32_t time_seq,time_valid,time_day,time_value; /* gameplay clock, no pointers */
    uint32_t time_cycle[3];
} PoseChannel;
static inline int mp_finite(uint32_t bits) {return (bits&0x7f800000u)!=0x7f800000u;}
static inline int mp_material_valid(const uint32_t *m) {
    if(m[0xe0/4]>3 || m[0x12c/4]>3)return 0;
    for(unsigned i=1;i<0xb4/4;i++)if(!mp_finite(m[i]))return 0;
    for(unsigned i=0;i<m[0xe0/4];i++) {
        unsigned base=(0xe4+i*0x18)/4;
        if((m[base]&255)>2)return 0;
        for(unsigned j=1;j<6;j++)if(!mp_finite(m[base+j]))return 0;
    }
    for(unsigned i=0;i<m[0x12c/4];i++) {
        unsigned base=(0x130+i*0x18)/4;
        if((int16_t)m[base]<-1 || !mp_finite(m[base+3]) || !mp_finite(m[base+4]))return 0;
    }
    return 1;
}
static inline int mp_bank_valid(const uint32_t bank[2]) {
    return bank[0]?bank[0]<MP_OBJECT_LIMIT && bank[1]<512:bank[1]==0;
}
/* Shared validation of the actual game format, including untrusted network
 * input. The primary model's materials may be left out once checked: they
 * are most of the work and change only with form, mask or equipment. */
static inline uint32_t mp_validate_pose(const PoseChannel *pose,
    uint32_t model_age,uint32_t model_limbs,int materials) {
    if(pose->format!=MP_POSE_FORMAT || pose->age>MP_FORM_HUMAN ||
       !pose->limb_count || pose->limb_count>MP_MAX_LIMBS || pose->root_valid!=1 ||
       !pose->mesh_count || pose->mesh_count>MP_MAX_MESHES)
        return MP_ARMATURE_INVALID;
    for(uint32_t i=pose->mesh_count;i<MP_MAX_MESHES;i++)
        if((pose->mesh_visible[i/32]>>(i%32))&1u)return MP_ARMATURE_INVALID;
    if(pose->age!=model_age || pose->limb_count!=model_limbs)
        return MP_ARMATURE_MISMATCH;
    for(uint32_t i=0;i<pose->limb_count;i++) for(uint32_t j=0;j<12;j++)
        if((pose->limbs[i][j]&0x7f800000u)==0x7f800000u)
            return MP_ARMATURE_INVALID;
    for(uint32_t i=0;i<12;i++)
        if((pose->render_matrix[i]&0x7f800000u)==0x7f800000u ||
           (pose->root_matrix[i]&0x7f800000u)==0x7f800000u) return MP_ARMATURE_INVALID;
    for(uint32_t i=0;i<3;i++)
        if((pose->position_bits[i]&0x7f800000u)==0x7f800000u) return MP_ARMATURE_INVALID;
    if(pose->reserved || !pose->object_id || pose->object_id>=MP_OBJECT_LIMIT || pose->cmb_index>=MP_CMB_LIMIT ||
       pose->scene>=0x100 || pose->room>255 || pose->held_item>255 || pose->shield>255 || pose->mask>255 ||
       pose->material_count>MP_MAX_POSE_MATERIALS || pose->attachment_count>MP_MAX_ATTACHMENTS || pose->horse_valid>1u)return MP_ARMATURE_INVALID;
    for(unsigned j=0;j<3;j++)if((pose->scale[j]&0x7f800000u)==0x7f800000u)return MP_ARMATURE_INVALID;
    if(materials)for(unsigned i=0;i<pose->material_count;i++)if(!mp_material_valid(pose->materials[i]) || !mp_bank_valid(pose->material_banks[i]))return MP_ARMATURE_INVALID;
    for(unsigned k=0;k<pose->attachment_count+pose->horse_valid;k++) {
        const ModelPose *m=k<pose->attachment_count?&pose->attachments[k]:&pose->horse;
        if(k==pose->attachment_count && (m->object_id!=0x7du || m->cmb_index!=0 || m->limb_count!=25))return MP_ARMATURE_INVALID;
        if(!m->object_id || m->object_id>=MP_OBJECT_LIMIT || m->cmb_index>=MP_CMB_LIMIT || !m->limb_count ||
           m->limb_count>MP_MAX_LIMBS || !m->mesh_count || m->mesh_count>MP_MAX_MESHES || m->material_count>MP_MAX_POSE_MATERIALS)return MP_ARMATURE_INVALID;
        for(unsigned i=0;i<m->material_count;i++)if(!mp_material_valid(m->materials[i]) || !mp_bank_valid(m->material_banks[i]))return MP_ARMATURE_INVALID;
        for(unsigned j=0;j<3;j++)if((m->scale[j]&0x7f800000u)==0x7f800000u)return MP_ARMATURE_INVALID;
        for(unsigned j=0;j<12;j++)if((m->render_matrix[j]&0x7f800000u)==0x7f800000u)return MP_ARMATURE_INVALID;
        for(unsigned i=0;i<m->limb_count;i++)for(unsigned j=0;j<12;j++)
            if((m->limbs[i][j]&0x7f800000u)==0x7f800000u)return MP_ARMATURE_INVALID;
        for(unsigned i=m->mesh_count;i<MP_MAX_MESHES;i++)
            if((m->mesh_visible[i/32]>>(i%32))&1u)return MP_ARMATURE_INVALID;
    }
    return MP_ARMATURE_APPLIED;
}
static inline uint32_t mp_validate_skeleton(const PoseChannel *pose,uint32_t model_age,uint32_t model_limbs) {
    return mp_validate_pose(pose,model_age,model_limbs,1);
}
#include <zelda3ds/pose.h>
#define MP_GUEST_ADDRESS 0x00a00000u
/* Independent writers, sequence published last; no host/guest pointers. */
typedef struct {
    uint32_t seq,valid,day,time,heartbeat,gameplay,accelerating,step;
} GameClockState; /* game writer; seq published last */
typedef struct {
    uint32_t seq,enabled,day,time,heartbeat;
} TimeTarget; /* network writer; fresh consensus target */
/* Worker-only pause lease, tied to one completed game-thread pose. */
typedef struct {
    uint32_t seq,valid,heartbeat,source_seq,source_epoch;
} LocalPresence;

/* The mod's own state, one per player slot (party.h holds the others). */
typedef struct SharedMemoryBus {
    uint32_t mod_heartbeat, thread_result;
    /* Local player, under pose_seq: odd while the game thread writes it. */
    uint32_t pose_seq, player_guest, context_guest, position_bits[3];
    PoseChannel local_skeleton;
    /* Remote models submitted in this slot's last draw. */
    uint32_t model_count;
    GameClockState clock;
    TimeTarget time_target;
    SongEventBus songs;
    LocalPresence presence;
} SharedMemoryBus;
#ifdef __cplusplus
static_assert(sizeof(SharedMemoryBus)<0x80000);
static_assert(sizeof(PoseChannel)%4==0);
#else
_Static_assert(sizeof(SharedMemoryBus)<0x80000,"Shared bus exceeds reserve");
_Static_assert(sizeof(PoseChannel)%4==0,"Unaligned protocol");
#endif
#endif
