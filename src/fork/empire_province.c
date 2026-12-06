#include "fork/empire_province.h"

#include "core/image.h"
#include "core/string.h"
#include "core/time.h"
#include "empire/city.h"
#include "empire/empire.h"
#include "empire/object.h"
#include "fork/empire_mode.h"
#include "fork/features.h"
#include "fork/oldcity.h"
#include "fork/oldcity_plan.h"
#include "fork/oldcity_victory.h"
#include "graphics/graphics.h"
#include "fork/playlog.h"
#include "fork/text.h"
#include "game/resource.h"
#include "core/encoding.h"
#include "graphics/button.h"
#include "graphics/color.h"
#include "graphics/image.h"
#include "graphics/text.h"
#include "graphics/window.h"
#include "scenario/empire.h"

#include <stdio.h>

// Old cities as provinces on the empire map: a Roman city where the player's own city stood on that
// mission's map, and, when clicked, a panel in the bottom bar in the shape of a city's own: its name in the
// title, two lines about it, and its standing orders as buttons, like "Open trade route".

#define HIT_RADIUS 16
#define MARKER_SPACING 28
#define BUTTON_WIDTH 176
#define BUTTON_HEIGHT 20
#define BUTTON_GAP 36             /**< room for the good's picture beside "Goods" */
#define BOTTOM_PANEL 120

static struct {
    int x_offset, y_offset;          /**< where the map was last drawn */
    int x_min, x_max, y_max;         /**< the window, from the last foreground */
    int n;
    int index[OLDCITY_MAX];          /**< old city (active index) of each marker */
    int x[OLDCITY_MAX], y[OLDCITY_MAX];
    int selected;                    /**< active index of the province shown, -1: none */
    int hovered;                     /**< marker under the mouse, -1: none */
    int focus;                       /**< 1-3: a button under the mouse */
    char notice[120];
} data = { .selected = -1, .hovered = -1 };

static const uint8_t *ascii(const char *text)
{
    const uint8_t *converted = string_from_ascii(text);
    return converted ? converted : string_from_ascii("?");
}

static int shown(void)
{
    return fork_feature_empire_provinces() && fork_oldcity_count() > 0;
}

/** Every city already on this mission's map, so a province never sits on top of one */
static int taken_spots(int *tx, int *ty, int max)
{
    int n = 0;
    int expanded = scenario_empire_is_expanded();
    for (int i = 0; i < empire_city_get_array_size() && n < max; i++) {
        const empire_city *city = empire_city_get(i);
        if (!city || !city->in_use) {
            continue;
        }
        const empire_object *obj = empire_object_get(city->empire_object_id);
        if (!obj) {
            continue;
        }
        tx[n] = (expanded ? obj->expanded.x : obj->x) + obj->width / 2;
        ty[n] = (expanded ? obj->expanded.y : obj->y) + obj->height / 2;
        n++;
    }
    return n;
}

static void place(void)
{
    int want_x[OLDCITY_MAX], want_y[OLDCITY_MAX];
    data.n = 0;
    for (int i = 0; i < fork_oldcity_count(); i++) {
        const fork_oldcity *c = fork_oldcity_at(i);
        if (c && c->home_x >= 0 && c->home_y >= 0) {
            data.index[data.n] = i;
            want_x[data.n] = c->home_x;
            want_y[data.n] = c->home_y;
            data.n++;
        }
    }
    int tx[200], ty[200];
    int nt = taken_spots(tx, ty, 200);
    const image *img = image_get(image_group(GROUP_EMPIRE_CITY));
    int spacing = img && img->width > MARKER_SPACING ? img->width + 4 : MARKER_SPACING; // icons never overlap
    oldcity_place_markers(want_x, want_y, data.n, tx, ty, nt, spacing, data.x, data.y);
}

/** Draws an image with its top left at x, y on screen, at percent of its size (as the empire map does) */
static void draw_scaled(int image_id, int x, int y, color_t mask, int percent, int silhouette)
{
    float scale = 100.0f / percent;
    if (silhouette) {
        image_draw_silhouette(image_id, x * scale, y * scale, mask, scale);
    } else {
        image_draw(image_id, x * scale, y * scale, mask, scale);
    }
}

void fork_empire_province_draw_markers(int x_offset, int y_offset)
{
    data.x_offset = x_offset;
    data.y_offset = y_offset;
    if (!shown()) {
        data.n = 0;
        data.selected = -1;
        return;
    }
    place();
    // your own city's temple, with your eagle flag in green: still yours, told apart from the city you play. Like the
    // game's own cities: larger under the mouse, and outlined in gold and larger still when selected.
    int image_id = image_group(GROUP_EMPIRE_CITY);
    const image *img = image_get(image_id);
    int w = img ? img->width : 32;
    int h = img ? img->height : 32;
    int frames = img && img->animation && img->animation->num_sprites > 0 ? img->animation->num_sprites : 0;
    int flag = frames ? 1 + (int) (time_get_millis() / 160 % (unsigned int) frames) : 0;
    for (int i = 0; i < data.n; i++) {
        int selected = data.index[i] == data.selected;
        int percent = selected ? 130 : i == data.hovered ? 120 : 100;
        int cx = x_offset + data.x[i];
        int cy = y_offset + data.y[i];
        int x = cx - w * percent / 200;
        int y = cy - h * percent / 200;
        if (selected) {
            static const int OFFSETS[16][2] = { { 1, 0 }, { 0, 1 }, { -1, 0 }, { 0, -1 }, { 3, 0 }, { 0, 3 },
                { -3, 0 }, { 0, -3 }, { 1, 1 }, { -1, 1 }, { -1, -1 }, { 1, -1 }, { 3, 3 }, { -3, 3 }, { -3, -3 },
                { 3, -3 } };
            for (int k = 0; k < 16; k++) {
                draw_scaled(image_id, x + OFFSETS[k][0], y + OFFSETS[k][1], COLOR_MASK_ORANGE_GOLD, percent, 1);
            }
        }
        draw_scaled(image_id, x, y, COLOR_MASK_NONE, percent, 0);
        if (flag) {
            draw_scaled(image_id + flag, x + img->animation->sprite_offset_x * percent / 100,
                y + img->animation->sprite_offset_y * percent / 100, COLOR_MASK_GREEN, percent, 0);
        }
    }
}

// ---- The panel ----

static int button_x(int i)
{
    int total = 3 * BUTTON_WIDTH + 2 * BUTTON_GAP;
    return (data.x_min + data.x_max - total) / 2 + i * (BUTTON_WIDTH + BUTTON_GAP);
}

static int button_y(void)
{
    return data.y_max - 46;
}

static void good_name(int resource, char *out, int size)
{
    out[0] = 0;
    if (resource > RESOURCE_NONE && resource < RESOURCE_MAX) {
        encoding_to_utf8(resource_get_data(resource)->text, out, size, 0);
        for (char *c = out; *c; c++) {
            *c = (char) (*c >= 'A' && *c <= 'Z' ? *c - 'A' + 'a' : *c);
        }
    }
}

static void button_label(const fork_oldcity *c, int i, char *out, int size)
{
    static const char *TRIBUTE[] = { "light", "normal", "heavy" };
    char good[48];
    switch (i) {
        case 0:
            if (c->form == OLDCITY_FORM_DENARII) {
                snprintf(out, size, "Tribute: %s", TRIBUTE[c->tribute >= 0 && c->tribute < 3 ? c->tribute : 1]);
            } else {
                snprintf(out, size, "Tribute: %s", c->form == OLDCITY_FORM_GOODS ? "goods" : "none");
            }
            break;
        case 1:
            good_name(c->good, good, sizeof(good));
            snprintf(out, size, "Goods: %s", c->good ? good : "his choice");
            break;
        default:
            snprintf(out, size, "Recall him, %d Dn", OLDCITY_REPLACE_COST);
            break;
    }
}

static int button_shown(const fork_oldcity *c, int i)
{
    return i != 1 || c->form == OLDCITY_FORM_GOODS;
}

static void describe(const fork_oldcity *c, char *line1, char *line2, int size)
{
    static const char *TRAITS[] = { "a builder", "cautious", "greedy" };
    snprintf(line1, size, "Governor %s, %s, is %s towards you. %d people.", c->governor,
        TRAITS[c->trait >= 0 && c->trait < 3 ? c->trait : 0], oldcity_loyalty_word(c->loyalty), c->last.population);
    if (c->form == OLDCITY_FORM_DENARII) {
        static const int PERCENT[] = { 20, 40, 70 };
        snprintf(line2, size, "Sends %d%% of its taxes each quarter; %d Dn last quarter, %d Dn in all.",
            PERCENT[c->tribute >= 0 && c->tribute < 3 ? c->tribute : 1], c->last_tribute, c->total_tribute);
    } else if (c->form == OLDCITY_FORM_GOODS) {
        char good[48];
        good_name(c->good ? c->good : c->last.best_good, good, sizeof(good));
        int months = fork_oldcity_months_to_goods(data.selected);
        months = months < 0 ? 12 : months;
        int loads = fork_oldcity_goods_this_year(data.selected);
        int stock = c->good ? c->good_stock : c->last.best_good_loads;
        if (loads <= 0) {
            snprintf(line2, size, "Sends no %s: his warehouses are empty.", good[0] ? good : "goods");
        } else {
            snprintf(line2, size, "Sends %d %s of %s a year, next in about %d %s. %d in its warehouses.", loads,
                loads == 1 ? "load" : "loads", good[0] ? good : "goods", months, months == 1 ? "month" : "months",
                stock);
        }
    } else {
        snprintf(line2, size, "Sends nothing; its taxes stay in the city. %d Dn in its treasury.", c->last.treasury);
    }
    fork_text_clean(line1);
    fork_text_clean(line2);
}

int fork_empire_province_replaces_info(void)
{
    if (data.selected >= 0 && (!shown() || empire_selected_object() || !fork_oldcity_at(data.selected))) {
        data.selected = -1; // the player picked one of the map's own cities, or the old city is gone
    }
    return data.selected >= 0;
}

void fork_empire_province_draw_foreground(int x_min, int x_max, int y_max)
{
    data.x_min = x_min;
    data.x_max = x_max;
    data.y_max = y_max;
    if (!fork_empire_province_replaces_info()) {
        return;
    }
    const fork_oldcity *c = fork_oldcity_at(data.selected);
    int cx = (x_min + x_max) / 2;
    // the title, where the game writes a city's name
    char name[OLDCITY_NAME_LENGTH + 4];
    snprintf(name, sizeof(name), "%s", c->name);
    fork_text_clean(name);
    text_draw_centered(ascii(name), (x_min + x_max - 332) / 2 + 64, y_max - 118, 268, FONT_LARGE_BLACK, 0);
    char line1[200], line2[200];
    describe(c, line1, line2, sizeof(line1));
    if (data.notice[0]) {
        text_draw_centered(ascii(data.notice), cx - 300, y_max - 86, 600, FONT_NORMAL_GREEN, COLOR_FONT_RED);
    } else {
        text_draw_centered(ascii(line1), cx - 300, y_max - 86, 600, FONT_NORMAL_GREEN, 0);
    }
    text_draw_centered(ascii(line2), cx - 300, y_max - 69, 600, FONT_NORMAL_GREEN, 0);
    for (int i = 0; i < 3; i++) {
        if (!button_shown(c, i)) {
            continue;
        }
        char label[64];
        button_label(c, i, label, sizeof(label));
        fork_text_clean(label);
        button_border_draw(button_x(i), button_y(), BUTTON_WIDTH, BUTTON_HEIGHT, data.focus == i + 1);
        text_draw_centered(ascii(label), button_x(i), button_y() + 6, BUTTON_WIDTH, FONT_NORMAL_GREEN, 0);
        int good = c->good ? c->good : c->last.best_good;
        if (i == 1 && good > RESOURCE_NONE && good < RESOURCE_MAX) {
            // the good's picture beside its name, as on the game's trade panels
            int ix = button_x(i) + BUTTON_WIDTH + (BUTTON_GAP - 24) / 2;
            graphics_draw_inset_rect(ix - 1, button_y() - 3, 26, 26, COLOR_INSET_DARK, COLOR_INSET_LIGHT);
            image_draw(resource_get_data(good)->image.empire, ix, button_y() - 2, COLOR_MASK_NONE, SCALE_NONE);
        }
    }
}

static int on_map(const mouse *m)
{
    return m->y < data.y_max - BOTTOM_PANEL && m->x >= data.x_min && m->x < data.x_max;
}

int fork_empire_province_handle_input(const mouse *m, const hotkeys *h)
{
    (void) h;
    if (!shown()) {
        return 0;
    }
    int hovered = -1;
    for (int i = 0; i < data.n && on_map(m); i++) {
        int dx = m->x - (data.x_offset + data.x[i]);
        int dy = m->y - (data.y_offset + data.y[i]);
        if (dx * dx + dy * dy <= HIT_RADIUS * HIT_RADIUS) {
            hovered = i;
        }
    }
    if (hovered != data.hovered) {
        data.hovered = hovered;
        window_invalidate();
    }
    // a click on a marker shows its panel
    if (m->left.went_up && on_map(m)) {
        for (int i = 0; i < data.n; i++) {
            int dx = m->x - (data.x_offset + data.x[i]);
            int dy = m->y - (data.y_offset + data.y[i]);
            if (dx * dx + dy * dy <= HIT_RADIUS * HIT_RADIUS) {
                empire_clear_selected_object();
                data.selected = data.index[i];
                data.notice[0] = 0;
                fork_playlog_note("province_opened", 0, 0);
                window_invalidate();
                return 1;
            }
        }
        if (data.selected >= 0) {
            data.selected = -1; // elsewhere on the map: the game's own selection takes over
            window_invalidate();
        }
        return 0;
    }
    if (!fork_empire_province_replaces_info()) {
        data.focus = 0;
        return 0;
    }
    const fork_oldcity *c = fork_oldcity_at(data.selected);
    int focus = 0;
    for (int i = 0; i < 3; i++) {
        if (button_shown(c, i) && m->x >= button_x(i) && m->x < button_x(i) + BUTTON_WIDTH &&
            m->y >= button_y() && m->y < button_y() + BUTTON_HEIGHT) {
            focus = i + 1;
        }
    }
    if (focus != data.focus) {
        data.focus = focus;
        window_invalidate();
    }
    if (!focus || !m->left.went_up) {
        return focus && m->left.went_down;
    }
    if (focus == 3) {
        fork_victory_show_recall(data.selected, 1); // the choice of his successor; back here after
        return 1;
    }
    const char *why = focus == 1 ? fork_oldcity_cycle_form(data.selected) : fork_oldcity_cycle_good(data.selected);
    if (why) {
        snprintf(data.notice, sizeof(data.notice), "It cannot be done: %s.", why);
    } else {
        data.notice[0] = 0;
    }
    window_invalidate();
    return 1;
}

int fork_empire_province_debug_select(int index)
{
    if (!shown() || !fork_oldcity_at(index)) {
        return 0;
    }
    empire_clear_selected_object();
    data.selected = index;
    data.notice[0] = 0;
    return 1;
}

int fork_empire_province_debug_markers(int *x, int *y, int max)
{
    for (int i = 0; i < data.n && i < max; i++) {
        x[i] = data.x_offset + data.x[i];
        y[i] = data.y_offset + data.y[i];
    }
    return data.n;
}
