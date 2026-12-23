/* Shared by the Multiplayer buttons of the file-select screen and the notebook. */
#ifndef MM_MENU_CONNECTION_H
#define MM_MENU_CONNECTION_H
#include <stdbool.h>
#include <stdint.h>

/* Four-bit coverage of label 0 (Multiplayer), 66x11. */
unsigned mm_menu_label_ink(unsigned label, int x, int y);
/* Makes texture bytes painted by the CPU visible to the GPU. */
void mm_menu_flush(uint32_t address, uint32_t size);
/* The buttons show during a Hub session too: they open the game's Hub, where
 * the Hub session leaves nothing to connect. */
bool mm_menu_available(void);
/* Painted label: 1 Multiplayer. */
unsigned mm_menu_label(void);
void mm_menu_toggle_connection(void);

#endif
