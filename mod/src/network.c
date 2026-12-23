/* MM capture and rendering. The game keeps the full render structures private
 * and exchanges compact visual values through ModRelay. */
#include "relay_config.h"
#include <modrelay/words.h>
#include <modrelay/resend.h>
#include "visual.h"
#include "network.h"
#include "nameplates.h"
#include "relay_gameplay.h"
#include <modrelay/matrix_blend.h>
#include "game_data/party.h"
#define MODRELAY_FREESTANDING_C
#include <modrelay/memory_bus.h>
#include "connection.h"
#include <3ds/svc.h>
#define U32(a) (*(uint32_t *)(uintptr_t)(a))
#define U16(a) (*(uint16_t *)(uintptr_t)(a))
#define U8(a) (*(uint8_t *)(uintptr_t)(a))
#define VS ((MMVisualState *)(uintptr_t)MM_STATE_ADDRESS)
#define BUS ((volatile SharedMemoryBus *)(uintptr_t)MP_GUEST_ADDRESS)
#define PARTY ((volatile PartySyncBus *)(uintptr_t)MP_PARTY_ADDRESS)
#define NETWORK_STATE_ADDRESS 0x00800000u
#define PLAYBACK_ADDRESS 0x00940000u
#define HISTORY_BUFFER_ADDRESS 0x00980000u
#define RELAY_MESSAGES_ADDRESS 0x00cd8000u
#define RESERVE_END MM_IMGUI_ADDRESS
#define RELAY_MESSAGES MM_POSE_LANE
#define RELAY_BUFFER ((uint8_t *)0x00aa0000u)
#define NS ((MMNetworkState *)(uintptr_t)NETWORK_STATE_ADDRESS)
#define RELAY_HISTORY_BUFFER ((uint8_t *)HISTORY_BUFFER_ADDRESS)
_Static_assert(MP_GUEST_ADDRESS+sizeof(SharedMemoryBus)<=0x00aa0000u,"Relay scratch overlaps pose state");
_Static_assert(0x00aa0000u+sizeof(PoseChannel)<=0x00ae0000u,"Relay scratch overlaps nameplate font");
_Static_assert(MP_PARTY_ADDRESS+sizeof(PartySyncBus)<=RELAY_MESSAGES_ADDRESS,"Party state overlaps relay");
_Static_assert(HISTORY_BUFFER_ADDRESS+sizeof(PoseChannel)<=MP_GUEST_ADDRESS,"History scratch overlaps guest state");
_Static_assert(RELAY_MESSAGES_ADDRESS+MR_BUS_BUFFERED_BYTES(sizeof(PoseChannel))<=RESERVE_END,"Relay messages exceed BSS");
#define MAX_OBJECTS 36u
typedef struct {uint32_t model,object,index,environment;} RemoteModel;
typedef struct {
    PoseChannel captured,candidate,cached[MR_BUS_PEERS];
    ModelPose scratch,horse;
    uint32_t horse_actor,horse_model,horse_frame,horse_ready;
    RemoteModel models[MR_BUS_PEERS][MP_MAX_VISUAL_MODELS];
    uint32_t relay_seq[MR_BUS_PEERS], relay_peer[MR_BUS_PEERS], relay_mode;
    uint32_t epoch,drawing_model,published_primary;
    /* Material records travel only when they change (see MaterialSync). */
    mr_resend sent_materials;uint32_t material_hash[MR_BUS_PEERS];
    uint32_t checked_material_hash; /* own records last found valid */
    const ModelPose *drawing;
    uint8_t objects[0x2e28]; /* native full ObjectContext; explicitly owned */
} MMNetworkState;
_Static_assert(NETWORK_STATE_ADDRESS+sizeof(MMNetworkState)<=PLAYBACK_ADDRESS,"MM network state exceeds reserved memory");
static int pointer(uint32_t p){return p>=0x100000 && p<0x40000000 && !(p&3);}
static volatile SharedMemoryBus *bus(unsigned slot) {return slot?&PARTY->extra[slot-1]:BUS;}

/* Pose records are large (236 KB) and mostly unused: copies and clears
 * cover only what their counts reach, the only part ever read. */
static void mm_clear_model(ModelPose *model) {
    mr_zero_words(model,offsetof(ModelPose,materials));
}
static void mm_copy_model(ModelPose *out,const ModelPose *model) {
    mr_copy_words(out,model,offsetof(ModelPose,materials)+model->material_count*sizeof(model->materials[0]));
    mr_copy_words(out->material_banks,model->material_banks,model->material_count*sizeof(model->material_banks[0]));
}
/* Everything but the primary model's materials, most of a pose (42 records
 * of 376 bytes for Link). Their readers take them from the received pose. */
static void mm_copy_motion_pose(PoseChannel *out,const PoseChannel *pose) {
    mr_copy_words(out,pose,offsetof(PoseChannel,materials));
    for(unsigned i=0;i<pose->attachment_count;i++)mm_copy_model(&out->attachments[i],&pose->attachments[i]);
    out->horse_valid=pose->horse_valid;
    if(pose->horse_valid)mm_copy_model(&out->horse,&pose->horse);
}
static void mm_copy_playback_pose(PoseChannel *out,const PoseChannel *pose) {
    mm_copy_motion_pose(out,pose);
    mr_copy_words(out->materials,pose->materials,pose->material_count*sizeof(pose->materials[0]));
    mr_copy_words(out->material_banks,pose->material_banks,pose->material_count*sizeof(pose->material_banks[0]));
}
/* The delay line interpolates transforms. Material parameters, visible
 * meshes and equipment come from the latest complete packet for the peer. */
typedef struct {
    uint32_t object_id, cmb_index, limb_count;
    uint32_t scale[3], matrix[12], limbs[MP_MAX_LIMBS][12];
} ModelMotion;

typedef struct {
    uint32_t age, scene, room, source_seq, source_epoch;
    uint32_t position[3], attachment_count, horse_valid;
    ModelMotion primary, attachments[MP_MAX_ATTACHMENTS], horse;
} PoseMotion;

static void record_model(ModelMotion *out, uint32_t object, uint32_t cmb, uint32_t count,
                         const uint32_t *scale,const uint32_t *matrix,const void *limbs,size_t stride) {
    out->object_id=object;out->cmb_index=cmb;out->limb_count=count;
    mr_copy_words(out->scale,scale,sizeof(out->scale));
    mr_copy_words(out->matrix,matrix,sizeof(out->matrix));
    for(unsigned i=0;i<count;i++)
        mr_copy_words(out->limbs[i],(const uint8_t *)limbs+i*stride,sizeof(out->limbs[i]));
}

static void record_attachment(ModelMotion *out,const ModelPose *model) {
    record_model(out,model->object_id,model->cmb_index,model->limb_count,
                 model->scale,model->render_matrix,model->limbs,sizeof(model->limbs[0]));
}

static void record_motion(PoseMotion *out,const PoseChannel *pose) {
    out->age=pose->age;out->scene=pose->scene;out->room=pose->room;
    out->source_seq=pose->source_seq;out->source_epoch=pose->source_epoch;
    out->attachment_count=pose->attachment_count;out->horse_valid=pose->horse_valid;
    mr_copy_words(out->position,pose->position_bits,sizeof(out->position));
    record_model(&out->primary,pose->object_id,pose->cmb_index,pose->limb_count,
                 pose->scale,pose->render_matrix,pose->limbs,sizeof(pose->limbs[0]));
    for(unsigned i=0;i<pose->attachment_count;i++)
        record_attachment(&out->attachments[i],&pose->attachments[i]);
    if(pose->horse_valid)record_attachment(&out->horse,&pose->horse);
}

static int matches_model(const ModelMotion *motion,uint32_t object,uint32_t cmb,uint32_t count) {
    return motion->object_id==object && motion->cmb_index==cmb && motion->limb_count==count;
}

static int mm_pose_continuous(const PoseMotion *a,const PoseChannel *b) {
    if(a->age!=b->age || a->scene!=b->scene || a->room!=b->room ||
       a->source_epoch!=b->source_epoch ||
       !matches_model(&a->primary,b->object_id,b->cmb_index,b->limb_count))return 0;
    float distance=0;
    for(unsigned i=0;i<3;i++){
        const float delta=mr_float(a->position[i])-mr_float(b->position_bits[i]);
        distance+=delta*delta;
    }
    return distance<=40000.0f;
}

static void blend_vector(uint32_t *out,const uint32_t *target,float t) {
    for(unsigned i=0;i<3;i++){
        const float value=mr_float(out[i]);
        out[i]=mr_bits(value+(mr_float(target[i])-value)*t);
    }
}

static void apply_model_motion(uint32_t *scale,uint32_t *matrix,void *limbs,size_t stride,
                               const ModelMotion *from,const ModelMotion *to,float t) {
    mr_copy_words(scale,from->scale,sizeof(from->scale));
    mr_copy_words(matrix,from->matrix,sizeof(from->matrix));
    if(to) {
        blend_vector(scale,to->scale,t);
        mr_blend_rows_keep_basis(matrix,to->matrix,t);
    }
    for(unsigned i=0;i<from->limb_count;i++) {
        uint32_t *dst=(uint32_t *)((uint8_t *)limbs+i*stride);
        mr_copy_words(dst,from->limbs[i],sizeof(from->limbs[i]));
        if(to)mr_blend_rows_keep_basis(dst,to->limbs[i],t);
    }
}

static void apply_attachment_motion(ModelPose *model,const ModelMotion *from,const ModelMotion *to,float t) {
    if(!matches_model(from,model->object_id,model->cmb_index,model->limb_count))return;
    if(to && !matches_model(to,model->object_id,model->cmb_index,model->limb_count))to=0;
    apply_model_motion(model->scale,model->render_matrix,model->limbs,sizeof(model->limbs[0]),from,to,t);
}

static void apply_motion(PoseChannel *out,const PoseMotion *from,const PoseMotion *to,float t) {
    mr_copy_words(out->position_bits,from->position,sizeof(from->position));
    if(to)blend_vector(out->position_bits,to->position,t);
    apply_model_motion(out->scale,out->render_matrix,out->limbs,sizeof(out->limbs[0]),
                       &from->primary,to?&to->primary:0,t);
    for(unsigned i=0;i<out->attachment_count && i<from->attachment_count;i++)
        apply_attachment_motion(&out->attachments[i],&from->attachments[i],
                                to && i<to->attachment_count?&to->attachments[i]:0,t);
    if(out->horse_valid && from->horse_valid)
        apply_attachment_motion(&out->horse,&from->horse,to && to->horse_valid?&to->horse:0,t);
}
#include "pose_playback.h"
#define PLAYBACK ((PosePlayback *)PLAYBACK_ADDRESS)
_Static_assert(PLAYBACK_ADDRESS+MR_BUS_PEERS*sizeof(PosePlayback)<=HISTORY_BUFFER_ADDRESS,
               "Playback overlaps relay history");

/* The primary model's materials are most of a pose (16 of 18 KB for Link)
 * and change only with form, mask or equipment: they travel as described in
 * modrelay/resend.h, for six poses after a change and once a second. A
 * receiver waits for them when the hash differs from the last it got. */
enum { MaterialRepeats = 6, MaterialRefresh = 30 };
typedef struct { uint32_t hash, included; } MaterialSync;
static uint32_t material_hash(const PoseChannel *pose) {
    uint32_t h=mr_hash_words(2166136261u^pose->material_count,pose->materials,pose->material_count*sizeof(pose->materials[0]));
    return mr_hash_words(h,pose->material_banks,pose->material_count*sizeof(pose->material_banks[0]))|1u;
}
/* The renderer's large fixed arrays stay local. Only active material records
 * and attachments are serialized, and only the guest understands this layout. */
typedef struct { uint8_t *cursor; uint32_t remaining; } RelayPacket;
static int relay_field(RelayPacket *packet,void *value,uint32_t bytes,int encode) {
    if(bytes>packet->remaining)return 0;
    if(encode)mr_copy_words(packet->cursor,value,bytes);
    else mr_copy_words(value,packet->cursor,bytes);
    packet->cursor+=bytes;packet->remaining-=bytes;
    return 1;
}
static int relay_model(RelayPacket *packet,ModelPose *model,int encode) {
    return relay_field(packet,model,offsetof(ModelPose,materials),encode) &&
        model->material_count<=MP_MAX_POSE_MATERIALS &&
        relay_field(packet,model->materials,model->material_count*sizeof(model->materials[0]),encode) &&
        relay_field(packet,model->material_banks,model->material_count*sizeof(model->material_banks[0]),encode);
}
static int relay_pose(RelayPacket *packet,PoseChannel *pose,MaterialSync *sync,int encode) {
    if(!relay_field(packet,pose,offsetof(PoseChannel,materials),encode) || pose->valid>1)return 0;
    if(!pose->valid)return 1;
    if(pose->material_count>MP_MAX_POSE_MATERIALS || pose->attachment_count>MP_MAX_ATTACHMENTS ||
       !relay_field(packet,sync,sizeof(*sync),encode) || sync->included>1)
        return 0;
    if(sync->included &&
       (!relay_field(packet,pose->materials,pose->material_count*sizeof(pose->materials[0]),encode) ||
        !relay_field(packet,pose->material_banks,pose->material_count*sizeof(pose->material_banks[0]),encode)))
        return 0;
    for(unsigned i=0;i<pose->attachment_count;i++)
        if(!relay_model(packet,&pose->attachments[i],encode))return 0;
    return relay_field(packet,&pose->horse_valid,sizeof(pose->horse_valid),encode) &&
        pose->horse_valid<=1 && (!pose->horse_valid || relay_model(packet,&pose->horse,encode));
}
static int same_pose_context(const uint8_t *previous,const uint8_t *latest) {
    const PoseChannel *a=(const PoseChannel *)previous,*b=(const PoseChannel *)latest;
    return a->valid==1 && b->valid==1 && a->age==b->age && a->scene==b->scene &&
        a->source_epoch==b->source_epoch && a->room==b->room &&
        a->object_id==b->object_id && a->cmb_index==b->cmb_index && a->limb_count==b->limb_count;
}
static uint8_t *relay_history(unsigned peer,mr_message *frame) {
    const uint32_t previous=NS->relay_seq[peer];
    /* Only the Hub keeps a history; the network delivers the latest pose. */
    if(mm_transport->mode==MR_TRANSPORT_NETWORK || !previous || frame->sequence<=previous || frame->peer!=NS->relay_peer[peer] ||
       frame->size<offsetof(PoseChannel,materials) || ((const PoseChannel *)RELAY_BUFFER)->valid!=1)
        return RELAY_BUFFER;
    const uint32_t waiting=(frame->sequence-previous)/2u;
    if(waiting<=1)return RELAY_BUFFER;
    const uint32_t wanted=waiting>3u?frame->sequence-4u:mr_bus_next(previous);
    const mr_mailbox *entry=(const mr_mailbox *)((const uint8_t *)RELAY_MESSAGES+
        mr_bus_history_offset(sizeof(PoseChannel),peer,wanted));
    if(mr_config_load(&entry->sequence)!=wanted)return RELAY_BUFFER;
    const mr_message saved={wanted,entry->size,entry->peer,entry->kind};
    if(saved.peer!=frame->peer || saved.kind!=frame->kind || saved.size<offsetof(PoseChannel,materials) ||
       saved.size>sizeof(PoseChannel) || (saved.size&3u))return RELAY_BUFFER;
    mr_copy_words(RELAY_HISTORY_BUFFER,entry+1,saved.size);
    mr_config_fence();
    if(mr_config_load(&entry->sequence)!=wanted || !same_pose_context(RELAY_HISTORY_BUFFER,RELAY_BUFFER))
        return RELAY_BUFFER;
    *frame=saved;
    return RELAY_HISTORY_BUFFER;
}
static uint32_t offset_x(uint32_t value) { return mr_bits(mr_float(value)+50.0f); }
static void offset_model(uint32_t *matrix,uint32_t limbs[][12],unsigned count) {
    matrix[3]=offset_x(matrix[3]);
    for(unsigned i=0;i<count;i++)limbs[i][3]=offset_x(limbs[i][3]);
}
static void offset_loopback(PoseChannel *pose) {
    pose->position_bits[0]=offset_x(pose->position_bits[0]);
    pose->render_matrix[3]=offset_x(pose->render_matrix[3]);
    for(unsigned i=0;i<pose->limb_count;i++)pose->limbs[i][3]=offset_x(pose->limbs[i][3]);
    for(unsigned i=0;i<pose->attachment_count;i++) {
        ModelPose *model=&pose->attachments[i];
        offset_model(model->render_matrix,model->limbs,model->limb_count);
    }
    if(pose->horse_valid)offset_model(pose->horse.render_matrix,pose->horse.limbs,pose->horse.limb_count);
}
static void receive_relay_pose(unsigned peer,PoseChannel *pose) {
    mr_message frame;
    if(mr_transport_receive(mm_transport,RELAY_MESSAGES,peer,NS->relay_seq[peer],&frame,RELAY_BUFFER,sizeof(*pose))==
       MR_TRANSFER_OK) {
        uint8_t *bytes=relay_history(peer,&frame);
        NS->relay_seq[peer]=frame.sequence;
        const int loopback=frame.kind==MR_BUS_KIND_LIMIT;
        /* Names follow the pose owner. */
        const int accepted=frame.size!=0;
        if(!accepted || NS->relay_peer[peer]!=frame.peer) {
            NS->relay_peer[peer]=accepted?frame.peer:0;
            NS->material_hash[peer]=0;
            pose->valid=0;
            PLAYBACK[peer].clock.initialized=0;
        }
        RelayPacket packet={bytes,frame.size};
        PoseChannel *candidate=&NS->candidate;
        MaterialSync sync={0,0};
        if(accepted && frame.peer && (frame.kind==1 || loopback) && relay_pose(&packet,candidate,&sync,0) && !packet.remaining) {
            /* Without its records, a pose keeps the peer's last ones, already
             * checked when they came, if the hash matches. */
            const int known=candidate->valid && !sync.included && sync.hash==NS->material_hash[peer] &&
                candidate->material_count==pose->material_count;
            if(!candidate->valid)pose->valid=0;
            else if((sync.included || known) &&
                    mp_validate_pose(candidate,candidate->age,candidate->limb_count,!known)==MP_ARMATURE_APPLIED) {
                if(loopback)offset_loopback(candidate);
                if(known)mm_copy_motion_pose(pose,candidate);
                else {mm_copy_playback_pose(pose,candidate);NS->material_hash[peer]=sync.hash;}
            }
        }
    }
    if(pose->valid)pose->heartbeat=BUS->mod_heartbeat;
}
/* A menu may suspend every rendering hook. The independent worker only
 * publishes a small lease; it never writes the pose or touches render resources.
 * Context, actor, form, room and primary must still belong to that exact pose. */
static int paused_source(void) {
    uint32_t ctx=BUS->context_guest,player=BUS->player_guest;
    if(!pointer(ctx) || U32(0x690a1c)!=ctx || !pointer(player) ||
       U32(ctx+0x20dc)!=player || U16(player)!=0 || U8(player+2)!=2)return 0;
    if(!(U16(ctx+0xaac) || U16(ctx+0x86ac)) ||
       U8(ctx+0xc4ca) || U8(ctx+0xc529) || U8(ctx+0xc85a))return 0;
    return BUS->local_skeleton.valid==1 && BUS->local_skeleton.source_epoch==NS->epoch &&
        U16(ctx+0x148)==BUS->local_skeleton.scene && U8(ctx+0xc260)==BUS->local_skeleton.room &&
        U8(player+0x1ff)==BUS->local_skeleton.age &&
        U32(player+0x368)==NS->published_primary && NS->published_primary!=0;
}
void mm_network_presence_tick(void) {
    uint32_t pose_seq=BUS->pose_seq,source_seq=BUS->local_skeleton.seq;
    uint32_t valid=pose_seq && !(pose_seq&1u) && source_seq && !(source_seq&1u) && paused_source();
    uint32_t source=BUS->local_skeleton.source_seq,epoch=BUS->local_skeleton.source_epoch;
    mr_config_fence();
    if(pose_seq!=BUS->pose_seq || source_seq!=BUS->local_skeleton.seq)valid=0;
    uint32_t seq=(BUS->presence.seq&~1u)+2;BUS->presence.seq=seq-1;mr_config_fence();
    BUS->presence.valid=valid;BUS->presence.heartbeat=BUS->mod_heartbeat;
    BUS->presence.source_seq=source;BUS->presence.source_epoch=epoch;
    mr_config_fence();BUS->presence.seq=seq;
}
static void worker(void *unused) {
    (void)unused;
    for(;;) {
        uint32_t heartbeat=BUS->mod_heartbeat+1;
        for(unsigned i=0;i<MR_BUS_PEERS;i++)bus(i)->mod_heartbeat=heartbeat;
        mm_network_presence_tick();
        svcSleepThread(16000000LL);
    }
}
void mm_network_init(void) {
    mr_zero_words(NS,sizeof(*NS));mr_zero_words((void *)BUS,sizeof(*BUS));mr_zero_words((void *)PARTY,sizeof(*PARTY));
    mm_nameplates_init();
    mr_bus_init_channel(RELAY_MESSAGES,MR_BUS_BUFFERED_BYTES(sizeof(PoseChannel)),"zelda-mm-3ds",
                        MM_RELAY_PROTOCOL,sizeof(PoseChannel),0,MM_RELAY_AUX_MASK);
    for(unsigned peer=0;peer<MR_BUS_PEERS;peer++)PLAYBACK[peer].clock.initialized=0;
    NS->epoch=1;
    uint32_t thread=0;
    /* The heartbeat is the mod's 16 ms clock. Run it just above the game's
     * priority (0x30): at equal priority it only runs when the game thread
     * blocks, and a busy frame stretches every tick-based delay. */
    BUS->thread_result=(uint32_t)svcCreateThread(&thread,worker,0,(uint32_t *)0x00ba0000u,0x2f,-2);
}
void mm_release_remote_model(uint32_t model) {
    if(!model)return;
    /* 20AAA8 queues the model for later frame callbacks (11EF3C/5EEEE4)
     * before drawing it. The destructor does not remove those references.
     * Player/instrument changes can retire a clone within that same frame:
     * remove only our instance from all native queues before freeing it.
     * Each collection has three vectors: vtable, count, 256 model pointers. */
    for(unsigned collection=0;collection<2;collection++) {
        uint32_t base=U32(0x727598u+4u+collection*4u);
        if(!pointer(base))continue;
        for(unsigned lane=0;lane<3;lane++) {
            uint32_t queue=base+lane*0x408u,count=U32(queue+4),kept=0;
            if(U32(queue)!=0x63c0a8u || count>256u)continue;
            for(unsigned i=0;i<count;i++) {
                uint32_t entry=U32(queue+8+i*4);
                if(entry!=model)U32(queue+8+kept++*4)=entry;
            }
            for(unsigned i=kept;i<count;i++)U32(queue+8+i*4)=0;
            U32(queue+4)=kept;
        }
    }
    ++VS->busy;((void (*)(uint32_t,uint32_t))0x1ee6c4)(0,model);--VS->busy;
}
static void retire(RemoteModel *m) {
    uint32_t model=m->model;mr_zero_words(m,sizeof(*m));
    mm_release_remote_model(model);
}
static void retire_peer(unsigned peer) {
    mm_nameplates_remove(peer);
    for(unsigned j=0;j<MP_MAX_VISUAL_MODELS;j++)retire(&NS->models[peer][j]);
    PLAYBACK[peer].clock.initialized=0;
    bus(peer)->model_count=0;
}
void mm_network_reset(void) {
    NS->published_primary=0;NS->horse_actor=NS->horse_model=NS->horse_ready=0;mr_config_fence();
    for(unsigned i=0;i<MR_BUS_PEERS;i++)retire_peer(i);
    /* All borrowers are destroyed BEFORE native resource teardown. */
    for(unsigned i=0;i<NS->objects[0];i++) {
        uint32_t entry=(uint32_t)(uintptr_t)NS->objects+4+i*0xac;
        if(U16(entry) && pointer(U32(entry+4))) {
            uint32_t data=U32(entry+4);
            ++VS->busy;((void (*)(uint32_t))0x1e477c)(entry+0x10);
            ((void (*)(uint32_t,uint32_t))0x1daf18)(0x72f7f0,data);--VS->busy;
        }
    }
    mr_zero_words(NS->objects,sizeof(NS->objects));
    if(!++NS->epoch)NS->epoch=1;
    BUS->local_skeleton.valid=0;
}
void mm_network_unavailable(void) {
    enum { Bytes = offsetof(PoseChannel, materials) };
    mr_zero_words(RELAY_BUFFER, Bytes);
    mr_transport_send(mm_transport,RELAY_MESSAGES,1,RELAY_BUFFER,Bytes);
    mm_relay_publish_pose_status(0,-1);
}
static int horse_actor(uint32_t a) {
    return pointer(a) && U16(a)==0xdu && U8(a+2)==1u &&
        U32(a+0x140) && U32(a+0x144)==0x35dd9cu;
}
static void observe_horse(void) {
    uint32_t a=0,ctx=VS->context,p=VS->player;
    /* A nearby/owned horse is not enough: publish only the actual rider link
     * while native Player.stateFlags1 says Link is mounted. */
    if(pointer(ctx) && pointer(p) && VS->form==4u && (U32(p+0x11db0)&0x800000u)) {
        uint32_t ride=U32(p+0x128);
        if(horse_actor(ride))a=ride;
    }
    uint32_t model=a?U32(a+0x24c):0;
    if(a!=NS->horse_actor || model!=NS->horse_model)NS->horse_ready=0;
    NS->horse_actor=a;NS->horse_model=pointer(model)?model:0;
    if(!NS->horse_model || (a && (U32(a+0xf38)&0x2000u)))NS->horse_ready=0;
}
void mm_network_begin(void) {
    mr_zero_words(&NS->captured,offsetof(PoseChannel,materials));
}
/* Identify an already initialized CMB manager without modifying game objects. */
static int identity(uint32_t resource,uint32_t *object,uint32_t *index) {
    uint32_t context=VS->context+0x9438,count=U8(context);
    if(count>36)return 0;
    for(unsigned i=0;i<count;i++) {
        uint32_t entry=context+4+i*0xac,archive=entry+0x10;
        if((int16_t)U16(entry)<=0 || !U32(entry+8))continue;
        uint32_t type=U32(archive+0x1c),types=U32(archive+0xc),array=U32(archive+0x60);
        if(type==0xffffffffu || type>=16 || !pointer(types) || !pointer(array))continue;
        uint32_t n=U32(types+type*16);if(n>MP_CMB_LIMIT)continue;
        for(unsigned j=0;j<n;j++)if(U32(array+j*4)==resource){*object=U16(entry);*index=j;return 1;}
    }
    return 0;
}
/* Resolve material texture banks through the archive's native CMAB table.
 * End-of-record pointers are represented by resource indices on the wire. */
static int bank_identity(uint32_t textures,uint32_t table,uint32_t out[2]) {
    if(!textures)return 1;
    uint32_t context=VS->context+0x9438,count=U8(context);if(count>36)return 0;
    for(unsigned i=0;i<count;i++) {
        uint32_t entry=context+4+i*0xac,archive=entry+0x10;
        if((int16_t)U16(entry)<=0 || !U32(entry+8))continue;
        uint32_t type=U32(archive+0x34),types=U32(archive+0xc),array=U32(archive+0x70);
        if(type==0xffffffffu || type>=16 || !pointer(types) || !pointer(array))continue;
        uint32_t n=U32(types+type*16);if(n>512)continue;
        for(unsigned j=0;j<n;j++) {
            uint32_t manager=U32(array+j*4);
            if(pointer(manager) && U32(manager+0x14)==textures && U32(manager+0x18)==table) {
                out[0]=U16(entry);out[1]=j;return 1;
            }
        }
    }
    return 0;
}
static uint32_t count_chunk(uint32_t resource,uint32_t offset) {
    uint32_t man=U32(resource+offset);if(!pointer(man))return 0;
    uint32_t chunk=U32(man);return pointer(chunk)?U32(chunk+8):0;
}
static int capture_model(uint32_t model,ModelPose *out) {
    if(!pointer(model) || !pointer(U32(model+0x9c)))return 0;
    uint32_t resource=U32(U32(model+0x9c));if(!pointer(resource))return 0;
    if(!identity(resource,&out->object_id,&out->cmb_index))return 0;
    out->limb_count=count_chunk(resource,0x24);out->material_count=count_chunk(resource,0x14);
    out->mesh_count=(uint32_t)((int (*)(uint32_t))0x21b694)(model);
    if(!out->limb_count || out->limb_count>MP_MAX_LIMBS || !out->mesh_count ||
       out->mesh_count>MP_MAX_MESHES || out->material_count>MP_MAX_POSE_MATERIALS)return 0;
    uint32_t skeleton=U32(model+0x90);if(!pointer(skeleton))return 0;
    uint32_t final=U32(skeleton+0x1c);if(!pointer(final))return 0;
    mr_copy_words(out->scale,(void *)(uintptr_t)(model+0xc),12);
    mr_copy_words(out->render_matrix,(void *)(uintptr_t)(model+0x18),48);
    mr_copy_words(out->limbs,(void *)(uintptr_t)final,out->limb_count*48);
    for(unsigned i=0;i<out->mesh_count;i++)if(((int (*)(uint32_t,uint32_t))0x20bd10)(model,i))out->mesh_visible[i/32]|=1u<<(i%32);
    uint32_t materials=U32(U32(model+0x9c)+4);if(out->material_count && !pointer(materials))return 0;
    for(unsigned i=0;i<out->material_count;i++) {
        uint32_t mat=materials+i*0x180;
        mr_copy_words(out->materials[i],(void *)(uintptr_t)mat,0x178);
        if(!bank_identity(U32(mat+0x178),U32(mat+0x17c),out->material_banks[i]))return 0;
    }
    return 1;
}
void mm_network_horse_capture(uint32_t model) {
    if(VS->busy || !NS->horse_model || model!=NS->horse_model || !horse_actor(NS->horse_actor))return;
    ModelPose *out=&NS->scratch;mm_clear_model(out);
    if(capture_model(model,out) && out->object_id==0x7d && out->cmb_index==0 && out->limb_count==25) {
        mm_copy_model(&NS->horse,out);NS->horse_frame=VS->frame;NS->horse_ready=1;
    }
}
/* Pure native root/skeleton calculation after Horse_Update. No draw, GPU,
 * animation-controller tick, actor update, sound or collision is replayed. */
void mm_network_horse_updated(uint32_t a,uint32_t context) {
    if(VS->busy || a!=NS->horse_actor || context!=VS->context || !horse_actor(a) ||
       !pointer(VS->player) || !(U32(VS->player+0x11db0)&0x800000u) || U32(VS->player+0x128)!=a ||
       !NS->horse_model || (U32(a+0xf38)&0x2000u))return;
    /* The native extra-yaw/cutscene branch is captured from its actual draw. */
    if(U32(a+0x2a4) || (U8(a+0xf3c)&1u))return;
    uint32_t model=NS->horse_model,skel=U32(model+0x90);
    if(!pointer(skel) || !pointer(U32(skel+0x1c)) || U32(U32(model)+12)!=0x5ebfccu ||
       U32(U32(skel)+8)!=0x5edc3cu)return;
    uint32_t saved[24];mr_copy_words(saved,(void *)(uintptr_t)(model+0x18),96);
    float xyz[3]={*(float *)(uintptr_t)(a+0x24),*(float *)(uintptr_t)(a+0x28),*(float *)(uintptr_t)(a+0x2c)};
    xyz[1]+=*(float *)(uintptr_t)(a+0xc8) * *(float *)(uintptr_t)(a+0x5c);
    ((void (*)(void *,void *,void *,void *))0x4fef60)((void *)(uintptr_t)(model+0x18),(void *)(uintptr_t)(a+0x58),(void *)(uintptr_t)(a+0xc0),xyz);
    ((void (*)(uint32_t))0x5ebfcc)(model);
    ((void (*)(uint32_t,uint32_t))0x5edc3c)(skel,model+0x48);
    mm_network_horse_capture(model);
    mr_copy_words((void *)(uintptr_t)(model+0x18),saved,96);
}
void mm_network_capture(uint32_t model,int primary) {
    PoseChannel *pose=&NS->captured;
    if(!primary) {
        if(pose->attachment_count>=MP_MAX_ATTACHMENTS)return;
        ModelPose *m=&pose->attachments[pose->attachment_count];
        mm_clear_model(m);if(capture_model(model,m))++pose->attachment_count;
        return;
    }
    ModelPose *m=&NS->scratch;mm_clear_model(m);if(!capture_model(model,m))return;
    if(model==VS->primary && VS->visibility_model==model &&
       VS->visibility_frame==VS->frame && VS->visibility_count==m->mesh_count &&
       (U32(VS->player+0x129bc)&2u))
        mr_copy_words(m->mesh_visible,VS->visibility_mask,16);
    pose->age=VS->form;pose->scene=VS->scene;pose->room=U8(VS->context+0xc260);
    pose->held_item=VS->captured_appearance.held_item;pose->shield=VS->captured_appearance.shield;pose->mask=VS->captured_appearance.mask;
    pose->limb_count=m->limb_count;pose->mesh_count=m->mesh_count;pose->material_count=m->material_count;
    pose->object_id=m->object_id;pose->cmb_index=m->cmb_index;
    mr_copy_words(pose->render_matrix,m->render_matrix,48);mr_copy_words(pose->root_matrix,m->render_matrix,48);mr_copy_words(pose->scale,m->scale,12);
    mr_copy_words(pose->position_bits,(void *)(uintptr_t)(VS->player+0x24),12);
    mr_copy_words(pose->mesh_visible,m->mesh_visible,16);mr_copy_words(pose->materials,m->materials,m->material_count*0x178);
    mr_copy_words(pose->material_banks,m->material_banks,m->material_count*8);
    for(unsigned i=0;i<m->limb_count;i++)mr_copy_words(pose->limbs[i],m->limbs[i],48);
    pose->root_valid=1;pose->valid=1;
}
static void publish(void) {
    /* Preserve gameplay values, never an inventory preview or empty capture. */
    if(paused_source())return;
    observe_horse();
    PoseChannel *pose=&NS->captured;
    pose->horse_valid=NS->horse_ready && VS->frame-NS->horse_frame<=2u;
    if(pose->horse_valid)mm_copy_model(&pose->horse,&NS->horse);
    uint32_t seq=(BUS->local_skeleton.seq&~1u)+2;
    pose->format=MP_POSE_FORMAT;pose->source_epoch=NS->epoch;pose->source_seq=seq;
    pose->heartbeat=BUS->mod_heartbeat;
    const uint32_t hash=pose->valid?material_hash(pose):0;
    if(pose->valid && mp_validate_pose(pose,pose->age,pose->limb_count,hash!=NS->checked_material_hash)!=MP_ARMATURE_APPLIED)
        pose->valid=0;
    NS->checked_material_hash=pose->valid?hash:0;
    BUS->local_skeleton.seq=seq-1;mr_config_fence();
    /* Only the header and the horse are read back from the bus. */
    pose->seq=seq-1;mm_copy_motion_pose((PoseChannel *)&BUS->local_skeleton,pose);
    mr_config_fence();BUS->local_skeleton.seq=seq;
    pose->seq=seq;
    RelayPacket packet={RELAY_BUFFER,sizeof(*pose)};
    MaterialSync sync={pose->valid?hash:0,0};
    sync.included=(uint32_t)mr_resend_due(&NS->sent_materials,sync.hash,MaterialRepeats,MaterialRefresh);
    if(relay_pose(&packet,pose,&sync,1))
        mr_transport_send(mm_transport,RELAY_MESSAGES,1,RELAY_BUFFER,sizeof(*pose)-packet.remaining);
    uint32_t meta=(BUS->pose_seq&~1u)+2;BUS->pose_seq=meta-1;mr_config_fence();
    NS->published_primary=pose->valid?VS->primary:0;
    BUS->player_guest=VS->player;BUS->context_guest=VS->context;
    for(unsigned i=0;i<3;i++)BUS->position_bits[i]=pose->position_bits[i];
    mr_config_fence();BUS->pose_seq=meta;
    mm_relay_publish_pose_status(pose->valid,pose->valid?(int)pose->scene:-1);
}
static uint32_t archive_for(uint32_t object) {
    uint32_t context=(uint32_t)(uintptr_t)NS->objects,entry=0;
    for(unsigned i=0;i<NS->objects[0];i++)if(U16(context+4+i*0xac)==object){entry=context+4+i*0xac;break;}
    if(!entry) {
        if(NS->objects[0]>=MAX_OBJECTS)return 0;
        /* Empty/non-ROM path entries are never passed to the native loader. */
        if(U8(0x6927e4+object*0x34)!='r')return 0;
        int slot=((int (*)(uint32_t,uint32_t))0x4c01cc)(context,object);
        if(slot<0 || slot>=(int)MAX_OBJECTS)return 0;
        entry=context+4+(uint32_t)slot*0xac;
    }
    if(U16(entry)!=object || !pointer(U32(entry+4)) || !U32(entry+8))return 0;
    return entry+0x10;
}
static uint32_t resource(uint32_t object,uint32_t index) {
    uint32_t archive=archive_for(object);
    return archive?((uint32_t (*)(uint32_t,uint32_t,uint32_t))0x1f5c00)(archive,index,1):0;
}
static uint32_t bank_manager(const uint32_t bank[2]) {
    if(!bank[0])return 0;
    uint32_t archive=archive_for(bank[0]);
    return archive?((uint32_t (*)(uint32_t,uint32_t))0x1f28ac)(archive,bank[1]):0;
}
typedef const uint32_t Materials[MP_MATERIAL_WORDS];
typedef const uint32_t MaterialBanks[2];
static int material_resource_valid(const ModelPose *m,Materials *materials,MaterialBanks *banks,uint32_t res) {
    /* Count from the immutable CMB TEX chunk. CMB header tex offset at +0x30. */
    uint32_t cmb=U32(res+4);if(!pointer(cmb))return 0;
    uint32_t texoff=U32(cmb+0x30);uint32_t textures=0;
    if(texoff && texoff<0x1000000u)textures=U32(cmb+texoff+8);
    if(textures>4096)return 0;
    for(unsigned i=0;i<m->material_count;i++) {
        const uint32_t *mat=materials[i];if(!mp_material_valid(mat))return 0;
        uint32_t animated_textures=0;
        if(banks[i][0]) {
            uint32_t manager=bank_manager(banks[i]);if(!pointer(manager))return 0;
            /* CMAB texture count is verified from its loaded native manager. */
            animated_textures=U32(manager+0x14);
            if(animated_textures>4096 || !pointer(U32(manager+0x18)))return 0;
        }
        for(unsigned j=0;j<mat[0x12c/4];j++) {
            int16_t id=(int16_t)mat[(0x130+j*0x18)/4];
            /* Native 5E2DD0 sets bit (unit*4+3); 5E9B0C switches only
             * those units to CMAB. Goron uses CMAB unit0 and CMB unit1
             * within one material, so presence of a bank is not a switch. */
            uint32_t count=(mat[0]&(1u<<(j*4+3)))?animated_textures:textures;
            if(id>=0 && (uint32_t)id>=count)return 0;
        }
    }
    return 1;
}
/* The materials come apart from the model: a remote's primary model takes
 * them straight from its received pose instead of a copy. */
static void draw_model(unsigned peer,unsigned index,const ModelPose *pose,Materials *materials,MaterialBanks *banks,
                       uint32_t environment) {
    RemoteModel *slot=&NS->models[peer][index];
    if(slot->model && (slot->object!=pose->object_id || slot->index!=pose->cmb_index || slot->environment!=environment))retire(slot);
    if(!slot->model) {
        uint32_t res=resource(pose->object_id,pose->cmb_index);if(!pointer(res))return;
        if(count_chunk(res,0x24)!=pose->limb_count || count_chunk(res,0x14)!=pose->material_count || !material_resource_valid(pose,materials,banks,res))return;
        ++VS->busy;uint32_t builder=((uint32_t (*)(void))0x1f1bf8)();
        slot->model=((uint32_t (*)(uint32_t,uint32_t,uint32_t))0x1fd904)(builder,res,environment);--VS->busy;
        if(!pointer(slot->model)){slot->model=0;return;}
        slot->object=pose->object_id;slot->index=pose->cmb_index;slot->environment=environment;
    }
    uint32_t model=slot->model,res=U32(U32(model+0x9c));
    if((uint32_t)((int (*)(uint32_t))0x21b694)(model)!=pose->mesh_count ||
       count_chunk(res,0x24)!=pose->limb_count || count_chunk(res,0x14)!=pose->material_count || !material_resource_valid(pose,materials,banks,res))return;
    mr_copy_words((void *)(uintptr_t)(model+0xc),pose->scale,12);mr_copy_words((void *)(uintptr_t)(model+0x18),pose->render_matrix,48);
    uint32_t native=U32(U32(model+0x9c)+4);
    for(unsigned i=0;i<pose->material_count;i++) {
        uint32_t mat=native+i*0x180,manager=bank_manager(banks[i]);
        mr_copy_words((void *)(uintptr_t)mat,materials[i],0x178);
        U32(mat+0x178)=manager?U32(manager+0x14):0;
        U32(mat+0x17c)=manager?U32(manager+0x18):0;
    }
    U8(model+0xd0)=1;
    uint32_t cmab=U32(model+0x98);U32(model+0x98)=0;
    NS->drawing=pose;NS->drawing_model=model;++VS->busy;
    ((void (*)(uint32_t,uint32_t))0x20aaa8)(model,0);
    --VS->busy;NS->drawing=0;NS->drawing_model=0;U32(model+0x98)=cmab;
    ++bus(peer)->model_count;
}
int mm_network_skeleton(uint32_t model) {
    if(NS->drawing_model!=model || !NS->drawing)return 0;
    const ModelPose *pose=NS->drawing;uint32_t skel=U32(model+0x90);
    if(!pointer(skel) || !pointer(U32(skel+0x1c)))return 1;
    mr_copy_words((void *)(uintptr_t)U32(skel+0x1c),pose->limbs,pose->limb_count*48);
    for(unsigned i=0;i<pose->mesh_count;i++)
        ((void (*)(uint32_t,uint32_t))((pose->mesh_visible[i/32]>>(i%32)&1u)?0x21ac14:0x21ac24))(model,i);
    return 1;
}
static void primary_model(const PoseChannel *pose,ModelPose *out) {
    mm_clear_model(out);out->object_id=pose->object_id;out->cmb_index=pose->cmb_index;
    out->limb_count=pose->limb_count;out->mesh_count=pose->mesh_count;out->material_count=pose->material_count;
    mr_copy_words(out->scale,pose->scale,12);mr_copy_words(out->render_matrix,pose->render_matrix,48);
    mr_copy_words(out->mesh_visible,pose->mesh_visible,16);
    for(unsigned i=0;i<pose->limb_count;i++)mr_copy_words(out->limbs[i],pose->limbs[i],48);
}
static void draw_attached(unsigned peer,unsigned index,const ModelPose *model,uint32_t environment) {
    draw_model(peer,index,model,model->materials,model->material_banks,environment);
}
void mm_network_end(void) {
    publish();
    uint32_t mesh=pointer(VS->primary)?U32(VS->primary+0xa0):0;
    uint32_t environment=pointer(mesh)?U32(mesh+0x10):0;
    /* Network mailboxes count their own sequences and peer ids. */
    if(NS->relay_mode!=mm_transport->mode) {
        NS->relay_mode=mm_transport->mode;
        for(unsigned peer=0;peer<MR_BUS_PEERS;peer++) {
            NS->relay_seq[peer]=NS->relay_peer[peer]=0;NS->cached[peer].valid=0;PLAYBACK[peer].clock.initialized=0;
        }
    }
    for(unsigned peer=0;peer<MR_BUS_PEERS;peer++) {
        volatile SharedMemoryBus *b=bus(peer);PoseChannel *pose=&NS->cached[peer];
        receive_relay_pose(peer,pose);
        mm_relay_name_for_pose(peer,NS->relay_peer[peer],pose->source_epoch);
        if(!NS->relay_peer[peer] || !NS->captured.valid || !pointer(environment)){retire_peer(peer);continue;}
        if(!mp_remote_present(pose,VS->scene,BUS->mod_heartbeat) || pose->room!=NS->captured.room ||
           mp_validate_pose(pose,pose->age,pose->limb_count,0)!=MP_ARMATURE_APPLIED){retire_peer(peer);continue;}
        const PoseChannel *render=mp_play_pose(&PLAYBACK[peer],pose,&NS->candidate,BUS->mod_heartbeat);
        /* The played pose carries no materials of its own (mp_play_pose). */
        b->model_count=0;primary_model(render,&NS->scratch);
        draw_model(peer,0,&NS->scratch,pose->materials,pose->material_banks,environment);
        for(unsigned j=0;j<render->attachment_count;j++)draw_attached(peer,j+1,&render->attachments[j],environment);
        for(unsigned j=1+render->attachment_count;j<1u+MP_MAX_ATTACHMENTS;j++)retire(&NS->models[peer][j]);
        if(render->horse_valid)draw_attached(peer,1u+MP_MAX_ATTACHMENTS,&render->horse,environment);
        else retire(&NS->models[peer][1u+MP_MAX_ATTACHMENTS]);
        if(b->model_count)mm_nameplates_draw(peer,VS->player,VS->context,environment,render);
    }
}
