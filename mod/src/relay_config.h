#ifndef MM_RELAY_CONFIG_H
#define MM_RELAY_CONFIG_H
/* Hub settings and diagnostics on the configuration bus. */
#include <stdbool.h>
void modrelay_config_init(void);
void modrelay_config_tick(void);
void mm_relay_publish_pose_status(int valid, int scene);
void mm_relay_publish_gameplay_status(void);
/* Comfort: ZL and ZR use I and II (on unless the player turns it off). */
bool mm_item_buttons_enabled(void);
bool mm_time_sync_enabled(void);
#endif
