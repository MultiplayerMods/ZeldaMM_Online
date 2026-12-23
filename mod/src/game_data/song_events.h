#ifndef MP_SONG_EVENTS_H
#define MP_SONG_EVENTS_H
#include <stdint.h>
#include "song_catalog.h"
#define MP_SONG_REWIND 1u
#define MP_SONG_SPEED 2u
#define MP_SONG_DOUBLE_TIME 3u
#define MP_SONG_SOARING 4u
#define MP_SONG_ACTOR 5u
#define MP_SONG_AMBIENT 6u
#define MP_SONG_CAPACITY 16u
/* Stable values only. No native address ever crosses the bus or network. */
typedef struct {
 uint32_t kind,song,scene,room,form,action,day,time;
 uint32_t target_id,target_params,target_home[3],target_variant,target_flag;
} SongEvent;
typedef struct {
 uint32_t peer_lo,peer_hi,sequence;
 SongEvent event;
} ReceivedSongEvent;
typedef struct {
 uint32_t enabled,origin_lo,origin_hi;
 uint32_t outgoing_write,outgoing_read,incoming_write,incoming_read;
 SongEvent outgoing[MP_SONG_CAPACITY];
 ReceivedSongEvent incoming[MP_SONG_CAPACITY];
 uint32_t cycle_seq,cycle[3],applied,ignored,overflow,last_kind,last_result;
 uint32_t selection; /* Hub-owned song mask, also checked before native replay */
} SongEventBus;
static inline int mp_song_valid(const SongEvent *e) {
 /* Reject concert prompts from older peers as well as local capture. */
 if(e->kind==MP_SONG_AMBIENT && e->scene==0x15 && e->action>=0x3f && e->action<=0x46)return 0;
 if(e->scene>65535 || e->room>255 || e->form>4 || e->day<1 || e->day>3)return 0;
 switch(e->kind) {
 case MP_SONG_REWIND:return e->song==6;
 case MP_SONG_SPEED:return e->song==12 && (e->time==0 || e->time==0xffffffffu);
 case MP_SONG_DOUBLE_TIME:return e->song==13 && e->time<=65535 && e->action<=1;
 case MP_SONG_SOARING:return e->song==9 && e->action>=0x1c && e->action<=0x26;
 case MP_SONG_ACTOR:
  if(e->target_params>65535)return 0;
  for(unsigned i=0;i<3;i++)if((e->target_home[i]&0x7f800000u)==0x7f800000u)return 0;
  if(e->target_id==0xa1 && e->action==1 && e->song<=10 && e->target_variant<=65535 && e->target_flag<=255)return 1;
  if(e->target_id==0x8e && e->action==2 && (e->song==10 || e->song==11))return 1;
  return e->target_id==0x140 && e->action==3 && e->song==4;
 case MP_SONG_AMBIENT:return e->song<=11 && e->song!=6 && e->song!=9;
 default:return 0;
 }
}
#endif
