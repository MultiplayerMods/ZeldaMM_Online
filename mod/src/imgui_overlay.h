#ifndef MM_IMGUI_OVERLAY_H
#define MM_IMGUI_OVERLAY_H
#include <stdint.h>
void mm_imgui_init(void);
void mm_imgui_transfer_hook(uint32_t list, uint32_t source, uint32_t input_width, uint32_t input_height,
    uint32_t input_format, uint32_t destination, uint32_t output_width, uint32_t output_height,
    uint32_t output_format, uint32_t mode, uint32_t flags, uint32_t layout);
int mm_imgui_touch_hook(void *reader, uint8_t *status);
int mm_imgui_pad_hook(void *reader, uint32_t *status);
#endif
