#include "fork/empire_province.h"

#include "core/image.h"
#include "core/string.h"
#include "core/time.h"
#include "empire/city.h"
#include "empire/empire.h"
#include "empire/object.h"
#include "fork/empire_mode.h"
#include "assets/assets.h"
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
#include "graphics/panel.h"
#include "graphics/text.h"
#include "graphics/window.h"
#include "scenario/empire.h"

#include "window/empire_sidebar_sort.h"

#include <stdio.h>
#include <string.h>

// Old cities as provinces on the empire map: a Roman city where the player's own city stood on that
// mission's map, and, when clicked, a panel in the bottom bar in the shape of a city's own: its name in the
// title, two lines about it, and its standing orders as buttons, like "Open trade route".

#define HIT_RADIUS 16
#define MARKER_SPACING 28
#define BUTTON_WIDTH 150
#define BUTTON_HEIGHT 20
#define BUTTON_GAP 34             /**< room for the good's picture beside "Goods" */
#define BOTTOM_PANEL 120
#define PANEL_LINES 3
#define PANEL_LINE_LENGTH 400
#define PANEL_CLAUSES 12
#define LINE_PITCH 14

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
    int notice_ok;                   /**< the notice is news, not a refusal */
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

/** The panel's buttons, left to right: what is shown (Goods only when goods are asked for) */
enum { BTN_TRIBUTE = 1, BTN_GOODS, BTN_REPORT, BTN_RECALL };

static int buttons_shown(const fork_oldcity *c, int *ids)
{
    int n = 0;
    ids[n++] = BTN_TRIBUTE;
    if (c->form == OLDCITY_FORM_GOODS) {
        ids[n++] = BTN_GOODS;
    }
    ids[n++] = BTN_REPORT;
    ids[n++] = BTN_RECALL;
    return n;
}

static int button_x(int slot, int count)
{
    int total = count * BUTTON_WIDTH + (count - 1) * BUTTON_GAP;
    return (data.x_min + data.x_max - total) / 2 + slot * (BUTTON_WIDTH + BUTTON_GAP);
}

static int button_y(void)
{
    return data.y_max - 42;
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

static void button_label(const fork_oldcity *c, int id, char *out, int size)
{
    static const char *TRIBUTE[] = { "light", "normal", "heavy" };
    char good[48];
    switch (id) {
        case BTN_TRIBUTE:
            if (c->form == OLDCITY_FORM_DENARII) {
                snprintf(out, size, "Tribute: %s", TRIBUTE[c->tribute >= 0 && c->tribute < 3 ? c->tribute : 1]);
            } else {
                snprintf(out, size, "Tribute: %s", c->form == OLDCITY_FORM_GOODS ? "goods" : "none");
            }
            break;
        case BTN_GOODS:
            good_name(c->good, good, sizeof(good));
            snprintf(out, size, "Goods: %s", c->good ? good : "his choice");
            break;
        case BTN_REPORT:
            snprintf(out, size, "Report");
            break;
        default:
            snprintf(out, size, "Recall him, %d Dn", OLDCITY_REPLACE_COST);
            break;
    }
}

/** What the panel says, as short sentences, most important first; the draw packs as many as fit in three lines */
static int describe(const fork_oldcity *c, char clauses[PANEL_CLAUSES][OLDCITY_CLAUSE_LENGTH])
{
    static const char *TRAITS[] = { "a builder", "cautious", "greedy" };
    int n = 0;
    snprintf(clauses[n++], OLDCITY_CLAUSE_LENGTH, "Governor %s, %s, is %s.", c->governor,
        TRAITS[c->trait >= 0 && c->trait < 3 ? c->trait : 0], oldcity_loyalty_word(c->loyalty));
    char summary[OLDCITY_CLAUSES][OLDCITY_CLAUSE_LENGTH];
    int count = c->last.population ? oldcity_plan_summary(&c->last, c->prev_population, c->total_built, summary) : 0;
    for (int i = 0; i < 3 && i < count; i++) { // people, treasury, what he has built
        snprintf(clauses[n++], OLDCITY_CLAUSE_LENGTH, "%s", summary[i]);
    }
    char tribute[OLDCITY_CLAUSE_LENGTH];
    if (c->form == OLDCITY_FORM_DENARII) {
        static const int PERCENT[] = { 20, 40, 70 };
        snprintf(tribute, OLDCITY_CLAUSE_LENGTH, "Sends %d%% of its taxes: %d Dn last quarter, %d Dn in all.",
            PERCENT[c->tribute >= 0 && c->tribute < 3 ? c->tribute : 1], c->last_tribute, c->total_tribute);
    } else if (c->form == OLDCITY_FORM_GOODS) {
        char good[48];
        good_name(c->good ? c->good : c->last.best_good, good, sizeof(good));
        int months = fork_oldcity_months_to_goods(data.selected);
        months = months < 0 ? 12 : months;
        int loads = fork_oldcity_goods_this_year(data.selected);
        int stock = c->good ? c->good_stock : c->last.best_good_loads;
        if (loads <= 0) {
            snprintf(tribute, OLDCITY_CLAUSE_LENGTH, "Sends no %s: his warehouses are empty.", good[0] ? good : "goods");
        } else {
            snprintf(tribute, OLDCITY_CLAUSE_LENGTH, "Sends %d %s of %s a year, next in about %d %s; %d in store.",
                loads, loads == 1 ? "load" : "loads", good[0] ? good : "goods", months,
                months == 1 ? "month" : "months", stock);
        }
    } else {
        snprintf(tribute, OLDCITY_CLAUSE_LENGTH, "Sends nothing; its taxes stay in the city.");
    }
    for (int i = 3; i < count; i++) { // his last quarter, his concerns, what it brought
        snprintf(clauses[n++], OLDCITY_CLAUSE_LENGTH, "%s", summary[i]);
    }
    snprintf(clauses[n++], OLDCITY_CLAUSE_LENGTH, "%s", tribute); // the trade list beside it shows this too: last
    for (int i = 0; i < n; i++) {
        fork_text_clean(clauses[i]);
    }
    return n;
}

/** Fits whole sentences into up to PANEL_LINES lines of `width` pixels; a sentence too long for a line is cut with "..." */
static void pack_lines(char clauses[PANEL_CLAUSES][OLDCITY_CLAUSE_LENGTH], int n, int width,
    char lines[PANEL_LINES][PANEL_LINE_LENGTH])
{
    int line = 0;
    for (int i = 0; i < PANEL_LINES; i++) {
        lines[i][0] = 0;
    }
    for (int i = 0; i < n && line < PANEL_LINES; i++) {
        char *c = clauses[i];
        char trial[PANEL_LINE_LENGTH];
        for (;;) {
            snprintf(trial, sizeof(trial), "%s%s%s", lines[line], lines[line][0] ? " " : "", c);
            if (text_get_width(ascii(trial), FONT_NORMAL_GREEN) <= width) {
                snprintf(lines[line], PANEL_LINE_LENGTH, "%s", trial);
                break;
            }
            if (lines[line][0]) {
                line++; // it starts the next line
                if (line >= PANEL_LINES) {
                    return;
                }
                continue;
            }
            // alone on a line and still too long: cut at a word
            size_t len = strlen(c);
            while (len > 4 && text_get_width(ascii(trial), FONT_NORMAL_GREEN) > width) {
                while (len > 4 && c[len - 1] != ' ') {
                    len--;
                }
                len = len > 4 ? len - 1 : len;
                snprintf(trial, sizeof(trial), "%.*s...", (int) len, c);
            }
            snprintf(lines[line], PANEL_LINE_LENGTH, "%s", trial);
            break;
        }
    }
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
    char clauses[PANEL_CLAUSES][OLDCITY_CLAUSE_LENGTH];
    char lines[PANEL_LINES][PANEL_LINE_LENGTH];
    int count = describe(c, clauses);
    int width = x_max - x_min - 120;
    pack_lines(clauses, count, width > 800 ? 800 : width, lines);
    for (int i = 0; i < PANEL_LINES; i++) {
        if (i == 0 && data.notice[0]) {
            text_draw_centered(ascii(data.notice), cx - 400, y_max - 87, 800, FONT_NORMAL_GREEN,
                data.notice_ok ? 0 : COLOR_FONT_RED);
        } else if (lines[i][0]) {
            text_draw_centered(ascii(lines[i]), cx - 400, y_max - 87 + i * LINE_PITCH, 800, FONT_NORMAL_GREEN, 0);
        }
    }
    int ids[4];
    int shown_count = buttons_shown(c, ids);
    for (int k = 0; k < shown_count; k++) {
        char label[64];
        button_label(c, ids[k], label, sizeof(label));
        fork_text_clean(label);
        int bx = button_x(k, shown_count);
        button_border_draw(bx, button_y(), BUTTON_WIDTH, BUTTON_HEIGHT, data.focus == ids[k]);
        text_draw_centered(ascii(label), bx, button_y() + 6, BUTTON_WIDTH, FONT_NORMAL_GREEN, 0);
        int good = c->good ? c->good : c->last.best_good;
        if (ids[k] == BTN_GOODS && good > RESOURCE_NONE && good < RESOURCE_MAX) {
            // the good's picture beside its name, as on the game's trade panels
            int ix = bx + BUTTON_WIDTH + (BUTTON_GAP - 24) / 2;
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
    int ids[4];
    int shown_count = buttons_shown(c, ids);
    int focus = 0;
    for (int k = 0; k < shown_count; k++) {
        int bx = button_x(k, shown_count);
        if (m->x >= bx && m->x < bx + BUTTON_WIDTH && m->y >= button_y() && m->y < button_y() + BUTTON_HEIGHT) {
            focus = ids[k];
        }
    }
    if (focus != data.focus) {
        data.focus = focus;
        window_invalidate();
    }
    if (!focus || !m->left.went_up) {
        return focus && m->left.went_down;
    }
    if (focus == BTN_RECALL) {
        fork_victory_show_recall(data.selected, 1); // the choice of his successor; back here after
        return 1;
    }
    const char *why = focus == BTN_TRIBUTE ? fork_oldcity_cycle_form(data.selected) :
        focus == BTN_GOODS ? fork_oldcity_cycle_good(data.selected) : fork_oldcity_post_report(data.selected);
    data.notice_ok = 0;
    if (why) {
        snprintf(data.notice, sizeof(data.notice), "It cannot be done: %s.", why);
    } else {
        data.notice[0] = 0;
        if (focus == BTN_REPORT) {
            data.notice_ok = 1;
            snprintf(data.notice, sizeof(data.notice), "His letter waits in your message list.");
        }
    }
    window_invalidate();
    return 1;
}

int fork_empire_province_debug_select(int index)
{
    if (index < 0) {
        data.selected = -1; // closes the panel
        return 1;
    }
    if (!shown() || !fork_oldcity_at(index)) {
        return 0;
    }
    empire_clear_selected_object();
    data.selected = index;
    data.notice[0] = 0;
    return 1;
}

// ---- The trade list ----

/** The good he sends you: his choice, or what he holds most of; 0 when he sends denarii or nothing */
static int sends_good(const fork_oldcity *c)
{
    return c->form == OLDCITY_FORM_GOODS ? (c->good ? c->good : c->last.best_good) : 0;
}

int fork_empire_sidebar_count(void)
{
    return shown() ? fork_oldcity_count() : 0;
}

int fork_empire_sidebar_matches(int i)
{
    const fork_oldcity *c = fork_oldcity_at(i);
    if (!c) {
        return 0;
    }
    int f = window_empire_sidebar_sort_get_current_filtering();
    return oldcity_sidebar_matches(f & (FILTER_BY_OPEN | FILTER_BY_CLOSED | FILTER_BY_LAND | FILTER_BY_SEA),
        f & FILTER_BY_RESOURCE, f & FILTER_BY_RESOURCE_SELL, f & FILTER_BY_RESOURCE_BUY,
        window_empire_sidebar_sort_get_selected_filter_resource(), sends_good(c));
}

int fork_empire_sidebar_compare(int by_name, int reversed, int city_a, int prov_a, int city_b, int prov_b)
{
    char name_a[64], name_b[64];
    for (int k = 0; k < 2; k++) {
        int prov = k ? prov_b : prov_a;
        int id = k ? city_b : city_a;
        char *out = k ? name_b : name_a;
        const fork_oldcity *c = prov ? fork_oldcity_at(prov - 1) : 0;
        const empire_city *t = !prov ? empire_city_get(id) : 0;
        snprintf(out, 64, "%s", c ? c->name : t ? (const char *) empire_city_get_name(t) : "");
    }
    int result = oldcity_sidebar_compare(by_name, name_a, prov_a, name_b, prov_b);
    return reversed ? -result : result;
}

#define ENTRY_HEIGHT 120
#define ROW_FIRST 52
#define ROW_GAP 26
#define LABEL_X 10
#define VALUE_GAP 8
#define ICON_BOX 26
#define BADGE_MARGIN 5
#define BLOCK 16

void fork_empire_sidebar_draw(int i, int x, int y, int width, int height, int focused)
{
    const fork_oldcity *c = fork_oldcity_at(i);
    if (!c) {
        return;
    }
    // the same panel, shade and gold outline as a trade city's entry
    inner_panel_draw_colored(x + 3, y, width, height, COLOR_MASK_NONE);
    if (focused) {
        graphics_shade_rect(x, y, width, height, 2);
    }
    if (data.selected == i && fork_empire_province_replaces_info()) {
        button_border_draw(x, y, width, height, 1);
    }
    int ex = x + 3;
    int offset = height > ENTRY_HEIGHT ? (height - ENTRY_HEIGHT) / 2 : 0;
    // the name banner, and in the ship's place the player's own eagle flag over the temple
    int badge = assets_get_image_id("UI", "Empire_sidebar_city_badge");
    int badge_width = image_get(badge)->width;
    image_draw(badge, ex + BADGE_MARGIN, y + BADGE_MARGIN, COLOR_MASK_NONE, SCALE_NONE);
    char name[OLDCITY_NAME_LENGTH + 4];
    snprintf(name, sizeof(name), "%s", c->name);
    fork_text_clean(name);
    text_draw_centered_ellipsized(ascii(name), ex + BADGE_MARGIN + 8, y + 9, 262 - 8, FONT_LARGE_BLACK, 0);
    int temple = image_group(GROUP_EMPIRE_CITY);
    const image *img = image_get(temple);
    int icon_x = ex + badge_width + BLOCK + BADGE_MARGIN;
    if (img && icon_x + 34 <= ex + width) {
        int percent = 80;
        int tx = icon_x + 17 - (img->width * percent / 100) / 2;
        int ty = y + 9 + 13 - (img->height * percent / 100) / 2;
        draw_scaled(temple, tx, ty, COLOR_MASK_NONE, percent, 0);
        if (img->animation && img->animation->num_sprites > 0) {
            draw_scaled(temple + 1, tx + img->animation->sprite_offset_x * percent / 100,
                ty + img->animation->sprite_offset_y * percent / 100, COLOR_MASK_GREEN, percent, 0);
        }
    }
    // two rows like "Sold" and "Bought": the tribute level, and what it sent
    static const char *TRIBUTE[] = { "light", "normal", "heavy" };
    int row1 = y + ROW_FIRST + offset + 6;
    int row2 = row1 + ROW_GAP;
    int good = sends_good(c);
    const char *level = c->form == OLDCITY_FORM_GOODS ? "goods" : c->form == OLDCITY_FORM_DENARII ?
        TRIBUTE[c->tribute >= 0 && c->tribute < 3 ? c->tribute : 1] : "none";
    int lx = ex + LABEL_X;
    int w = text_draw(ascii("Tribute"), lx, row1, FONT_NORMAL_GREEN, 0);
    text_draw(ascii(level), lx + w + VALUE_GAP, row1, FONT_NORMAL_GREEN, 0);
    w = text_draw(ascii("Sends"), lx, row2, FONT_NORMAL_GREEN, 0);
    char text[64];
    int vx = lx + w + VALUE_GAP;
    if (c->form == OLDCITY_FORM_GOODS && good > RESOURCE_NONE && good < RESOURCE_MAX) {
        int loads = fork_oldcity_goods_this_year(i);
        graphics_draw_inset_rect(vx - 1, row2 - 10, ICON_BOX, ICON_BOX, COLOR_INSET_DARK, COLOR_INSET_LIGHT);
        image_draw(resource_get_data(good)->image.empire, vx, row2 - 9, COLOR_MASK_NONE, SCALE_NONE);
        snprintf(text, sizeof(text), "%d %s a year", loads, loads == 1 ? "load" : "loads");
        text_draw(ascii(text), vx + ICON_BOX + VALUE_GAP, row2, FONT_NORMAL_GREEN, 0);
    } else if (c->form == OLDCITY_FORM_DENARII) {
        snprintf(text, sizeof(text), "%d Dn last quarter", c->last_tribute);
        text_draw(ascii(text), vx, row2, FONT_NORMAL_GREEN, 0);
    } else {
        text_draw(ascii("nothing"), vx, row2, FONT_NORMAL_GREEN, 0);
    }
}

void fork_empire_sidebar_click(int i)
{
    if (fork_empire_province_debug_select(i)) {
        fork_playlog_note("province_opened", 0, 0);
        window_invalidate();
    }
}

int fork_empire_province_debug_markers(int *x, int *y, int max)
{
    for (int i = 0; i < data.n && i < max; i++) {
        x[i] = data.x_offset + data.x[i];
        y[i] = data.y_offset + data.y[i];
    }
    return data.n;
}
