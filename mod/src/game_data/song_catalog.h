#ifndef MP_SONG_CATALOG_H
#define MP_SONG_CATALOG_H
#include <stdint.h>
/* Only implemented, normally playable MM songs. Slots 5/11 are legacy songs. */
#define MP_SONG_COUNT 12u
#define MP_SONG_ALL (((1u<<14)-1u)&~((1u<<5)|(1u<<11)))
#define MP_SONG_DEFAULT (MP_SONG_ALL & ~((1u<<7)|(1u<<8)))
static inline int mp_song_selection_valid(uint32_t mask){return !(mask&~MP_SONG_ALL);}
static inline int mp_song_selected(uint32_t mask,uint32_t song){
 return mp_song_selection_valid(mask)&&song<14&&(mask&(1u<<song))!=0;
}
#ifdef __cplusplus
struct SongChoice {uint32_t id;const char*key;const char*name;};
static constexpr SongChoice mp_song_catalog[]={
 {6,"time","Chant du Temps"},{12,"inverted_time","Chant du Temps inverse"},
 {13,"double_time","Chant du Temps accelere"},
 {0,"awakening","Sonate de l'Eveil"},{1,"goron_lullaby","Berceuse des Gorons"},
 {2,"bossa_nova","Bossa Nova des Flots"},{3,"elegy","Hymne du Vide"},
 {4,"oath","Ode de l'Appel"},{7,"healing","Chant de l'Apaisement"},
 {8,"epona","Chant d'Epona"},{9,"soaring","Chant de l'Envol"},
 {10,"storms","Chant des Tempetes"}
};
static_assert(sizeof(mp_song_catalog)/sizeof(*mp_song_catalog)==MP_SONG_COUNT);
#endif
#endif
