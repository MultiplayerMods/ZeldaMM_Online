/* Multiplayer button on the bottom screen of the pause menu's Quest Status
 * (EUR0), right of Options: Retour - Options - Multiplayer.
 * The screen's layout class is shared by most pause screens. Its update and
 * touch dispatch are hooked and act on the Quest Status layout only, which
 * the page object keeps at 0x6f4144. The button is a copy of the picture pane
 * behind Options (bb_btn_option), kept here and hung last under "all". Its
 * face is composed in a free area of the screen's atlas from the Options
 * face: its edges, its plain brown stretched, and the label.
 * A tap opens the Hub. During a Hub session the button is hidden. */
#include "relay_config.h"
#include <modrelay/pica_texture.h>
#include <stdbool.h>
#include <stdint.h>
#include "connection.h"
#include "menu_connection.h"
#include "menu_layout.h"

#define U32(a) (*(uint32_t *)(uintptr_t)(a))
#define F32(a) (*(float *)(uintptr_t)(a))

/* Layout pane: owner, parent, index among its parent's children, name,
 * children, geometry, then its screen rectangle. */
enum { PaneParent = 8, PaneIndex = 0x0c, PaneName = 0x10, PaneChildren = 0x14, PaneChildCount = 0x18,
       PaneGeometry = 0x28, PaneRect = 0x2c, PaneBytes = 0x13c };
/* Picture geometry: screen rectangle, texture rectangle, then one colour per corner. */
enum { GeometryVtable = 0x63ce98, GeometryName = 8, GeometryTexture = 0x10, GeometryX = 0x14, GeometryY = 0x18,
       GeometryWidth = 0x20, GeometryHeight = 0x24, GeometryU = 0x28, GeometryV = 0x2c, GeometryDu = 0x30,
       GeometryDv = 0x34, GeometryColours = 0x3c, GeometryBytes = 0x7c };
/* Texture object, then its descriptor: size, format and pixel buffers. */
enum { TextureMagic = 4, TextureDescriptor = 0x4c, DescriptorFormat = 8, DescriptorSize = 0x10,
       DescriptorSource = 0x14, DescriptorBytes = 0x18, DescriptorPixels = 0x20 };
enum { CtxbMagic = 0x62787463, AtlasSize = 0x01000200, AtlasFormat = 0x675b,
       AtlasBytes = 0x20000, AtlasWidth = 512, AtlasHeight = 256 };
/* The layout object embeds its root pane, whose only child is "all". */
enum { LayoutRootChildren = 0x1c, MaxChildren = 15 };
/* The Quest Status page object's layout. */
enum { QuestLayout = 0x6f4144 };

/* The Options face in the atlas: its rim, plain brown columns beside its
 * text, and the rows where text goes. */
enum { OptionsU = 384, OptionsV = 28, OptionsWidth = 128, Rim = 8, PlainColumns = 24 };
/* Our face in the free area below the Options frames, and on screen. */
enum { FaceU = 384, FaceV = 152, FaceWidth = 88, FaceRows = 36, LabelLeft = 11, LabelTop = 11,
       ButtonX = 228, ButtonY = 204 };

typedef struct {
    uint32_t layout, all;
    uint32_t children[MaxChildren + 1];
    uint32_t painted, held, armed, shown;
    float touch_x, touch_y;
    uint32_t pane[PaneBytes / 4], geometry[GeometryBytes / 4];
} QuestState;
#define STATE ((QuestState *)(uintptr_t)0x007fd200u)
_Static_assert(sizeof(QuestState) <= 0x400, "Quest state");

static const char Name[] = "btn_multiplayer";

void mm_quest_init(void) {
    *STATE = (QuestState){0};
}

static uint8_t *atlas_block(uint32_t pixels, unsigned x, unsigned y) {
    return mm_atlas_block(pixels, AtlasWidth, x, y);
}

/* Builds the face from the Options face: its left rim, its plain brown
 * repeated, its right rim, then the label in the stone's own tint. The
 * loader's copy of the pixels stays untouched and serves as the source. The
 * painted rows of 8x8 tiles are written back for the GPU. */
static void paint_face(uint32_t texture) {
    const uint32_t descriptor = U32(texture + TextureDescriptor);
    const uint32_t source = U32(descriptor + DescriptorSource), pixels = U32(descriptor + DescriptorPixels);
    for (unsigned row = 0; row < FaceRows; row += 4) {
        const uint32_t base = mm_text_base(atlas_block(source, OptionsU + Rim + 4, OptionsV + row));
        for (unsigned column = 0; column < FaceWidth; column += 4) {
            const int x = (int)column - LabelLeft, y = (int)row - LabelTop;
            bool inked = false;
            for (int dy = 0; dy < 4 && !inked; ++dy) for (int dx = 0; dx < 4 && !inked; ++dx)
                inked = mr_text_shadow(mm_menu_label_ink, 0, x + dx, y + dy) != 0;
            uint8_t *out = atlas_block(pixels, FaceU + column, FaceV + row);
            if (inked) {
                mr_etc1a4_paint_text(out, base, mm_menu_label_ink, 0, x, y);
                continue;
            }
            const unsigned from = column < Rim ? column :
                column >= FaceWidth - Rim ? OptionsWidth - (FaceWidth - column) : Rim + (column - Rim) % PlainColumns;
            const uint8_t *in = atlas_block(source, OptionsU + from, OptionsV + row);
            for (unsigned i = 0; i < 16; ++i) out[i] = in[i];
        }
    }
    const unsigned tile_row = AtlasWidth / 8 * 64;
    mm_menu_flush(pixels + FaceV / 8 * tile_row, ((FaceV + FaceRows - 1) / 8 - FaceV / 8 + 1) * tile_row);
    STATE->painted = 1;
}

static void set_brightness(float level) {
    const uint32_t geometry = (uint32_t)(uintptr_t)STATE->geometry;
    for (unsigned i = 0; i < 16; ++i)
        F32(geometry + GeometryColours + i * 4) = (i & 3) == 3 ? (STATE->shown ? 1.0f : 0.0f) : level;
}

static void show_button(bool shown) {
    if (STATE->shown == shown) return;
    STATE->shown = shown;
    STATE->held = STATE->armed = 0;
    set_brightness(1.0f);
}

/* Copies the picture behind Options and hangs the copy under "all", last so
 * it draws over the others. */
static bool install(uint32_t layout, uint32_t all) {
    const uint32_t source = mm_layout_find_pane(layout, "bb_btn_option");
    const uint32_t count = U32(all + PaneChildCount);
    if (!source || count > MaxChildren) return false;
    const uint32_t geometry = U32(source + PaneGeometry);
    if (!geometry || U32(geometry) != GeometryVtable) return false;
    const uint32_t texture = U32(geometry + GeometryTexture);
    const uint32_t descriptor = texture ? U32(texture + TextureDescriptor) : 0;
    if (!descriptor || U32(texture + TextureMagic) != CtxbMagic ||
        U32(descriptor + DescriptorSize) != AtlasSize || U32(descriptor + DescriptorFormat) != AtlasFormat ||
        U32(descriptor + DescriptorBytes) != AtlasBytes) return false;

    const uint32_t pane = (uint32_t)(uintptr_t)STATE->pane, face = (uint32_t)(uintptr_t)STATE->geometry;
    for (unsigned i = 0; i < PaneBytes / 4; ++i) STATE->pane[i] = U32(source + i * 4);
    for (unsigned i = 0; i < GeometryBytes / 4; ++i) STATE->geometry[i] = U32(geometry + i * 4);
    U32(pane + PaneParent) = all;
    U32(pane + PaneIndex) = count;
    U32(pane + PaneName) = (uint32_t)(uintptr_t)Name;
    U32(pane + PaneChildren) = U32(pane + PaneChildCount) = 0;
    U32(pane + PaneGeometry) = face;
    F32(pane + PaneRect) = ButtonX;
    F32(pane + PaneRect + 4) = ButtonY;
    F32(pane + PaneRect + 8) = ButtonX + FaceWidth;
    F32(pane + PaneRect + 12) = ButtonY + FaceRows;
    U32(face + GeometryName) = (uint32_t)(uintptr_t)Name;
    F32(face + GeometryX) = ButtonX;
    F32(face + GeometryY) = ButtonY;
    F32(face + GeometryWidth) = FaceWidth;
    F32(face + GeometryHeight) = FaceRows;
    F32(face + GeometryU) = (float)FaceU / AtlasWidth;
    F32(face + GeometryV) = (float)FaceV / AtlasHeight;
    F32(face + GeometryDu) = (float)FaceWidth / AtlasWidth;
    F32(face + GeometryDv) = (float)FaceRows / AtlasHeight;

    STATE->layout = layout;
    STATE->all = all;
    STATE->held = STATE->armed = STATE->shown = 0;
    for (uint32_t i = 0; i < count; ++i) STATE->children[i] = U32(U32(all + PaneChildren) + i * 4);
    STATE->children[count] = pane;
    U32(all + PaneChildren) = (uint32_t)(uintptr_t)STATE->children;
    U32(all + PaneChildCount) = count + 1;

    set_brightness(1.0f);
    show_button(mm_menu_available());
    paint_face(texture);
    return true;
}

/* Each frame, from the update of every layout of the class. */
void mm_quest_update(uint32_t layout) {
    if (layout != U32(QuestLayout)) return;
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
    // The face's top left block is a plain copy of the Options face's: a
    // reloaded atlas no longer has it.
    const uint32_t texture = U32((uint32_t)(uintptr_t)STATE->geometry + GeometryTexture);
    const uint32_t descriptor = U32(texture + TextureDescriptor);
    const uint8_t *corner = atlas_block(U32(descriptor + DescriptorPixels), FaceU, FaceV);
    const uint8_t *options = atlas_block(U32(descriptor + DescriptorSource), OptionsU, OptionsV);
    bool same = true;
    for (unsigned i = 0; i < 16; ++i) same = same && corner[i] == options[i];
    if (!same || !STATE->painted) paint_face(texture);
}

static bool inside(float x, float y) {
    return x >= ButtonX && x < ButtonX + FaceWidth && y >= ButtonY && y < ButtonY + FaceRows;
}

/* The touch dispatch of every layout of the class: on the Quest Status, a
 * tap that starts and ends on the button opens the Hub. The button darkens
 * while it is held. */
void mm_quest_touch(uint32_t layout, uint32_t touching, float x, float y) {
    if (layout != U32(QuestLayout) || STATE->layout != layout || !STATE->shown) return;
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
