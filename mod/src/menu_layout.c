/* Layout and atlas helpers shared by the Multiplayer buttons of the notebook
 * and the Quest Status screen. */
#include "menu_layout.h"
#include <modrelay/pica_texture.h>

uint32_t mm_layout_find_pane(uint32_t layout, const char *name) {
    return ((uint32_t (*)(uint32_t, const char *))0x13be78)(layout, name);
}

uint8_t *mm_atlas_block(uint32_t pixels, unsigned width, unsigned x, unsigned y) {
    return mr_etc1a4_block((uint8_t *)(uintptr_t)pixels, width, x, y);
}

static uint32_t word(const uint8_t *bytes) {
    return bytes[0] | bytes[1] << 8 | bytes[2] << 16 | (uint32_t)bytes[3] << 24;
}

/* Average colour of an ETC1 block, so the text sits on the stone's own tint. */
static void block_average(const uint8_t *block, unsigned average[3]) {
    static const uint8_t modifiers[8][2] = {{2, 8}, {5, 17}, {9, 29}, {13, 42},
                                            {18, 60}, {24, 80}, {33, 106}, {47, 183}};
    const uint32_t selectors = word(block + 8), high = word(block + 12);
    int bases[2][3];
    for (unsigned i = 0; i < 3; ++i) {
        const unsigned shift = 27 - 8 * i;
        if (high & 2) {
            const int first = (high >> shift) & 31;
            const int delta = (int)((high >> (shift - 3)) & 7) - ((high >> (shift - 3)) & 4 ? 8 : 0);
            bases[0][i] = first << 3 | first >> 2;
            bases[1][i] = (first + delta) << 3 | (first + delta) >> 2;
        } else {
            bases[0][i] = ((high >> (shift + 1)) & 15) * 17;
            bases[1][i] = ((high >> (shift - 3)) & 15) * 17;
        }
    }
    int sums[3] = {0, 0, 0};
    for (unsigned pixel = 0; pixel < 16; ++pixel) {
        const unsigned x = pixel / 4, y = pixel % 4;
        const unsigned half = (high & 1) ? y >= 2 : x >= 2;
        const unsigned table = (high >> (half ? 2 : 5)) & 7;
        int step = modifiers[table][(selectors >> pixel) & 1];
        if ((selectors >> (16 + pixel)) & 1) step = -step;
        for (unsigned i = 0; i < 3; ++i) {
            const int value = bases[half][i] + step;
            sums[i] += value < 0 ? 0 : value > 255 ? 255 : value;
        }
    }
    for (unsigned i = 0; i < 3; ++i) average[i] = (unsigned)sums[i] / 16;
}

/* One base colour with the widest modifier table gives four levels: the
 * stone fill (base - 47), a dark outline, a soft edge and white ink. */
uint32_t mm_text_base(const uint8_t *stone) {
    unsigned average[3];
    block_average(stone, average);
    uint32_t base = 2u | (7u << 2) | (7u << 5);  // differential mode, both tables at +-47 and +-183
    for (unsigned i = 0; i < 3; ++i) {
        const int level = average[i] + 47 > 255 ? 255 : (int)average[i] + 47;
        unsigned best = 0;
        int best_error = 256;
        for (unsigned value = 0; value < 32; ++value) {
            const int error = (int)(value << 3 | value >> 2) - level;
            if ((error < 0 ? -error : error) < best_error) best = value, best_error = error < 0 ? -error : error;
        }
        base |= best << (27 - 8 * i);
    }
    return base;
}
