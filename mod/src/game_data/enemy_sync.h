#ifndef MP_ENEMY_SYNC_H
#define MP_ENEMY_SYNC_H
#include "enemy_catalog.h"
#define MP_ENEMY_ADDRESS 0x00b50000u
#define MP_ENEMY_MAX 128u
#define MP_ENEMY_HEALTH_MAX 127u
#define MP_ENEMY_SCENES 0x100u
#define MP_ENEMY_ROOMS 0x100u
#define MP_ENEMY_AGES 1u
#include <zelda3ds/enemy_sync.h>
#ifdef __cplusplus
static_assert(sizeof(EnemyStateSnapshot)==36 && sizeof(EnemySnapshot)==4684 && sizeof(EnemySyncBus)==18764);
#else
_Static_assert(sizeof(EnemyStateSnapshot)==36 && sizeof(EnemySnapshot)==4684 && sizeof(EnemySyncBus)==18764,"Enemy protocol layout mismatch");
#endif
#endif
