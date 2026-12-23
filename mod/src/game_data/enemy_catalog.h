#ifndef MP_ENEMY_CATALOG_H
#define MP_ENEMY_CATALOG_H
#include <zelda3ds/enemy_type.h>
/* Stable explicit choice indices. Only actual combat creatures; no collider
 * proxies, projectiles, spawners, pickups, traps, shopkeepers or cutscene actors. */
#define MP_ENEMY_CATALOG_VERSION 2u
static const EnemyType mp_enemy_catalog[]={
 {0x0e6,0,0,1,"chuchu","ChuChu (slimes)",""},
 {0x00b,1,0,1,"dodongo","Dodongo (lezards cracheurs de feu)",""},
 {0x00c,2,0,1,"keese","Keese (chauves-souris)",""},
 {0x012,3,0,1,"tektite","Tektite (araignees sauteuses)",""},
 {0x029,4,0,1,"deku_baba","Deku Baba (plantes carnivores et fanees)",""},
 {0x00a,5,0,1,"wallmaster","Wallmaster (mains tombant du plafond)",""},
 {0x033,6,0,1,"bubble","Bubble (cranes volants bleus et rouges)",""},
 {0x03c,7,0,1,"redead","Redead / Gibdo (morts-vivants et momies)",""},
 {0x1a5,8,0,1,"leever","Leever (creatures enfouies dans le sol)",""},
 {0x008,9,0,1,"octorok","Octorok (poulpes cracheurs de pierres)",""},
 {0x013,10,0,1,"peahat","Peahat (plantes helices et larves)",""},
 {0x018,11,0,0,"dinolfos","Dinolfos (lezards guerriers)","Desactive par defaut : combat a phases, quete ou mecanique speciale."},
 {0x021,12,0,1,"skulltula","Skulltula (araignees suspendues)",""},
 {0x026,13,0,0,"death_armos","Armos de la Mort (statues volantes)","Desactive par defaut : combat a phases, quete ou mecanique speciale."},
 {0x028,14,0,1,"armos","Armos (statues animees)",""},
 {0x030,15,0,0,"mad_scrub","Peste Mojo (cracheurs de noix)","Desactive par defaut : combat a phases, quete ou mecanique speciale."},
 {0x031,6,0,1,"bubble","Bubble (cranes volants bleus et rouges)",""},
 {0x038,17,0,1,"beamos","Sentinelle (statue laser)",""},
 {0x03b,18,0,0,"floormaster","Floormaster (mains qui se divisent)","Desactive par defaut : combat a phases, quete ou mecanique speciale."},
 {0x040,19,0,0,"gold_skulltula","Skulltula doree (araignees a jeton)","Desactive par defaut : combat a phases, quete ou mecanique speciale."},
 {0x04a,20,0,1,"shellblade","Coquillos (coquillages hostiles)",""},
 {0x04c,4,0,1,"deku_baba","Deku Baba (plantes carnivores et fanees)",""},
 {0x051,22,0,0,"like_like","Like Like (avaleurs d equipement)","Desactive par defaut : combat a phases, quete ou mecanique speciale."},
 {0x064,23,0,1,"freezard","Freezard (souffleurs de glace)",""},
 {0x09f,24,0,1,"wolfos","Wolfos (loups guerriers)",""},
 {0x0a0,25,0,0,"stalchild","Stalchild (petits squelettes)","Desactive par defaut : combat a phases, quete ou mecanique speciale."},
 {0x0a3,26,0,1,"guay","Guay (corbeaux hostiles)",""},
 {0x0b1,27,0,1,"dragonfly","Libellule (insectes electriques)",""},
 {0x0b8,28,0,0,"garo","Garo (ninjas fantomes)","Desactive par defaut : combat a phases, quete ou mecanique speciale."},
 {0x0e7,30,0,1,"desbreko","Desbreko (poissons squelettes geants)",""},
 {0x0f0,31,0,0,"dragon_baba","Baba dragon (plantes a tete de dragon)","Desactive par defaut : combat a phases, quete ou mecanique speciale."},
 {0x0f6,32,0,1,"bad_bat","Bad Bat (grandes chauves-souris)",""},
 {0x0ff,33,0,1,"boe","Boe (petites boules noires et blanches)",""},
 {0x108,34,0,1,"real_bombchu","Rat teigneux (rats explosifs)",""},
 {0x118,35,0,1,"skullfish","Poissons squelettes et piranhas",""},
 {0x119,35,0,1,"skullfish","Poissons squelettes et piranhas",""},
 {0x11c,37,0,0,"eyegore","Eyegore (golems a oeil unique)","Desactive par defaut : combat a phases, quete ou mecanique speciale."},
 {0x13d,38,0,0,"big_octorok","Octorok geant (bloque les passages)","Desactive par defaut : combat a phases, quete ou mecanique speciale."},
 {0x14e,39,0,1,"snapper","Snapper (tortues tournoyantes)",""},
 {0x162,40,0,0,"dexihand","Dexihand (bras aquatiques)","Desactive par defaut : combat a phases, quete ou mecanique speciale."},
 {0x176,41,0,0,"eeno","Eeno (bonshommes de neige)","Desactive par defaut : combat a phases, quete ou mecanique speciale."},
 {0x178,42,0,0,"poe_sisters","Soeurs Poe (fantomes de la quete Ikana)","Desactive par defaut : combat a phases, quete ou mecanique speciale."},
 {0x179,43,0,1,"hiploop","Hiploop (scarabees a masque)",""},
 {0x183,44,0,0,"poe","Poe et Grand Poe (fantomes a lanterne)","Desactive par defaut : combat a phases, quete ou mecanique speciale."},
 {0x190,45,0,0,"alien","Envahisseurs (aliens du ranch)","Desactive par defaut : combat a phases, quete ou mecanique speciale."},
 {0x193,46,0,0,"bee","Abeilles hostiles","Desactive par defaut : combat a phases, quete ou mecanique speciale."},
 {0x195,47,0,0,"deep_python","Python abyssal (serpents des Pinnacles)","Desactive par defaut : combat a phases, quete ou mecanique speciale."},
 {0x197,44,0,0,"poe","Poe et Grand Poe (fantomes a lanterne)","Desactive par defaut : combat a phases, quete ou mecanique speciale."},
 {0x1a1,25,0,0,"stalchild","Stalchild (petits squelettes)","Desactive par defaut : combat a phases, quete ou mecanique speciale."},
 {0x1ac,49,0,0,"gerudo_pirate","Pirates Gerudo (gardiennes en combat)","Desactive par defaut : combat a phases, quete ou mecanique speciale."},
 {0x1c4,50,0,0,"chasing_gibdo","Gibdo poursuivants (puits Ikana)","Desactive par defaut : combat a phases, quete ou mecanique speciale."},
 {0x1cc,51,0,0,"moths","Nuees de papillons de nuit","Desactive par defaut : combat a phases, quete ou mecanique speciale."},
 {0x1f5,52,0,0,"rupee_guay","Guay a rubis (parcours de rubis)","Desactive par defaut : combat a phases, quete ou mecanique speciale."},
 {0x220,53,0,0,"takkuri","Takkuri (oiseau voleur d equipement)","Desactive par defaut : combat a phases, quete ou mecanique speciale."},
 {0x007,54,1,0,"gekko_snapper","Gekko et Snapper (mini-boss)","Desactive par defaut : combat a phases, quete ou mecanique speciale."},
 {0x036,55,1,0,"gomess","Gomess (faucheuse et chauves-souris)","Desactive par defaut : combat a phases, quete ou mecanique speciale."},
 {0x04b,56,1,0,"gekko_slime","Gekko et gelee geante (mini-boss)","Desactive par defaut : combat a phases, quete ou mecanique speciale."},
 {0x05d,57,1,0,"iron_knuckle","Hache-Viande (chevalier en armure)","Desactive par defaut : combat a phases, quete ou mecanique speciale."},
 {0x0ba,58,1,0,"igos","Igos du Ikana et ses deux gardes","Desactive par defaut : combat a phases, quete ou mecanique speciale."},
 {0x0cb,59,1,0,"odolwa","Odolwa (guerrier de la jungle)","Desactive par defaut : combat a phases, quete ou mecanique speciale."},
 {0x0cc,60,1,0,"twinmold","Twinmold (vers geants)","Desactive par defaut : combat a phases, quete ou mecanique speciale."},
 {0x0cd,61,1,0,"gyorg","Gyorg (poisson geant)","Desactive par defaut : combat a phases, quete ou mecanique speciale."},
 {0x0ce,62,1,0,"wart","Wart (oeil geant et bulles)","Desactive par defaut : combat a phases, quete ou mecanique speciale."},
 {0x1cd,62,1,0,"wart","Wart (oeil geant et bulles)","Desactive par defaut : combat a phases, quete ou mecanique speciale."},
 {0x0cf,63,0,0,"bio_baba","Bio Deku Baba (plante aquatique)","Desactive par defaut : combat a phases, quete ou mecanique speciale."},
 {0x0d1,16,1,0,"majora","Majora (masque, incarnation et colere)","Desactive par defaut : combat a phases, quete ou mecanique speciale."},
 {0x0f8,21,1,0,"wizzrobe","Sorcier (mage de feu ou de glace)","Desactive par defaut : combat a phases, quete ou mecanique speciale."},
 {0x11a,29,1,0,"garo_master","Maitre Garo (mini-boss)","Desactive par defaut : combat a phases, quete ou mecanique speciale."},
 {0x16e,48,1,0,"goht","Goht (taureau mecanique)","Desactive par defaut : combat a phases, quete ou mecanique speciale."},
 {0x21e,36,1,0,"keeta","Capitaine Keeta (squelette geant)","Desactive par defaut : combat a phases, quete ou mecanique speciale."},
 {0x037,55,1,0,"gomess","Gomess (faucheuse et chauves-souris)","Desactive par defaut : combat a phases, quete ou mecanique speciale."},
 {0x1ce,61,1,0,"gyorg","Gyorg (poisson geant)","Desactive par defaut : combat a phases, quete ou mecanique speciale."},
};
#define MP_ENEMY_CHOICES 64u
#define MP_ENEMY_CATALOG_COUNT (sizeof(mp_enemy_catalog)/sizeof(mp_enemy_catalog[0]))
#include <zelda3ds/enemy_choices.h>
/* Every entry has an explicit health/death adapter. Choice indices remain
 * stable when aliases share a family or a new catalogue version is added. */
static inline int mp_enemy_supported(uint32_t type) {return mp_enemy_type(type)!=0;}
static inline int mp_enemy_variant_allowed(uint32_t type,uint32_t params) {
    if(params>0xffffu || !mp_enemy_supported(type))return 0;
    switch(type) {
    case 0x008:return (params&0xff)==0; /* rocks and unused invincible blue type */
    case 0x030:return ((params>>8)&0xff)!=1; /* invulnerable non-combat variant */
    case 0x190:return ((params>>4)&15)==1; /* no cows, dogs, UFO, Romani or Cremia */
    case 0x007:return params!=5; /* friendly frog after the fight */
    case 0x0cb:return params==0x23; /* 3DS boss body, no arena or bug actors */
    case 0x0cc:return params==0 || params==0x23; /* no eye/projectile/effect actors */
    case 0x0d1:return params==0 || params==10 || params==20 || params==30;
    default:return 1;
    }
}
#endif
