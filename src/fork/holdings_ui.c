#include "fork/holdings_ui.h"

#include "building/construction.h"
#include "empire/city.h"
#include "empire/empire.h"
#include "empire/object.h"
#include "fork/features.h"
#include "fork/holdings.h"
#include "fork/playlog.h"
#include "fork/text.h"
#include "core/string.h"
#include "game/resource.h"
#include "graphics/button.h"
#include "graphics/color.h"
#include "graphics/generic_button.h"
#include "graphics/graphics.h"
#include "graphics/panel.h"
#include "graphics/screen.h"
#include "graphics/text.h"
#include "graphics/window.h"
#include "input/input.h"
#include "scenario/empire.h"

#include <stdio.h>
#include <string.h>

#define MARGIN 8
#define CITY_BUTTON_X 336           /**< Right of the Citizens button, which widens to 320 while following */
#define CITY_BUTTON_WIDTH 160
#define CITY_BUTTON_HEIGHT 26
#define SPEND_METER_SPACE 32

#define PANEL_WIDTH_BLOCKS 44
#define PANEL_MIN_WIDTH_BLOCKS 38
#define HEADER_HEIGHT 56
#define ROW_HEIGHT 176
#define FOOTER_HEIGHT 52
#define BUTTON_HEIGHT 24
#define CLOSE_WIDTH 120

#define EMPIRE_BUTTON_WIDTH 240

enum { B_TRIBUTE, B_SHIP, B_ORDER, B_REPLACE, B_CHOICE_A, B_CHOICE_B, BUTTONS_PER_ROW };

static void button_row(const generic_button *button);
static void button_close(const generic_button *button);

static generic_button row_buttons[FORK_HOLDINGS_MAX * BUTTONS_PER_ROW];
static generic_button close_button[1];

static struct {
    struct {
        int focused;
        int visible;
    } city_button;
    struct {
        int visible;
        int focused;
        int x;
        int y;
    } empire_button;
    int rows;
    int width_blocks;
    int height_blocks;
    int x;
    int y;
    unsigned int focus_row_button;
    unsigned int focus_close;
    char notice[120];
} data;

static const uint8_t *ascii(const char *text)
{
    const uint8_t *converted = string_from_ascii(text);
    return converted ? converted : string_from_ascii("?");
}

static void draw_line(const char *text, int x, int y, int width, font_t font, color_t color)
{
    char clean[240];
    snprintf(clean, sizeof(clean), "%s", text);
    fork_text_clean(clean);
    text_draw_ellipsized(ascii(clean), x, y, width, font, color);
}

static const char *mood_word(int mood)
{
    return mood >= 70 ? "happy" : mood >= 55 ? "content" : mood >= 45 ? "uneasy" : mood >= 20 ? "angry" : "in revolt";
}

static const char *need_word(int percent)
{
    return percent >= 95 ? "good" : percent >= 60 ? "fair" : percent > 0 ? "lacking" : "none";
}

static int panel_width(void)
{
    return data.width_blocks * BLOCK_SIZE;
}

// ---- The city view's button ----

static int city_button_y(void)
{
    return screen_height() - MARGIN - SPEND_METER_SPACE - CITY_BUTTON_HEIGHT;
}

void fork_holdings_draw_city_button(void)
{
    data.city_button.visible = fork_feature_holdings();
    if (!data.city_button.visible) {
        return;
    }
    char label[48];
    int attention = 0;
    for (int i = 0; i < fork_holdings_count(); i++) {
        const fork_holding *h = fork_holdings_get(i);
        attention |= h->finding || h->request_building >= 0 || h->town.mood < 30;
    }
    snprintf(label, sizeof(label), "Holdings (%d)%s", fork_holdings_count(), attention ? " !" : "");
    button_border_draw(CITY_BUTTON_X, city_button_y(), CITY_BUTTON_WIDTH, CITY_BUTTON_HEIGHT, data.city_button.focused);
    graphics_fill_rect(CITY_BUTTON_X + 1, city_button_y() + 1, CITY_BUTTON_WIDTH - 2, CITY_BUTTON_HEIGHT - 2,
        COLOR_BLACK);
    text_draw_centered_ellipsized(ascii(label), CITY_BUTTON_X + 4, city_button_y() + 7, CITY_BUTTON_WIDTH - 8,
        attention ? FONT_NORMAL_RED : FONT_NORMAL_WHITE, 0);
}

int fork_holdings_handle_city_input(const mouse *m, const hotkeys *h)
{
    (void) h;
    if (!data.city_button.visible || building_construction_in_progress()) {
        data.city_button.focused = 0;
        return 0;
    }
    data.city_button.focused = m->x >= CITY_BUTTON_X && m->x < CITY_BUTTON_X + CITY_BUTTON_WIDTH &&
        m->y >= city_button_y() && m->y < city_button_y() + CITY_BUTTON_HEIGHT;
    if (data.city_button.focused && m->left.went_down) {
        return 1;
    }
    if (data.city_button.focused && m->left.went_up) {
        fork_holdings_show_panel();
        return 1;
    }
    return 0;
}

// ---- The panel ----

static void place(generic_button *b, int x, int y, int width, int row, int which)
{
    b->x = x;
    b->y = y;
    b->width = width;
    b->height = BUTTON_HEIGHT;
    b->left_click_handler = button_row;
    b->parameter1 = row;
    b->parameter2 = which;
}

static void layout(void)
{
    data.rows = fork_holdings_count();
    data.width_blocks = (screen_width() - 16) / BLOCK_SIZE;
    if (data.width_blocks > PANEL_WIDTH_BLOCKS) {
        data.width_blocks = PANEL_WIDTH_BLOCKS;
    }
    if (data.width_blocks < PANEL_MIN_WIDTH_BLOCKS) {
        data.width_blocks = PANEL_MIN_WIDTH_BLOCKS;
    }
    int height = HEADER_HEIGHT + (data.rows ? data.rows : 1) * ROW_HEIGHT + FOOTER_HEIGHT;
    data.height_blocks = (height + BLOCK_SIZE - 1) / BLOCK_SIZE;
    data.x = (screen_width() - panel_width()) / 2;
    data.y = (screen_height() - data.height_blocks * BLOCK_SIZE) / 2;
    if (data.x < 0) {
        data.x = 0;
    }
    if (data.y < 0) {
        data.y = 0;
    }
    int inner = panel_width() - 48;
    int quarter = (inner - 24) / 4;
    for (int r = 0; r < data.rows; r++) {
        int y = HEADER_HEIGHT + r * ROW_HEIGHT;
        generic_button *b = &row_buttons[r * BUTTONS_PER_ROW];
        for (int k = 0; k <= B_REPLACE; k++) {
            place(&b[k], 24 + k * (quarter + 8), y + 142, quarter, r, k);
        }
        place(&b[B_CHOICE_A], panel_width() - 24 - 2 * 90 - 8, y + 114, 90, r, B_CHOICE_A);
        place(&b[B_CHOICE_B], panel_width() - 24 - 90, y + 114, 90, r, B_CHOICE_B);
    }
    close_button[0].x = panel_width() - 24 - CLOSE_WIDTH;
    close_button[0].y = data.height_blocks * BLOCK_SIZE - 40;
    close_button[0].width = CLOSE_WIDTH;
    close_button[0].height = BUTTON_HEIGHT;
    close_button[0].left_click_handler = button_close;
}

/** Which choice a row offers: 0 none, 1 a finding (Pardon), 2 a request for money (Fund / Refuse) */
static int row_choice(const fork_holding *h)
{
    return h->finding ? 1 : h->request_building >= 0 ? 2 : 0;
}

static void draw_holding(const fork_holding *h, int index, int x, int y, int inner)
{
    const town_state *t = &h->town;
    town_report r;
    town_report_now(t, &h->tables, &r);
    int people = town_population(t);
    char name[FORK_HOLDING_CITY_NAME_LENGTH], line[260];
    fork_holdings_city_name(h, name, sizeof(name));
    snprintf(line, sizeof(line), "%s: %d people. Governor %s, %s, %s to you.", name, people, h->governor,
        town_trait_name(h->trait), t->loyalty >= 60 ? "loyal" : t->loyalty >= 30 ? "cool" : "resentful");
    draw_line(line, x, y + 4, inner, FONT_NORMAL_BLACK, 0);

    int pct[TOWN_TIERS];
    for (int i = 0; i < TOWN_TIERS; i++) {
        pct[i] = people > 0 ? (t->people[i] * 100 + people / 2) / people : 0;
    }
    snprintf(line, sizeof(line), "Homes: %d%% tents, %d%% casae, %d%% insulae, %d%% villas. People %s, %s.",
        pct[0], pct[1], pct[2], pct[3], mood_word(t->mood), t->last_change > 0 ? "more arriving" :
        t->last_change < 0 ? "some leaving" : people >= r.capacity ? "no room for more" : "steady");
    draw_line(line, x, y + 22, inner, FONT_NORMAL_BLACK, t->mood < 30 ? COLOR_FONT_RED : 0);

    int goods = 100;
    for (int g = 0; g < TOWN_GOODS; g++) {
        if (r.goods[g] < 99) {
            int have = r.goods[g] >= 1 ? 100 : 0;
            goods = have < goods ? have : goods;
        }
    }
    snprintf(line, sizeof(line), "Food %s, water %s, gods %s, fun %s, schools %s, goods %s.",
        r.food_months >= 3 ? "plenty" : r.food_months >= 1 ? "short" : "none", need_word(r.water),
        need_word(r.gods >= 2 ? r.religion : r.religion * 2 / 3), need_word(r.entertainment * 100 / 35),
        need_word(r.civic), goods >= 100 ? "enough" : "lacking");
    draw_line(line, x, y + 40, inner, FONT_NORMAL_BLACK, 0);

    snprintf(line, sizeof(line), "Workers: %s. Its treasury: %d denarii.", r.staffed >= 95 ? "every job filled" :
        r.staffed >= 70 ? "some jobs empty" : "many jobs empty", t->treasury);
    draw_line(line, x, y + 58, inner, FONT_SMALL_PLAIN, 0);

    if (t->project >= 0) {
        snprintf(line, sizeof(line), "Building %s, %d month%s left. %s", town_building_name(t->project),
            t->project_months, t->project_months == 1 ? "" : "s", h->why);
    } else if (fork_holdings_planning(index)) {
        snprintf(line, sizeof(line), "He is weighing this quarter's plan.");
    } else if (h->why[0]) {
        snprintf(line, sizeof(line), "%s", h->why);
    } else {
        snprintf(line, sizeof(line), "No project yet: he plans each quarter.");
    }
    draw_line(line, x, y + 76, inner, FONT_SMALL_PLAIN, 0);

    int loads = town_next_shipment(t, &h->tables);
    if (h->resource && t->shipping != TOWN_SHIP_NOTHING) {
        char goods[64];
        if (loads > 0) {
            snprintf(goods, sizeof(goods), "about %d load%s of %s", loads, loads == 1 ? "" : "s",
                fork_holdings_resource_name(h));
        } else {
            snprintf(goods, sizeof(goods), "no %s to spare yet", fork_holdings_resource_name(h));
        }
        snprintf(line, sizeof(line), "Next quarter (%d month%s): tribute, and %s.", t->months_to_quarter,
            t->months_to_quarter == 1 ? "" : "s", goods);
    } else {
        snprintf(line, sizeof(line), "Next quarter (%d month%s): tribute only.", t->months_to_quarter,
            t->months_to_quarter == 1 ? "" : "s");
    }
    draw_line(line, x, y + 94, inner, FONT_SMALL_PLAIN, 0);

    int choice = row_choice(h);
    int choice_width = inner - (choice ? 2 * 90 + 16 : 0);
    if (choice == 1) {
        snprintf(line, sizeof(line), "The procurator found %d denarii skimmed. Pardon (Caesar's trust falls), or "
            "a new governor.", h->finding);
        draw_line(line, x, y + 118, choice_width, FONT_SMALL_PLAIN, COLOR_FONT_RED);
    } else if (choice == 2) {
        snprintf(line, sizeof(line), "He asks %d denarii for %s.", h->request_cost,
            town_building_name(h->request_building));
        draw_line(line, x, y + 118, choice_width, FONT_SMALL_PLAIN, COLOR_FONT_RED);
    } else if (t->mood < 20) {
        snprintf(line, sizeof(line), "Close to revolt: lost in %d month%s unless its people are calmed.",
            3 - t->months_unrest, 3 - t->months_unrest == 1 ? "" : "s");
        draw_line(line, x, y + 118, inner, FONT_SMALL_PLAIN, COLOR_FONT_RED);
    }
}

static void draw_background(void)
{
    window_draw_underlying_window();
    outer_panel_draw(data.x, data.y, data.width_blocks, data.height_blocks);
    text_draw_centered(ascii("Your holdings"), data.x, data.y + 16, panel_width(), FONT_LARGE_BLACK, 0);
    int inner = panel_width() - 48;
    if (!data.rows) {
        draw_line("No holdings yet. Caesar grants a town about six months into your term, if he trusts you",
            data.x + 24, data.y + HEADER_HEIGHT, inner, FONT_NORMAL_BLACK, 0);
        draw_line("(trust 50 or more).", data.x + 24, data.y + HEADER_HEIGHT + 18, inner, FONT_NORMAL_BLACK, 0);
    }
    for (int r = 0; r < data.rows; r++) {
        const fork_holding *h = fork_holdings_get(r);
        if (!h) {
            continue;
        }
        int y = data.y + HEADER_HEIGHT + r * ROW_HEIGHT;
        if (r > 0) {
            graphics_fill_rect(data.x + 24, y - 4, inner, 1, COLOR_BLACK);
        }
        draw_holding(h, r, data.x + 24, y, inner);
    }
    if (data.notice[0]) {
        draw_line(data.notice, data.x + 24, data.y + data.height_blocks * BLOCK_SIZE - 34,
            panel_width() - 48 - CLOSE_WIDTH - 12, FONT_NORMAL_BLACK, COLOR_FONT_RED);
    }
}

static void button_label(const fork_holding *h, int which, char *out, int size)
{
    switch (which) {
        case B_TRIBUTE:
            snprintf(out, size, "Tribute: %s", town_tribute_name(h->town.tribute));
            break;
        case B_SHIP:
            snprintf(out, size, "Ship: %s", h->resource ? town_shipping_name(h->town.shipping) : "none");
            break;
        case B_ORDER:
            snprintf(out, size, "Order: %s", town_order_name(h->town.order));
            break;
        case B_REPLACE:
            snprintf(out, size, "New governor %d", FORK_HOLDING_REPLACE_COST);
            break;
        case B_CHOICE_A:
            snprintf(out, size, "%s", row_choice(h) == 1 ? "Pardon" : "Fund");
            break;
        default:
            snprintf(out, size, "Refuse");
            break;
    }
}

static int button_shown(const fork_holding *h, int which)
{
    if (which == B_CHOICE_A) {
        return row_choice(h) != 0;
    }
    if (which == B_CHOICE_B) {
        return row_choice(h) == 2;
    }
    return 1;
}

static void draw_foreground(void)
{
    for (int r = 0; r < data.rows; r++) {
        const fork_holding *h = fork_holdings_get(r);
        if (!h) {
            continue;
        }
        for (int k = 0; k < BUTTONS_PER_ROW; k++) {
            if (!button_shown(h, k)) {
                continue;
            }
            const generic_button *b = &row_buttons[r * BUTTONS_PER_ROW + k];
            char label[64];
            button_label(h, k, label, sizeof(label));
            fork_text_clean(label);
            button_border_draw(data.x + b->x, data.y + b->y, b->width, b->height,
                data.focus_row_button == (unsigned int) (r * BUTTONS_PER_ROW + k + 1));
            text_draw_centered_ellipsized(ascii(label), data.x + b->x + 4, data.y + b->y + 6, b->width - 8,
                FONT_NORMAL_BLACK, 0);
        }
    }
    const generic_button *close = &close_button[0];
    button_border_draw(data.x + close->x, data.y + close->y, close->width, close->height, data.focus_close);
    text_draw_centered(ascii("Close"), data.x + close->x, data.y + close->y + 6, close->width, FONT_NORMAL_BLACK, 0);
}

static void button_row(const generic_button *button)
{
    int r = button->parameter1;
    const fork_holding *h = fork_holdings_get(r);
    if (!h || !button_shown(h, button->parameter2)) {
        return;
    }
    const char *why = 0;
    switch (button->parameter2) {
        case B_TRIBUTE:
            why = fork_holdings_cycle_tribute(r);
            break;
        case B_SHIP:
            why = fork_holdings_cycle_shipping(r);
            break;
        case B_ORDER:
            why = fork_holdings_cycle_order(r);
            break;
        case B_REPLACE:
            why = fork_holdings_replace_governor(r);
            break;
        case B_CHOICE_A:
            why = row_choice(h) == 1 ? fork_holdings_pardon(r) : fork_holdings_fund(r);
            break;
        case B_CHOICE_B:
            why = fork_holdings_refuse(r);
            break;
    }
    snprintf(data.notice, sizeof(data.notice), "%s", why ? why : "");
    window_request_refresh();
}

static void button_close(const generic_button *button)
{
    (void) button;
    window_go_back();
}

static void handle_input(const mouse *m, const hotkeys *h)
{
    // Hidden buttons are skipped by button_row; generic buttons only see the rows on screen
    if (generic_buttons_handle_mouse(m, data.x, data.y, row_buttons, data.rows * BUTTONS_PER_ROW,
        &data.focus_row_button)) {
        return;
    }
    if (generic_buttons_handle_mouse(m, data.x, data.y, close_button, 1, &data.focus_close)) {
        return;
    }
    if (input_go_back_requested(m, h)) {
        window_go_back();
    }
}

void fork_holdings_show_panel(void)
{
    data.notice[0] = 0;
    layout();
    data.focus_row_button = 0;
    data.focus_close = 0;
    window_type window = {
        WINDOW_FORK_HOLDINGS,
        draw_background,
        draw_foreground,
        handle_input
    };
    window_show(&window);
    fork_playlog_note("holdings_panel", 0, 0);
}

// ---- The empire map ----

static int selected_city(void)
{
    unsigned int selected = empire_selected_object();
    if (!selected) {
        return -1;
    }
    const empire_object *obj = empire_object_get(selected - 1);
    if (!obj || obj->type != EMPIRE_OBJECT_CITY) {
        return -1;
    }
    return empire_city_get_for_object(obj->id);
}

void fork_holdings_draw_empire_markers(int x_offset, int y_offset)
{
    if (!fork_feature_holdings()) {
        return;
    }
    for (int i = 0; i < fork_holdings_count(); i++) {
        const fork_holding *h = fork_holdings_get(i);
        const empire_city *city = empire_city_get(h->city_id);
        const empire_object *obj = city ? empire_object_get(city->empire_object_id) : 0;
        if (!obj) {
            continue;
        }
        int x = x_offset + (scenario_empire_is_expanded() ? obj->expanded.x : obj->x);
        int y = y_offset + (scenario_empire_is_expanded() ? obj->expanded.y : obj->y);
        // A purple pennant above the city's top-left corner: the governor's colour
        graphics_fill_rect(x - 2, y - 14, 2, 16, COLOR_BLACK);
        graphics_fill_rect(x, y - 14, 14, 9, COLOR_BLACK);
        graphics_fill_rect(x + 1, y - 13, 12, 7, 0xff8e2ca8);
    }
}

void fork_holdings_draw_empire_foreground(int x_min, int x_max, int y_max)
{
    data.empire_button.visible = 0;
    if (!fork_feature_holdings()) {
        return;
    }
    int index = fork_holdings_index_of_city(selected_city());
    if (index < 0) {
        return;
    }
    const fork_holding *h = fork_holdings_get(index);
    char name[FORK_HOLDING_CITY_NAME_LENGTH], label[96];
    fork_holdings_city_name(h, name, sizeof(name));
    snprintf(label, sizeof(label), "Your holding: manage %s", name);
    fork_text_clean(label);
    data.empire_button.visible = 1;
    data.empire_button.x = (x_min + x_max - EMPIRE_BUTTON_WIDTH) / 2;
    data.empire_button.y = y_max - 120 - CITY_BUTTON_HEIGHT - 10; // above the bottom panel (120 high)
    button_border_draw(data.empire_button.x, data.empire_button.y, EMPIRE_BUTTON_WIDTH, CITY_BUTTON_HEIGHT,
        data.empire_button.focused);
    graphics_fill_rect(data.empire_button.x + 1, data.empire_button.y + 1, EMPIRE_BUTTON_WIDTH - 2,
        CITY_BUTTON_HEIGHT - 2, COLOR_BLACK);
    text_draw_centered_ellipsized(ascii(label), data.empire_button.x + 4, data.empire_button.y + 7,
        EMPIRE_BUTTON_WIDTH - 8, FONT_NORMAL_WHITE, 0);
}

int fork_holdings_handle_empire_input(const mouse *m, const hotkeys *h)
{
    (void) h;
    if (!data.empire_button.visible) {
        data.empire_button.focused = 0;
        return 0;
    }
    data.empire_button.focused = m->x >= data.empire_button.x && m->x < data.empire_button.x + EMPIRE_BUTTON_WIDTH &&
        m->y >= data.empire_button.y && m->y < data.empire_button.y + CITY_BUTTON_HEIGHT;
    if (data.empire_button.focused && m->left.went_down) {
        return 1;
    }
    if (data.empire_button.focused && m->left.went_up) {
        fork_holdings_show_panel();
        return 1;
    }
    return 0;
}
