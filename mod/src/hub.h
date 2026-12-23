#ifndef MM_HUB_H
#define MM_HUB_H
/* The Hub drawn on the bottom screen: the SDK's game Hub (modrelay/ui/game_hub.h),
 * started by imgui_overlay.c in the look of Common/hub/hub_style.cpp. */
#include <modrelay/chat.h>
#include <modrelay/link.h>
#include <modrelay/native.h>
#include <modrelay/remote.h>
#include <stdbool.h>

/* The profile block, which tools/build.py writes here. */
#define MM_PROFILE_ADDRESS 0x00be8000u

/* The session's chat, shared with the Hub DLL: the end of ImGui's range,
 * before the connection state (tools/build.py keeps ImGui before it). */
#define MM_CHAT_ADDRESS 0x0106b000u
#define MM_CHAT_END 0x01071000u
#define MM_CHAT ((mr_chat *)MM_CHAT_ADDRESS)
/* The remote Hub's block (modrelay/remote.h), after the chat in its reserve. */
#define MM_REMOTE_ADDRESS 0x01070000u
#define MM_REMOTE ((mr_remote *)MM_REMOTE_ADDRESS)

#ifdef __cplusplus
extern "C" {
#endif

/* connection.c: the system keyboard, for the Hub. */
mr_transfer_status mm_text_keyboard(const mr_text_prompt *prompt, char *out, unsigned capacity);

#ifdef __cplusplus
}
#endif
#endif
