#include "fork/attack_blue.h"

#include "assets/assets.h"
#include "core/image.h"
#include "core/image_group.h"
#include "figure/formation.h"
#include "fork/attack.h"
#include "fork/features.h"

#include <stdlib.h>
#include <string.h>

#define SETS 7
#define MAX_SPRITES 200
#define FLAGS 27 // three kinds, each eight in the wind and one at rest
#define SHIELDS 8 // legionaries in a column under fire
#define SOLDIER_SPRITES 152 // walking 96, fighting or throwing 48, fallen 8
#define SHEET_WIDTH 1024
#define SHEET_ID (IMAGE_ATLAS_BIT_MASK - 1) // no extra asset has so high a number

enum { JAVELIN, MOUNTED, ARCHER, FLAG, SHIELD, FLAG_INFANTRY, FLAG_ARCHER };

static struct {
    struct {
        int first; // image id
        int count;
        image sprites[MAX_SPRITES];
        color_t *pixels[MAX_SPRITES];
    } sets[SETS];
    image sheet; // all of them in one picture, so that the graphics card holds one more and not hundreds
    color_t *sheet_pixels;
    int failed;
} data;

static color_t red_to_blue(color_t color)
{
    int r = (color >> COLOR_BITSHIFT_RED) & 0xff, g = (color >> COLOR_BITSHIFT_GREEN) & 0xff, b = color & 0xff;
    // cloth: red far above both others. Skin, horses, leather and wood have much more green than blue
    if (r < 40 || r * 10 < g * 19 || r * 10 < b * 19) {
        return color;
    }
    int least = g < b ? g : b;
    return (color & 0xff000000) | (color_t) (least << COLOR_BITSHIFT_RED) |
        (color_t) ((least + (r - least) / 6) << COLOR_BITSHIFT_GREEN) | (color_t) r;
}

static void forget_sheet(void)
{
    if (data.sheet_pixels) {
        graphics_renderer()->free_unpacked_image(&data.sheet);
        free(data.sheet_pixels);
        data.sheet_pixels = 0;
    }
    data.failed = 0;
}

static void copy_set(int set, int first, int count, const image_atlas_data *atlas)
{
    data.sets[set].first = first;
    data.sets[set].count = 0;
    for (int i = 0; i < count && i < MAX_SPRITES; i++) {
        const image *img = image_get(first + i);
        free(data.sets[set].pixels[i]);
        data.sets[set].pixels[i] = 0;
        data.sets[set].count = i + 1;
        int page = img->atlas.id & IMAGE_ATLAS_BIT_MASK;
        if ((img->atlas.id >> IMAGE_ATLAS_BIT_OFFSET) != (int) atlas->type || page >= atlas->num_images || img->width <= 0 ||
            img->height <= 0 || img->width > SHEET_WIDTH - 1) {
            continue;
        }
        color_t *pixels = malloc(sizeof(color_t) * img->width * img->height);
        if (!pixels) {
            continue;
        }
        for (int y = 0; y < img->height; y++) {
            const color_t *from = &atlas->buffers[page][(img->atlas.y_offset + y) * atlas->image_widths[page] + img->atlas.x_offset];
            for (int x = 0; x < img->width; x++) {
                pixels[y * img->width + x] = red_to_blue(from[x]);
            }
        }
        data.sets[set].sprites[i] = *img;
        data.sets[set].sprites[i].top = 0;
        data.sets[set].sprites[i].animation = 0;
        data.sets[set].pixels[i] = pixels;
    }
}

void fork_attack_blue_copy(const image_atlas_data *atlas)
{
    if (!fork_features.opponent || !atlas || !atlas->buffers) {
        return;
    }
    forget_sheet();
    if (atlas->type == ATLAS_MAIN) {
        copy_set(JAVELIN, image_group(GROUP_BUILDING_FORT_JAVELIN), SOLDIER_SPRITES, atlas);
        copy_set(FLAG, image_group(GROUP_FIGURE_FORT_FLAGS), FLAGS, atlas);
        copy_set(SHIELD, image_group(GROUP_BUILDING_FORT_LEGIONARY) + 144, SHIELDS, atlas);
        copy_set(MOUNTED, image_group(GROUP_FIGURE_FORT_MOUNTED), SOLDIER_SPRITES, atlas);
    } else if (atlas->type == ATLAS_EXTRA_ASSET) {
        int first = assets_get_image_id("Warriors", "auxarch_death_01"); // the fallen come first in the list
        copy_set(ARCHER, first, assets_get_image_id("Warriors", "auxarch_fm_nw_05") - first + 1, atlas);
        copy_set(FLAG_INFANTRY, assets_get_image_id("UI", "auxinf_banner_0"), 9, atlas);
        copy_set(FLAG_ARCHER, assets_get_image_id("UI", "auxarch_banner_0"), 9, atlas);
    }
}

// rows of soldiers, a tile's edge apart so that a zoomed one never shows its neighbour
static int place_all(int draw)
{
    int x = 0, y = 0, row = 0;
    for (int set = 0; set < SETS; set++) {
        for (int i = 0; i < data.sets[set].count; i++) {
            image *img = &data.sets[set].sprites[i];
            if (!data.sets[set].pixels[i]) {
                continue;
            }
            if (x + img->width + 2 > SHEET_WIDTH) {
                x = 0;
                y += row;
                row = 0;
            }
            img->atlas.id = data.sheet.atlas.id;
            img->atlas.x_offset = x;
            img->atlas.y_offset = y;
            for (int line = 0; draw && line < img->height; line++) {
                memcpy(&data.sheet_pixels[(y + line) * SHEET_WIDTH + x], &data.sets[set].pixels[i][line * img->width],
                    sizeof(color_t) * img->width);
            }
            x += img->width + 2;
            row = img->height + 2 > row ? img->height + 2 : row;
        }
    }
    return y + row;
}

static int make_sheet(void)
{
    if (data.sheet_pixels || data.failed) {
        return !data.failed;
    }
    int max_width = 0, max_height = 0;
    data.sheet.atlas.id = (ATLAS_UNPACKED_EXTRA_ASSET << IMAGE_ATLAS_BIT_OFFSET) | SHEET_ID;
    data.sheet.width = SHEET_WIDTH;
    data.sheet.height = place_all(0);
    graphics_renderer()->get_max_image_size(&max_width, &max_height);
    if (data.sheet.height > 0 && SHEET_WIDTH <= max_width && data.sheet.height <= max_height) {
        data.sheet_pixels = calloc((size_t) SHEET_WIDTH * data.sheet.height, sizeof(color_t));
    }
    data.failed = !data.sheet_pixels; // then they stay red
    if (data.sheet_pixels) {
        place_all(1);
    }
    return !data.failed;
}

static int draw_blue(int image_id, int x, int y, color_t color, float scale)
{
    for (int set = 0; set < SETS; set++) {
        int i = image_id - data.sets[set].first;
        if (i >= 0 && i < data.sets[set].count && data.sets[set].pixels[i] && make_sheet()) {
            graphics_renderer()->load_unpacked_image(&data.sheet, data.sheet_pixels); // does nothing while it is there
            graphics_renderer()->draw_image(&data.sets[set].sprites[i], x, y, color, scale);
            return 1;
        }
    }
    return 0;
}

int fork_attack_blue_draw(const figure *f, int x, int y, color_t color, float scale)
{
    return fork_features.opponent && f->type == FIGURE_ENEMY_CAESAR_LEGIONARY && fork_attack_get_kind(f->formation_id) &&
        draw_blue(f->image_id, x, y, color, scale);
}

int fork_attack_blue_flag(int formation_id, int image_id, int x, int y, float scale)
{
    return fork_features.opponent && !formation_get(formation_id)->is_legion && fork_attack_get_kind(formation_id) && draw_blue(image_id, x, y, COLOR_MASK_NONE, scale);
}
