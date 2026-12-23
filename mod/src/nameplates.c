/* Private MM3D meshes. Never modify a shared game CMB or install a custom pose provider. */
#include <zelda3ds/nameplates.h>
#include "nameplates.h"
#include "visual.h"
#include "game_data/nameplates.h"
#include <modrelay/matrix_blend.h>
#include "nameplate_template.h"
#define U32(a) (*(uint32_t *)(uintptr_t)(a))
#define U8(a) (*(uint8_t *)(uintptr_t)(a))
#define SH ((volatile mr_nameplate_bus *)MP_NAMES_ADDRESS)
#define VS ((MMVisualState *)MM_STATE_ADDRESS)
#define RAW_CAPACITY (sizeof(nameplate_template)+MR_NAME_VERTICES*12u+MR_NAME_INDICES*2u+4u)
typedef struct {
    uint32_t cm[0x4c/4];
    uint32_t raw,resource_ready,model,player,context,environment,form;
    MpNameplateFrames in;
} NameState;
static NameState *state(unsigned slot){return (NameState *)(0xbb0000u+slot*0x1000u);}
_Static_assert(sizeof(NameState)<=0x1000,"Nameplate state overflow");
_Static_assert(MP_NAMES_ADDRESS+sizeof(mr_nameplate_bus)<=0xbe0000,"Nameplate bus overflow");
static uint32_t allocate(unsigned n){
    uint32_t heap=((uint32_t(*)(void))0x1ccfbc)();
    return ((uint32_t(*)(uint32_t,unsigned))U32(U32(heap)+8))(heap,n);
}
void mm_nameplates_remove(unsigned slot){
    if(slot>=MR_BUS_PEERS)return;
    NameState *s=state(slot);
    if(s->model){mm_release_remote_model(s->model);s->model=0;}
    s->player=0;s->context=0;s->environment=0;
}
void mm_nameplates_init(void){
    for(unsigned slot=0;slot<MR_BUS_PEERS;slot++)mr_zero_words(state(slot),sizeof(NameState));
    mp_nameplates_init(SH);
}
static int resource(unsigned slot){
    NameState *s=state(slot);mr_nameplate_frame *f=mp_nameplate_frame(&s->in);
    if(s->resource_ready && s->in.built_hash==s->in.content_hash)return 1;
    mm_nameplates_remove(slot);
    if(!s->raw){s->raw=allocate(RAW_CAPACITY);if(!s->raw)return 0;}
    if(s->resource_ready){((void(*)(void*))0x17d9d4)(s->cm);s->resource_ready=0;}
    uint8_t *raw=(uint8_t *)(uintptr_t)s->raw;
    mr_copy_words(raw,nameplate_template,sizeof(nameplate_template));
    MpNameplateMesh mesh=mp_nameplate_write_mesh(raw,sizeof(nameplate_template),f);
    unsigned vb=mesh.vertex_bytes,ib=mesh.index_bytes,index_offset=mesh.index_offset,total=mesh.total;
    float half=(float)f->width*0.5f;
    *(float *)(raw+0x9c)=-half;*(float *)(raw+0xa0)=0;*(float *)(raw+0xa4)=-1;
    *(float *)(raw+0xa8)=half;*(float *)(raw+0xac)=32;*(float *)(raw+0xb0)=1;
    U32(raw+4)=total;U32(raw+0x20)=(ib+3u)/4u*2u;U32(raw+0x40)=index_offset;
    U32(raw+0x418)=0x54+vb;U32(raw+0x41c)=f->vertex_count;U32(raw+0x420)=vb;
    for(unsigned i=1;i<9;i++){U32(raw+0x420+i*8)=0;U32(raw+0x424+i*8)=0x54+vb;}
    *(uint16_t *)(raw+0x400)=(uint16_t)f->index_count;
    ((void(*)(void*))0x140678)(s->cm);
    ((void(*)(void*,void*))0x5e1994)(s->cm,raw);
    s->resource_ready=1;s->in.built_hash=s->in.content_hash;return 1;
}
static float height(const PoseChannel *pose){
    /* Form is the REMOTE form. Alternate Goron/Deku CMBs use smaller silhouettes. */
    switch(pose->age){
    case 0 /* Fierce Deity */:return 95.0f;
    case 1 /* Goron */:return pose->limb_count==2?40.0f:80.0f;
    case 2 /* Zora */:return 75.0f;
    case 3 /* Deku */:return pose->limb_count==4?25.0f:45.0f;
    default:return 50.0f;
    }
}
void mm_nameplates_draw(unsigned slot,uint32_t player,uint32_t context,uint32_t environment,const PoseChannel *pose){
    if(slot>=MR_BUS_PEERS || SH->magic!=MR_NAMES_MAGIC || SH->version!=MR_NAMES_VERSION)return;
    NameState *s=state(slot);unsigned percent=mp_nameplate_scale(SH);
    if(!percent){mm_nameplates_remove(slot);return;}
    if(!mp_nameplate_receive(SH,slot,&s->in,allocate))return;
    if(!mp_nameplate_current(&s->in,pose->source_epoch)){mm_nameplates_remove(slot);return;}
    if(s->model && (s->player!=player || s->context!=context || s->environment!=environment || s->form!=pose->age))mm_nameplates_remove(slot);
    ++VS->busy;
    if(!resource(slot)){--VS->busy;return;}
    if(!s->model){
        uint32_t builder=((uint32_t(*)(void))0x1f1bf8)();
        s->model=((uint32_t(*)(uint32_t,void*,uint32_t))0x1fd904)(builder,s->cm,environment);
        if(!s->model){--VS->busy;return;}
        ((void(*)(uint32_t,int))0x21ac14)(s->model,0);
        s->player=player;s->context=context;s->environment=environment;s->form=pose->age;
    }
    float dx=*(float *)(context+0x464)-*(float *)(context+0x458),dz=*(float *)(context+0x46c)-*(float *)(context+0x460);
    float length=dx*dx+dz*dz;
    if(length<0.000001f){--VS->busy;return;}
    length=mr_inverse_sqrt(length);dx*=length;dz*=length;
    float scale=(float)percent*0.006f;
    float *m=(float *)(s->model+0x18);const float *pos=(const float *)pose->position_bits;
    m[0]=dz*scale;m[1]=0;m[2]=dx*scale;m[3]=pos[0];
    m[4]=0;m[5]=scale;m[6]=0;m[7]=pos[1]+height(pose);
    m[8]=-dx*scale;m[9]=0;m[10]=dz*scale;m[11]=pos[2];
    *(float *)(s->model+0xc)=*(float *)(s->model+0x10)=*(float *)(s->model+0x14)=1;
    U8(s->model+0xd0)=1;
    ((void(*)(uint32_t,int))0x20aaa8)(s->model,0);
    --VS->busy;
}
