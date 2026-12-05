#include "fork/oldcity_ui.h"

#include "building/construction.h"
#include "core/string.h"
#include "fork/features.h"
#include "fork/oldcity.h"
#include "fork/playlog.h"
#include "fork/text.h"
#include "graphics/button.h"
#include "graphics/color.h"
#include "graphics/generic_button.h"
#include "graphics/graphics.h"
#include "graphics/panel.h"
#include "graphics/screen.h"
#include "graphics/text.h"
#include "graphics/window.h"
#include "input/input.h"

#include <stdio.h>
#include <string.h>

#define MARGIN 8
#define SPEND_METER_SPACE 32
#define CITY_BUTTON_X 504           /**< Right of the Holdings button (336 + 160 + 8) */
#define CITY_BUTTON_WIDTH 200
#define CITY_BUTTON_HEIGHT 26
#define PANEL_WIDTH_BLOCKS 44
#define PANEL_MIN_WIDTH_BLOCKS 38
#define PANEL_HEIGHT_BLOCKS 26
#define BUTTON_HEIGHT 24

enum { B_KEEP_A, B_KEEP_B, B_TRIBUTE, B_SEND, B_REPLACE, B_FUND, B_REFUSE, B_DETAILS, B_CLOSE, BUTTON_COUNT };

static void button_click(const generic_button *button);

static generic_button buttons[BUTTON_COUNT];

static struct {
    int focused;
    int visible;
    int width_blocks;
    int x;
    int y;
    unsigned int focus;
    int details;
    char notice[120];
} data;

static const uint8_t *ascii(const char *text)
{
    const uint8_t *converted = string_from_ascii(text);
    return converted ? converted : string_from_ascii("?");
}

/** Draws wrapped text; returns the height it took, in pixels */
static int line(const char *text, int x, int y, int width, font_t font, color_t color)
{
    char clean[600];
    snprintf(clean, sizeof(clean), "%s", text);
    fork_text_clean(clean);
    return text_draw_multiline(ascii(clean), x, y, width, 0, font, color);
}

static int panel_width(void)
{
    return data.width_blocks * BLOCK_SIZE;
}

static int panel_height(void)
{
    return PANEL_HEIGHT_BLOCKS * BLOCK_SIZE;
}

// ---- The city view's button ----

static int city_button_y(void)
{
    return screen_height() - MARGIN - SPEND_METER_SPACE - CITY_BUTTON_HEIGHT;
}

void fork_oldcity_draw_city_button(void)
{
    data.visible = fork_feature_holdings_v3();
    if (!data.visible) {
        return;
    }
    const fork_oldcity *c = fork_oldcity_get();
    int attention = fork_oldcity_needs_attention();
    char label[64];
    if (c) {
        snprintf(label, sizeof(label), "Old city: %s%s", c->name, attention ? " !" : "");
    } else {
        snprintf(label, sizeof(label), "Old city");
    }
    fork_text_clean(label);
    button_border_draw(CITY_BUTTON_X, city_button_y(), CITY_BUTTON_WIDTH, CITY_BUTTON_HEIGHT, data.focused);
    graphics_fill_rect(CITY_BUTTON_X + 1, city_button_y() + 1, CITY_BUTTON_WIDTH - 2, CITY_BUTTON_HEIGHT - 2,
        COLOR_BLACK);
    text_draw_centered_ellipsized(ascii(label), CITY_BUTTON_X + 4, city_button_y() + 7, CITY_BUTTON_WIDTH - 8,
        attention ? FONT_NORMAL_RED : FONT_NORMAL_WHITE, 0);
}

int fork_oldcity_handle_city_input(const mouse *m, const hotkeys *h)
{
    (void) h;
    if (!data.visible || building_construction_in_progress()) {
        data.focused = 0;
        return 0;
    }
    data.focused = m->x >= CITY_BUTTON_X && m->x < CITY_BUTTON_X + CITY_BUTTON_WIDTH &&
        m->y >= city_button_y() && m->y < city_button_y() + CITY_BUTTON_HEIGHT;
    if (data.focused && m->left.went_down) {
        return 1;
    }
    if (data.focused && m->left.went_up) {
        fork_oldcity_show_window();
        return 1;
    }
    return 0;
}

// ---- The window ----

static void place(int which, int x, int y, int width)
{
    generic_button *b = &buttons[which];
    b->x = x;
    b->y = y;
    b->width = width;
    b->height = BUTTON_HEIGHT;
    b->left_click_handler = button_click;
    b->parameter1 = which;
}

static void layout(void)
{
    data.width_blocks = (screen_width() - 16) / BLOCK_SIZE;
    if (data.width_blocks > PANEL_WIDTH_BLOCKS) {
        data.width_blocks = PANEL_WIDTH_BLOCKS;
    }
    if (data.width_blocks < PANEL_MIN_WIDTH_BLOCKS) {
        data.width_blocks = PANEL_MIN_WIDTH_BLOCKS;
    }
    data.x = (screen_width() - panel_width()) / 2;
    data.y = (screen_height() - panel_height()) / 2;
    if (data.x < 0) {
        data.x = 0;
    }
    if (data.y < 0) {
        data.y = 0;
    }
    int inner = panel_width() - 48;
    int third = (inner - 16) / 3;
    int bottom = panel_height() - 40;
    place(B_KEEP_A, 24, 196, inner);
    place(B_KEEP_B, 24, 226, inner);
    place(B_TRIBUTE, 24, bottom - 34, third);
    place(B_SEND, 24 + third + 8, bottom - 34, third);
    place(B_REPLACE, 24 + 2 * (third + 8), bottom - 34, third);
    place(B_FUND, 24, bottom - 68, 100);
    place(B_REFUSE, 24 + 108, bottom - 68, 100);
    place(B_DETAILS, 24, bottom, 120);
    place(B_CLOSE, panel_width() - 24 - 120, bottom, 120);
}

static int shown(int which)
{
    const fork_oldcity *c = fork_oldcity_get();
    switch (which) {
        case B_KEEP_A:
        case B_KEEP_B:
            return !c && fork_oldcity_can_keep(0);
        case B_TRIBUTE:
        case B_SEND:
        case B_REPLACE:
        case B_DETAILS:
            return c != 0;
        case B_FUND:
        case B_REFUSE:
            return c && c->ask_amount;
        default:
            return 1;
    }
}

static const char *mood_word(int mood)
{
    return mood >= 70 ? "happy" : mood >= 55 ? "content" : mood >= 45 ? "uneasy" : mood >= 20 ? "angry" : "in revolt";
}

static void label(int which, char *out, int size)
{
    const fork_oldcity *c = fork_oldcity_get();
    char names[2][OLDCITY_GOVERNOR_LENGTH];
    int traits[2];
    switch (which) {
        case B_KEEP_A:
        case B_KEEP_B:
            fork_oldcity_candidates(names, traits);
            snprintf(out, size, "Keep it, with %s (%s)", names[which - B_KEEP_A],
                oldcity_trait_name(traits[which - B_KEEP_A]));
            break;
        case B_TRIBUTE:
            snprintf(out, size, "Tribute: %s", fork_oldcity_tribute_name(c ? c->tribute : 1));
            break;
        case B_SEND:
            snprintf(out, size, "Send %d denarii", OLDCITY_FUND_AMOUNT);
            break;
        case B_REPLACE:
            snprintf(out, size, "New governor %d", OLDCITY_REPLACE_COST);
            break;
        case B_FUND:
            snprintf(out, size, "Fund %d", c ? c->ask_amount : 0);
            break;
        case B_REFUSE:
            snprintf(out, size, "Refuse");
            break;
        case B_DETAILS:
            snprintf(out, size, "%s", data.details ? "His letter" : "Details");
            break;
        default:
            snprintf(out, size, "Close");
            break;
    }
}

static void draw_background(void)
{
    window_draw_underlying_window();
    outer_panel_draw(data.x, data.y, data.width_blocks, PANEL_HEIGHT_BLOCKS);
    const fork_oldcity *c = fork_oldcity_get();
    int x = data.x + 24;
    int inner = panel_width() - 48;
    int y = data.y + 56;
    char text[600];
    if (!c) {
        text_draw_centered(ascii("Your old city"), data.x, data.y + 16, panel_width(), FONT_LARGE_BLACK, 0);
        const char *why = 0;
        fork_oldcity_can_keep(&why);
        y += line("Keep this city as a holding and found a new one. The game plays this city on in the "
            "background, a quarter at a time, run by the governor you choose. He sees what you would have seen there "
            "and acts as his nature bids; its tribute comes home each quarter, and he writes to you.",
            x, y, inner, FONT_NORMAL_BLACK, 0);
        y += 8;
        y += line("A builder grows the city and guards only against large risks. A cautious governor guards against "
            "everything, keeps gods and Caesar content and builds when rich. A greedy one taxes, builds what sells "
            "and keeps a tenth.",
            x, y, inner, FONT_NORMAL_BLACK, 0);
        if (why) {
            snprintf(text, sizeof(text), "Not now: %s.", why);
            line(text, x, data.y + 266, inner, FONT_NORMAL_BLACK, COLOR_FONT_RED);
        } else {
            line("Choosing keeps this city and opens the list of maps for your new one.", x, data.y + 266, inner,
                FONT_SMALL_PLAIN, 0);
        }
    } else {
        snprintf(text, sizeof(text), "%s, your old city", c->name);
        fork_text_clean(text);
        text_draw_centered_ellipsized(ascii(text), data.x + 16, data.y + 16, panel_width() - 32, FONT_LARGE_BLACK, 0);
        const holding_report *r = &c->last;
        char events[300], concerns[300];
        oldcity_plan_events(r, events, sizeof(events));
        oldcity_plan_concerns(r, concerns, sizeof(concerns));
        snprintf(text, sizeof(text), "From %s, your governor (%s, %s):", c->governor, oldcity_trait_name(c->trait),
            c->loyalty >= 60 ? "loyal" : c->loyalty >= 30 ? "cool" : "resentful");
        y += line(text, x, y, inner, FONT_NORMAL_BLACK, 0) + 6;
        if (!r->population) {
            y += line("\"I am taking stock of the city. My first report comes at the end of the quarter.\"", x, y,
                inner, FONT_NORMAL_BROWN, 0);
        } else if (!data.details) {
            // his letter: what he saw, what he did, in his words
            if (c->why[0]) {
                snprintf(text, sizeof(text), "\"%s\"", c->why);
                y += line(text, x, y, inner, FONT_LARGE_BROWN, 0) + 8;
            }
            snprintf(text, sizeof(text), "%s This quarter I %s.", events, c->last_did[0] ? c->last_did : "waited");
            y += line(text, x, y, inner, FONT_NORMAL_BLACK, 0) + 8;
            if (concerns[0]) {
                snprintf(text, sizeof(text), "What worries me: %s", concerns);
                y += line(text, x, y, inner, FONT_NORMAL_BLACK, 0) + 8;
            }
            if (c->outcome[0]) {
                y += line(c->outcome, x, y, inner, FONT_NORMAL_BLACK, COLOR_FONT_RED) + 8;
            }
            int change = c->prev_population ? r->population - c->prev_population : 0;
            snprintf(text, sizeof(text), "Since the last report: people %s%d, %d building%s lost, %d denarii of "
                "tribute.", change >= 0 ? "+" : "", change, r->burned, r->burned == 1 ? "" : "s", r->tribute);
            y += line(text, x, y, inner, FONT_NORMAL_BLACK, 0);
            if (c->kept_population) {
                char skim[80] = "";
                if (c->total_skimmed) {
                    snprintf(skim, sizeof(skim), " (he kept %d for himself)", c->total_skimmed);
                }
                snprintf(text, sizeof(text), "Since you left it: %d people, now %d; %d denarii of tribute home%s.",
                    c->kept_population, r->population, c->total_tribute, skim);
                y += line(text, x, y, inner, FONT_NORMAL_BLACK, 0);
            }
        } else {
            snprintf(text, sizeof(text), "%d people: %d in tents, %d in casae, %d in insulae and villas. They are %s "
                "(mood %d); health %d.", r->population, r->people[0], r->people[1], r->people[2] + r->people[3] +
                r->people[4], mood_word(r->mood), r->mood, r->health);
            y += line(text, x, y, inner, FONT_NORMAL_BLACK, 0);
            snprintf(text, sizeof(text), "%d%% of workers idle. Food for %d month%s. Treasury %d denarii, tax %d%%, "
                "wages %d (Rome %d). %d ruin%s.", r->unemployed_pct, r->food_months, r->food_months == 1 ? "" : "s",
                r->treasury, r->tax, r->wages, r->rome_wages, r->ruins, r->ruins == 1 ? "" : "s");
            y += line(text, x, y, inner, FONT_NORMAL_BLACK, 0);
            snprintf(text, sizeof(text), "At risk: %d buildings of fire, %d of collapse; %d people without a doctor. "
                "Caesar's favour %d.", r->fire_risk, r->collapse_risk, r->no_doctor, r->favor);
            y += line(text, x, y, inner, FONT_NORMAL_BLACK, 0);
            snprintf(text, sizeof(text), "Last quarter: spent %d, rebuilt %d ruins, %d buildings lost, taxes %d, "
                "tribute %d.", r->spent, r->repaired, r->burned, r->taxes, r->tribute);
            y += line(text, x, y, inner, FONT_NORMAL_BLACK, 0);
        }
        y += 8;
        if (c->frozen) {
            y += line("The background copy failed: the city waits, unchanged, until you load this save again.",
                x, y, inner, FONT_NORMAL_BLACK, COLOR_FONT_RED);
        } else if (c->danger_quarters) {
            snprintf(text, sizeof(text), "In danger: lost in %d quarter%s unless things change.",
                3 - c->danger_quarters, 3 - c->danger_quarters == 1 ? "" : "s");
            y += line(text, x, y, inner, FONT_NORMAL_BLACK, COLOR_FONT_RED);
        }
        if (c->fund_pending) {
            snprintf(text, sizeof(text), "%d denarii are on their way to him.", c->fund_pending);
            y += line(text, x, y, inner, FONT_NORMAL_BLACK, 0);
        }
        if (c->ask_amount) {
            snprintf(text, sizeof(text), "He asks for %d denarii.", c->ask_amount);
            line(text, x + 216, data.y + buttons[B_FUND].y + 6, inner - 216, FONT_NORMAL_BLACK, COLOR_FONT_RED);
        }
    }
    if (data.notice[0]) {
        line(data.notice, x, data.y + buttons[B_CLOSE].y + 6, inner - 132, FONT_NORMAL_BLACK, COLOR_FONT_RED);
    }
}

static void draw_foreground(void)
{
    for (int k = 0; k < BUTTON_COUNT; k++) {
        if (!shown(k)) {
            continue;
        }
        const generic_button *b = &buttons[k];
        char text[96];
        label(k, text, sizeof(text));
        fork_text_clean(text);
        button_border_draw(data.x + b->x, data.y + b->y, b->width, b->height, data.focus == (unsigned int) (k + 1));
        text_draw_centered_ellipsized(ascii(text), data.x + b->x + 4, data.y + b->y + 6, b->width - 8,
            FONT_NORMAL_BLACK, 0);
    }
}

static void button_click(const generic_button *button)
{
    int which = button->parameter1;
    if (!shown(which)) {
        return;
    }
    const char *why = 0;
    switch (which) {
        case B_KEEP_A:
        case B_KEEP_B:
            why = fork_oldcity_keep(which - B_KEEP_A);
            if (!why) {
                return; // the scenario list is open now
            }
            break;
        case B_TRIBUTE:
            why = fork_oldcity_cycle_tribute();
            break;
        case B_SEND:
            why = fork_oldcity_send_money();
            break;
        case B_REPLACE:
            why = fork_oldcity_replace_governor();
            break;
        case B_FUND:
            why = fork_oldcity_fund_request();
            break;
        case B_REFUSE:
            why = fork_oldcity_refuse_request();
            break;
        case B_DETAILS:
            data.details = !data.details;
            window_request_refresh();
            return;
        default:
            window_go_back();
            return;
    }
    snprintf(data.notice, sizeof(data.notice), "%s", why ? why : "");
    window_request_refresh();
}

static void handle_input(const mouse *m, const hotkeys *h)
{
    if (generic_buttons_handle_mouse(m, data.x, data.y, buttons, BUTTON_COUNT, &data.focus)) {
        return;
    }
    if (input_go_back_requested(m, h)) {
        window_go_back();
    }
}

void fork_oldcity_show_window(void)
{
    data.notice[0] = 0;
    data.focus = 0;
    data.details = 0;
    layout();
    window_type window = {
        WINDOW_FORK_OLDCITY,
        draw_background,
        draw_foreground,
        handle_input
    };
    window_show(&window);
    fork_playlog_note("oldcity_window", 0, 0);
}
