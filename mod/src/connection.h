/* Native connection to a ModRelay server. The Multiplayer buttons open the
 * Hub, which asks for the server's address on the system keyboard; a network thread then owns the session. Every lane goes
 * through the transport, which picks the Hub's shared memory or the network. */
#ifndef MM_CONNECTION_H
#define MM_CONNECTION_H
#include <stdint.h>
#include <modrelay/link.h>
#include <modrelay/transport.h>

/* Past the relay reserve, to the end of the extended BSS. */
/* IPS has 24-bit file offsets: ImGui's image precedes the internal native
 * transport scratch, while every published bus keeps its existing address. */
#define MM_IMGUI_ADDRESS 0x00fcf000u
#define MM_CONNECTION_ADDRESS 0x01071000u
#define MM_CONNECTION_END 0x0146e938u
#define MM_POSE_LANE ((mr_memory_bus *)0x00cd8000u)

extern mr_transport *const mm_transport;
/* Runs on the game thread once per frame. It may open the keyboard. */
void mm_connection_poll(void);
uint32_t mm_hub_session(void);
/* The native link, which the Hub on the bottom screen shows. */
mr_link *mm_link(void);
/* Runs on the closing game: ends the network session before the process. */
void mm_connection_exit(void);

#endif
