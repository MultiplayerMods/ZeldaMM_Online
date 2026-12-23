/* MM EUR0 committed ocarina effects, game-thread only. Network queues never
 * copy pointers or confirmation UI. Actor callbacks are a strict whitelist. */
#include <modrelay/words.h>
#include <modrelay/config.h>
#include "song_sync.h"
#include "time_sync.h"
#include "game_data/protocol.h"
#define U32(a) (*(volatile uint32_t *)(uintptr_t)(a))
#define U16(a) (*(volatile uint16_t *)(uintptr_t)(a))
#define U8(a) (*(volatile uint8_t *)(uintptr_t)(a))
#define BUS ((volatile SharedMemoryBus *)(uintptr_t)MP_GUEST_ADDRESS)
#define SB (&BUS->songs)
typedef struct {
 uint32_t replaying,window_mode,choice_mode,choice_day,choice_time;
 uint32_t actor_valid,actor_before,actor_ptr,active_effect,active_mode,effect_context,rewind_parent;
 SongEvent actor_event;
} MMSongState;
#define SS ((MMSongState *)(uintptr_t)0x007fe000u)
static int pointer(uint32_t p){return p>=0x100000u && p<0x40000000u && !(p&3u);}
/* Milk Bar's four Wind Fish parts use a scripted demonstration/prompt,
 * not ordinary free-play song effects. EUR0 context+8368 is 0x3f..0x46
 * (Zora prompt 0x45 observed in-game). Never replay another player's
 * effect into this state machine, including effects queued beforehand. */
static int milk_bar_concert(uint32_t ctx) {
 if(!pointer(ctx) || U16(ctx+0x148)!=0x15)return 0;
 uint32_t action=U16(ctx+0x8368),song=U16(ctx+0x836a);
 return (action>=0x3f && action<=0x46) || (song>=15 && song<=18);
}
/* The native "has the ocarina" test (1E10C0): the Ocarina of Time's slot
 * (item slot table 626CDC, item 0) in the inventory (775354) holds it. Without
 * it, the native song effects read an ocarina that is not there and crash. */
static int has_ocarina(void){return U8(0x775354u+U8(0x626cdcu))==0;}
static void set_cycle(const uint32_t token[3]) {
 uint32_t seq=(SB->cycle_seq&~1u)+2;SB->cycle_seq=seq-1;mr_config_fence();
 for(unsigned i=0;i<3;i++)SB->cycle[i]=token[i];
 mr_config_fence();SB->cycle_seq=seq;
}
static uint32_t cycle_hash(void) {
 uint32_t hash=2166136261u;for(unsigned i=0;i<3;i++)hash=(hash^SB->cycle[i])*16777619u;
 return hash?hash:1;
}
void mm_song_init(void){mr_zero_words(SS,sizeof(*SS));SB->selection=MP_SONG_DEFAULT;}
static int base_event(SongEvent *e,uint32_t ctx,uint32_t kind,uint32_t song) {
 if(SS->replaying || SB->enabled!=1 || !mp_song_selected(SB->selection,song) || !pointer(ctx) || U32(0x690a1c)!=ctx || milk_bar_concert(ctx))return 0;
 uint32_t p=U32(ctx+0x20dc);if(!pointer(p))return 0;
 mr_zero_words(e,sizeof(*e));e->kind=kind;e->song=song;e->scene=U16(ctx+0x148);e->room=U8(ctx+0xc260);
 e->form=U8(p+0x1ff);e->action=U16(ctx+0x8368);e->day=U32(0x7751ec);e->time=U16(0x7751f8);
 return e->day>=1 && e->day<=3 && e->form<=4;
}
static void emit(SongEvent *e) {
 if(!mp_song_valid(e) || !mp_song_selected(SB->selection,e->song))return;
 uint32_t write=SB->outgoing_write;
 if(write-SB->outgoing_read>=MP_SONG_CAPACITY){SB->overflow++;return;}
 if(e->kind==MP_SONG_REWIND) {
  e->action=cycle_hash();e->target_home[0]=SB->origin_lo;e->target_home[1]=SB->origin_hi;e->target_home[2]=write+1;
  SS->rewind_parent=e->action;
  set_cycle(e->target_home);
  mm_time_reset();
 }
 mr_copy_words((void *)&SB->outgoing[write%MP_SONG_CAPACITY],e,sizeof(*e));mr_config_fence();SB->outgoing_write=write+1;
}
void mm_song_choice_before(uint32_t w) {
 if(!pointer(w) || SS->replaying)return;
 uint32_t ctx=U32(w+0x444);SS->choice_mode=pointer(ctx)?U16(ctx+0x8366):0;
 SS->choice_day=U32(0x7751ec);SS->choice_time=U16(0x7751f8);
}
void mm_song_choice_after(uint32_t w) {
 if(!pointer(w) || SS->replaying)return;
 uint32_t ctx=U32(w+0x444);if(!pointer(ctx))return;
 SongEvent e;
 if(SS->choice_mode==0x12 && U32(w+0x3dc)==0xe && base_event(&e,ctx,MP_SONG_REWIND,6)) {
  e.day=SS->choice_day;e.time=SS->choice_time;emit(&e);
 } else if(SS->choice_mode==0x13 && (U16(ctx+0x8366)==0x18 || U16(ctx+0x8366)==0x19) &&
           base_event(&e,ctx,MP_SONG_SPEED,12)) {e.time=U32(0x7751e8);emit(&e);}
}
void mm_song_spawned(uint32_t actor,uint32_t ctx) {
 if(!pointer(actor) || SS->replaying)return;
 uint32_t id=U16(actor),mode=U16(actor+0x1c);SongEvent e;
 if(id==0x122 && mode==0x1a && base_event(&e,ctx,MP_SONG_DOUBLE_TIME,13)) {e.time=U16(0x7892ca);e.action=U8(0x778897);emit(&e);}
 else if(id==0x15f && mode>=0x1c && mode<=0x26 && base_event(&e,ctx,MP_SONG_SOARING,9)) {e.action=mode;emit(&e);}
}
void mm_song_actor_before(uint32_t actor,uint32_t ctx,uint32_t handler) {
 SS->actor_valid=0;
 if(!pointer(actor) || !pointer(ctx) || U16(ctx+0x8366)!=3 ||
    !base_event(&SS->actor_event,ctx,MP_SONG_ACTOR,U16(ctx+0x836a)))return;
 SongEvent *e=&SS->actor_event;e->action=handler;e->target_id=U16(actor);e->target_params=U16(actor+0x1c);
 for(unsigned i=0;i<3;i++)e->target_home[i]=U32(actor+8+i*4);
 if(e->target_id==0xa1) {
  e->target_variant=U8(actor+0x255)|(U8(actor+3)<<8);e->target_flag=U8(actor+0x256);
  if(e->song==7 || e->song==8 || e->song==10) {
   SS->actor_before=((uint32_t (*)(uint32_t,uint32_t))0x176bc4)(ctx,e->target_flag);
   if(SS->actor_before)return;
  } else {
   static const uint8_t forms[3]={3,1,2};
   if(e->song>2 || e->target_params!=1 || e->form!=forms[e->song])return;
   SS->actor_before=U8(actor+0x254);
  }
 } else {e->target_variant=U8(actor+3)<<8;SS->actor_before=U32(actor+(handler==3?0x1f8:0x250));}
 SS->actor_ptr=actor;SS->actor_valid=mp_song_valid(e);
}
void mm_song_actor_after(uint32_t actor,uint32_t ctx) {
 if(!SS->actor_valid || SS->actor_ptr!=actor || SS->replaying)return;
 SS->actor_valid=0;SongEvent *e=&SS->actor_event;uint32_t changed;
 if(e->target_id==0xa1 && e->song>=7)changed=((uint32_t (*)(uint32_t,uint32_t))0x176bc4)(ctx,e->target_flag)!=0;
 else if(e->target_id==0xa1)changed=U8(actor+0x254)!=SS->actor_before;
 else changed=U32(actor+(e->action==3?0x1f8:0x250))!=SS->actor_before;
 if(changed)emit(e);
}
static uint32_t find_actor(uint32_t ctx,const SongEvent *e) {
 for(unsigned cat=0;cat<12;cat++) {
  uint32_t list=ctx+0x20c0+cat*12,count=U32(list),p=U32(list+4);
  if(count>256)continue;
  for(unsigned i=0;i<count && pointer(p);i++,p=U32(p+0x134)) {
   if(U16(p)!=e->target_id || U8(p+3)!=((e->target_variant>>8)&255u) || U16(p+0x1c)!=e->target_params)continue;
   unsigned j;for(j=0;j<3;j++)if(U32(p+8+j*4)!=e->target_home[j])break;
   if(j!=3)continue;
   if(e->target_id==0xa1 && (U8(p+0x255)!=(e->target_variant&255u) || U8(p+0x256)!=e->target_flag))continue;
   return p;
  }
 }
 return 0;
}
typedef uint32_t (__attribute__((pcs("aapcs-vfp"))) *SpawnActor)(uint32_t,uint32_t,int,float,float,float,int,int,int,int,int);
static uint32_t spawn_effect(uint32_t ctx,uint32_t id,uint32_t mode) {
 uint32_t p=U32(ctx+0x20dc);float *xyz=(float *)(uintptr_t)(p+0x24);
 U16(ctx+0x865a)=0;((void (*)(int))0x20ea14)((int16_t)U16(ctx+0xc460));U32(p+4)&=~0x20000000u;
 uint32_t actor=((SpawnActor)0x22074c)(ctx+0x20b0,ctx,(int)id,xyz[0],xyz[1],xyz[2],0,0,0,(int)mode,1);
 if(!pointer(actor))return 0;
 U32(p+0x11db0)&=~0x20000000u;U8(p+0x92c)=0;
 ((void (*)(uint32_t,uint32_t,uint32_t))0x22b728)(ctx,0,0x13);
 U32(p+0x11db0)|=0x30000000u;
 SS->active_effect=actor;SS->active_mode=mode;SS->effect_context=ctx;return actor;
}
static int replay(uint32_t ctx,uint32_t window,const SongEvent *e) {
 if(milk_bar_concert(ctx))return 2;
 if(!mp_song_valid(e) || !mp_song_selected(SB->selection,e->song) || !has_ocarina())return 2;
 if((e->kind==MP_SONG_ACTOR || e->kind==MP_SONG_AMBIENT) &&
    (U16(ctx+0x148)!=e->scene || U8(ctx+0xc260)!=e->room))return 2;
 if(e->kind==MP_SONG_REWIND && SS->rewind_parent==e->action &&
    (SB->cycle[0]|SB->cycle[1]|SB->cycle[2])) {
  /* Two confirmations from the same parent cycle mean one rewind. */
  for(unsigned i=0;i<3;i++) {
   if(SB->cycle[i]>e->target_home[i])break;
   if(SB->cycle[i]<e->target_home[i]){set_cycle(e->target_home);break;}
  }
  return 1;
 }
 if(!mm_time_gameplay(ctx) || U32(window+0x3f4) || SS->active_effect)return 0;
 if((e->kind==MP_SONG_SPEED || e->kind==MP_SONG_DOUBLE_TIME || e->kind==MP_SONG_SOARING) &&
    (int16_t)U16(ctx+0xc470)<0)return 0;
 SS->replaying=1;int result=1;
 if(e->kind==MP_SONG_REWIND) {
  uint32_t pressed=U32(ctx+0x34),choice=U32(window+0x430),state=U32(window+0x3dc);
  U32(ctx+0x34)=1;U32(window+0x430)=0;U16(ctx+0x8366)=0x12;
  ((void (*)(uint32_t,uint32_t))0x60415c)(window,1);
  U32(ctx+0x34)=pressed;U32(window+0x430)=choice;
  const int confirmed=U32(window+0x3dc)==0xe;
  /* No message is open here (window+0x3f4): state 0xe would make the window's
   * update (606A90) close a message that never opened and write to its
   * absent choice object (window+0x364), a crash on hardware. Its one other
   * job, the Player action 0x16, is set below. */
  U32(window+0x3dc)=state;
  if(!confirmed)result=2;
  else {
   set_cycle(e->target_home);
   SS->rewind_parent=e->action;mm_time_reset();
   /* Native PlayerActionOcarina post-confirmation transition (1E224C).
    * The confirmed handler above already executed native save/cycle prep. */
   U16(ctx+0x8366)=0x16;
   U16(ctx+0xc52e)=U16(0x7752fe)==1?0x1c10:0x1c00;
   if(U16(ctx+0x148)==0x35 && U32(0x7751ec)==1 && U8(ctx+0x10ef4)==3){U8(ctx+0xc534)=0x14;U8(ctx+0xc535)=0;}
   U16(0x778876)=0xfff7;U8(ctx+0xc529)=0x14;
  }
 } else if(e->kind==MP_SONG_SPEED || e->kind==MP_SONG_DOUBLE_TIME || e->kind==MP_SONG_SOARING) {
  uint32_t mode=e->kind==MP_SONG_SPEED?(e->time?0x19:0x18):e->kind==MP_SONG_DOUBLE_TIME?0x1a:e->action;
  U16(ctx+0x8364)=(uint16_t)e->song;U16(ctx+0x836a)=(uint16_t)e->song;U16(ctx+0x8366)=(uint16_t)mode;
  if(e->kind==MP_SONG_SPEED)U32(0x7751e8)=e->time;
  if(e->kind==MP_SONG_DOUBLE_TIME) {
   /* Song of Double Time stays inside the source day; do not set the day. */
   if(U32(0x7751ec)!=e->day)result=2;
   else {U16(0x77887a)=U16(0x7751f8);U16(0x7892ca)=(uint16_t)e->time;U8(0x778897)=(uint8_t)e->action;U8(0x77871b)=0;}
  }
  if(result==1 && !spawn_effect(ctx,e->kind==MP_SONG_SOARING?0x15f:0x122,mode))result=2;
  if(result==2)U16(ctx+0x8366)=4;
 } else if(e->kind==MP_SONG_ACTOR) {
  uint32_t actor=find_actor(ctx,e);
  if(!actor)result=2;
  else {
   /* A committed scene trigger must never restart an advanced native action. */
   uint32_t action=U32(actor+(e->action==3?0x1f8:0x250));
   if(e->action==2 && action!=0x2ac3e8){SS->replaying=0;return 2;}
   if(e->action==3 && action!=0x2ac444){SS->replaying=0;return 2;}
   if(e->action==1) {
    if(e->song<=2 && U8(actor+0x254)==e->song+1){SS->replaying=0;return 2;}
    if(action!=0x56b3cc && action!=0x2a79b8){SS->replaying=0;return 0;}
   }
   uint16_t old_mode=U16(ctx+0x8366),old_song=U16(ctx+0x836a);uint8_t old_form=U8(0x7751fe);
   U16(ctx+0x8366)=3;U16(ctx+0x836a)=(uint16_t)e->song;U8(0x7751fe)=(uint8_t)e->form;
   uint32_t fn=e->action==1?0x2a79b8:e->action==2?0x2ac3e8:0x2ac444;
   ((void (*)(uint32_t,uint32_t))fn)(actor,ctx);
   U8(0x7751fe)=old_form;U16(ctx+0x8366)=old_mode;U16(ctx+0x836a)=old_song;
  }
 } else if(e->kind==MP_SONG_AMBIENT) {
  uint16_t old_song=U16(ctx+0x8364),old_action=U16(ctx+0x8368);
  U16(ctx+0x8364)=(uint16_t)e->song;U16(ctx+0x8368)=(uint16_t)e->action;
  ((void (*)(uint32_t))0x3b7b84)(ctx);
  U16(ctx+0x8364)=old_song;U16(ctx+0x8368)=old_action;
 }
 SS->replaying=0;return result;
}
void mm_song_window_before(uint32_t window) {
 if(!pointer(window))return;
 uint32_t ctx=U32(window+0x444);if(!pointer(ctx) || U32(0x690a1c)!=ctx)return;
 if(SS->active_effect && SS->effect_context!=ctx)SS->active_effect=SS->active_mode=0;
 if(SB->enabled!=1 || milk_bar_concert(ctx)){
  /* Discard rather than defer: an effect received during the concert must
   * not start immediately after its final note or reward dialogue. */
  SB->incoming_read=SB->incoming_write;SS->window_mode=U16(ctx+0x8366);return;
 }
 uint32_t read=SB->incoming_read,write=SB->incoming_write;mr_config_fence();
 if(write-read<=MP_SONG_CAPACITY && read!=write) {
  ReceivedSongEvent entry;mr_copy_words(&entry,(const void *)&SB->incoming[read%MP_SONG_CAPACITY],sizeof(entry));mr_config_fence();
  int result=replay(ctx,window,&entry.event);
  if(result){SB->last_kind=entry.event.kind;SB->last_result=(uint32_t)result;if(result==1)SB->applied++;else SB->ignored++;mr_config_fence();SB->incoming_read=read+1;}
 }
 SS->window_mode=U16(ctx+0x8366);
}
void mm_song_window_after(uint32_t window) {
 if(!pointer(window))return;
 uint32_t ctx=U32(window+0x444);SongEvent e;
 if(pointer(ctx) && SS->window_mode!=3 && U16(ctx+0x8366)==3 && U16(ctx+0x836a)<=11 &&
    U16(ctx+0x836a)!=6 && U16(ctx+0x836a)!=9 && base_event(&e,ctx,MP_SONG_AMBIENT,U16(ctx+0x836a)))emit(&e);
}
void mm_song_effect_ended(uint32_t actor,uint32_t ctx) {
 if(SS->active_effect!=actor)return;
 if(SS->active_mode==0x1a && pointer(ctx) && U32(0x690a1c)==ctx && U16(ctx+0x8366)==0x1a)U16(ctx+0x8366)=4;
 SS->active_effect=SS->active_mode=0;
}
