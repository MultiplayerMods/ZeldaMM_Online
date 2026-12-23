/* Multiplayer button on the bottom screen of the Bombers' Notebook (EUR0).
 * The screen has Retour, Map and Horaires. The Map button moves left and a
 * Multiplayer button takes its right: Retour - Map - Multiplayer - Horaires.
 * The layout has no spare button, so the button borrows a picture pane of
 * the Japanese place plaque, which this version never shows, and hangs it
 * under the root pane. Its face is composed in a free area of the menu
 * atlas from the stone tab of the "Rappel" button.
 * A tap opens the Hub on the bottom screen. During a Hub session the button
 * fades out and Map takes its place back. */
#include "relay_config.h"
#include <modrelay/pica_texture.h>
#include <stdbool.h>
#include <stdint.h>
#include "connection.h"
#include "menu_connection.h"
#include "menu_layout.h"

#define U8(a) (*(uint8_t *)(uintptr_t)(a))
#define U32(a) (*(uint32_t *)(uintptr_t)(a))
#define F32(a) (*(float *)(uintptr_t)(a))

/* Layout pane: owner, parent, index among its parent's children, children. */
enum { PaneParent = 8, PaneIndex = 0x0c, PaneChildren = 0x14, PaneChildCount = 0x18,
       PaneGeometry = 0x28, PaneX = 0x3c, PaneY = 0x40, PaneChanged = 0x84, PaneZero = 0x88,
       PanePosition = 0x300 };
/* Picture geometry: screen rectangle, texture rectangle, then one colour per corner. */
enum { GeometryVtable = 0x63ce98, GeometryTexture = 0x10, GeometryX = 0x14, GeometryY = 0x18,
       GeometryWidth = 0x20, GeometryHeight = 0x24, GeometryU = 0x28, GeometryV = 0x2c,
       GeometryDu = 0x30, GeometryDv = 0x34, GeometryColours = 0x3c };
/* Texture object, then its descriptor: size, format and pixel buffers. */
enum { TextureMagic = 4, TextureDescriptor = 0x4c, DescriptorFormat = 8, DescriptorSize = 0x10,
       DescriptorSource = 0x14, DescriptorBytes = 0x18, DescriptorPixels = 0x20 };
enum { CtxbMagic = 0x62787463, AtlasSize = 0x01000200, AtlasFormat = 0x675b,
       AtlasBytes = 0x20000, AtlasWidth = 512, AtlasHeight = 256 };
/* The layout object embeds its root pane, whose only child is "all". */
enum { LayoutRootChildren = 0x1c, MaxChildren = 15 };

/* The Rappel tab: block-aligned source, its visible rows and its text rows. */
enum { TabX = 0, TabY = 140, TabWidth = 60, TabTop = 2, TabHeight = 34, TabEdge = 8,
       TabPlain = 8, TabTextTop = 12, TabTextBottom = 32 };
/* Our face in the free area of the atlas, and on screen. */
enum { FaceU = 344, FaceV = 176, FaceWidth = 80, FaceRows = 36, LabelLeft = 7, LabelTop = 17,
       ButtonX = 160, ButtonY = 204, MapShift = -50 };

typedef struct {
    uint32_t layout, all, face, geometry, map;
    uint32_t children[MaxChildren + 1];
    uint32_t painted, held, armed, shown;
    float touch_x, touch_y, map_x;
} NotebookState;
#define STATE ((NotebookState *)(uintptr_t)0x007fd100u)
_Static_assert(sizeof(NotebookState) <= 0x100, "Notebook state");


void mm_notebook_init(void) {
    *STATE = (NotebookState){0};
}

static void move_pane(uint32_t pane, float x, float y) {
    F32(pane + PaneX) = x;
    F32(pane + PaneY) = y;
    U32(pane + PaneChanged) |= PanePosition;
    U32(pane + PaneZero) = (U32(pane + PaneZero) & ~(uint32_t)PanePosition) |
        (x == 0.0f ? 0x100u : 0u) | (y == 0.0f ? 0x200u : 0u);
}

static uint8_t *atlas_block(uint32_t pixels, unsigned x, unsigned y) {
    return mm_atlas_block(pixels, AtlasWidth, x, y);
}

/* Builds the face: the tab's left edge, its plain stone stretched, its right
 * edge. The text rows are drawn fresh, because the tab's own text and icon
 * reach into its plain columns there. The loader's copy of the pixels stays
 * untouched and serves as the source. The painted rows of 8x8 tiles are
 * written back for the GPU. */
static void paint_face(uint32_t texture, unsigned label) {
    const uint32_t descriptor = U32(texture + TextureDescriptor);
    const uint32_t source = U32(descriptor + DescriptorSource), pixels = U32(descriptor + DescriptorPixels);
    for (unsigned row = 0; row < FaceRows; row += 4) {
        const uint32_t base = mm_text_base(atlas_block(source, TabX + 4, TabY + row));
        const bool text_rows = row >= TabTextTop && row < TabTextBottom;
        for (unsigned column = 0; column < FaceWidth; column += 4) {
            const bool edge = column < TabEdge || column >= FaceWidth - 4;
            const int x = (int)column - LabelLeft, y = (int)row - LabelTop;
            bool inked = text_rows && !edge;
            for (int dy = 0; dy < 4 && !inked; ++dy) for (int dx = 0; dx < 4 && !inked; ++dx)
                inked = mr_text_shadow(mm_menu_label_ink, label, x + dx, y + dy) != 0;
            uint8_t *out = atlas_block(pixels, FaceU + column, FaceV + row);
            if (inked) {
                mr_etc1a4_paint_text(out, base, mm_menu_label_ink, label, x, y);
                continue;
            }
            const unsigned from = column < TabEdge ? column :
                column >= FaceWidth - 4 ? TabWidth - 4 : TabPlain;
            const uint8_t *in = atlas_block(source, TabX + from, TabY + row);
            for (unsigned i = 0; i < 16; ++i) out[i] = in[i];
        }
    }
    const unsigned tile_row = AtlasWidth / 8 * 64;
    mm_menu_flush(pixels + FaceV / 8 * tile_row, ((FaceV + FaceRows - 1) / 8 - FaceV / 8 + 1) * tile_row);
    STATE->painted = label + 1;
}

static void set_brightness(float level) {
    for (unsigned i = 0; i < 16; ++i)
        F32(STATE->geometry + GeometryColours + i * 4) = (i & 3) == 3 ? (STATE->shown ? 1.0f : 0.0f) : level;
}

static void show_button(bool shown) {
    if (STATE->shown == shown) return;
    STATE->shown = shown;
    STATE->held = STATE->armed = 0;
    move_pane(STATE->map, shown ? MapShift : STATE->map_x, F32(STATE->map + PaneY));
    set_brightness(1.0f);
}

/* Hangs the borrowed pane under "all", last so it draws over the others. */
static bool install(uint32_t layout, uint32_t all) {
    const uint32_t face = mm_layout_find_pane(layout, "place_name01_pane");
    const uint32_t map = mm_layout_find_pane(layout, "btn_map_g");
    const uint32_t count = U32(all + PaneChildCount);
    if (!face || !map || count > MaxChildren) return false;
    const uint32_t geometry = U32(face + PaneGeometry);
    if (!geometry || U32(geometry) != GeometryVtable) return false;
    const uint32_t texture = U32(geometry + GeometryTexture);
    const uint32_t descriptor = texture ? U32(texture + TextureDescriptor) : 0;
    if (!descriptor || U32(texture + TextureMagic) != CtxbMagic ||
        U32(descriptor + DescriptorSize) != AtlasSize || U32(descriptor + DescriptorFormat) != AtlasFormat ||
        U32(descriptor + DescriptorBytes) != AtlasBytes) return false;

    STATE->layout = layout;
    STATE->all = all;
    STATE->face = face;
    STATE->geometry = geometry;
    // A layout whose children were rebuilt may keep the Map pane we moved.
    if (map != STATE->map || !STATE->shown) STATE->map_x = F32(map + PaneX);
    STATE->map = map;
    if (STATE->shown) move_pane(map, STATE->map_x, F32(map + PaneY));
    STATE->held = STATE->armed = STATE->shown = 0;
    for (uint32_t i = 0; i < count; ++i) STATE->children[i] = U32(U32(all + PaneChildren) + i * 4);
    STATE->children[count] = face;
    U32(all + PaneChildren) = (uint32_t)(uintptr_t)STATE->children;
    U32(all + PaneChildCount) = count + 1;
    U32(face + PaneParent) = all;
    U32(face + PaneIndex) = count;

    F32(geometry + GeometryX) = ButtonX;
    F32(geometry + GeometryY) = ButtonY;
    F32(geometry + GeometryWidth) = FaceWidth;
    F32(geometry + GeometryHeight) = TabHeight;
    F32(geometry + GeometryU) = (float)FaceU / AtlasWidth;
    F32(geometry + GeometryV) = (float)(FaceV + TabTop) / AtlasHeight;
    F32(geometry + GeometryDu) = (float)FaceWidth / AtlasWidth;
    F32(geometry + GeometryDv) = (float)TabHeight / AtlasHeight;

    set_brightness(1.0f);
    show_button(mm_menu_available());
    paint_face(texture, 0);
    return true;
}

/* Each frame, from the layout's own update. */
void mm_notebook_update(uint32_t layout) {
    // The gameplay hooks do not run while the pause menu is open.
    modrelay_config_tick();
    mm_connection_poll();
    const uint32_t root_children = U32(layout + LayoutRootChildren);
    const uint32_t all = root_children ? U32(root_children) : 0;
    if (!all) return;
    if (STATE->layout != layout || STATE->all != all ||
        U32(all + PaneChildren) != (uint32_t)(uintptr_t)STATE->children) {
        if (!install(layout, all)) STATE->layout = 0;
        return;
    }
    show_button(mm_menu_available());
    // The face's top left block is a plain copy of the tab's: a reloaded
    // atlas no longer has it.
    const uint32_t texture = U32(STATE->geometry + GeometryTexture);
    const uint32_t descriptor = U32(texture + TextureDescriptor);
    const uint8_t *corner = atlas_block(U32(descriptor + DescriptorPixels), FaceU, FaceV);
    const uint8_t *tab = atlas_block(U32(descriptor + DescriptorSource), TabX, TabY);
    bool same = true;
    for (unsigned i = 0; i < 16; ++i) same = same && corner[i] == tab[i];
    if (!same || STATE->painted != 1) paint_face(texture, 0);
}

static bool inside(float x, float y) {
    return x >= ButtonX && x < ButtonX + FaceWidth && y >= ButtonY && y < ButtonY + TabHeight;
}

/* The layout's touch dispatch: a tap that starts and ends on the button
 * switches it. The button darkens while it is held. */
void mm_notebook_touch(uint32_t layout, uint32_t touching, float x, float y) {
    if (STATE->layout != layout || !STATE->shown) return;
    if (touching) {
        if (!STATE->held) STATE->armed = inside(x, y);
        STATE->held = 1;
        STATE->touch_x = x;
        STATE->touch_y = y;
        set_brightness(STATE->armed && inside(x, y) ? 0.7f : 1.0f);
        return;
    }
    if (STATE->held && STATE->armed && inside(STATE->touch_x, STATE->touch_y))
        mm_menu_toggle_connection();
    STATE->held = STATE->armed = 0;
    set_brightness(1.0f);
}
