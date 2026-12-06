#include "fork/oldcity_victory.h"

#include "city/victory.h"
#include "core/encoding.h"
#include "core/string.h"
#include "fork/empire_mode.h"
#include "fork/oldcity.h"
#include "fork/playlog.h"
#include "fork/text.h"
#include "game/campaign.h"
#include "graphics/color.h"
#include "graphics/graphics.h"
#include "graphics/panel.h"
#include "graphics/text.h"
#include "graphics/window.h"
#include "input/input.h"
#include "scenario/property.h"
#include "window/city.h"

#include <stdio.h>

#define LABEL_X 80
#define LABEL_WIDTH_BLOCKS 30
#define LABEL_WIDTH (LABEL_WIDTH_BLOCKS * 16)
#define LABEL_HEIGHT 20

static struct {
    int focused;
    int choice_focus;      /**< 1, 2: a governor; 3: back */
    char notice[120];      /**< why a keep failed */
    int recall;            /**< -1: keeping a won city; else the old city (active index) whose governor is recalled */
    int recall_back;       /**< after a recall: back to the window it came from (else to the city) */
} data = { .recall = -1 };

static const uint8_t *ascii(const char *text)
{
    const uint8_t *converted = string_from_ascii(text);
    return converted ? converted : string_from_ascii("?");
}

// Only in a campaign: there the promotion leads to a next mission, and the city comes along into it. A custom
// scenario's victory leads back to the menu, so there is nowhere for the city to go.
static int shown(void)
{
    return city_victory_state() == VICTORY_STATE_WON && game_campaign_is_active() && fork_oldcity_can_keep(0) &&
        !fork_empire_mode_active(); // in Empire mode the promotion itself asks for a governor
}

// The dialog's own "Accept promotion" button, in dialog coordinates (victory_dialog.c victory_buttons[0])
#define ACCEPT_X 80
#define ACCEPT_Y 240
#define ACCEPT_W 480
#define ACCEPT_H 20

/** Below the dialog's own choices: under "Continue governing" when it offers them, else under "Accept" */
static int label_y(void)
{
    return (!game_campaign_is_original() || scenario_campaign_rank() >= 2) ? 336 : 272;
}

void fork_victory_draw(void)
{
    if (!shown()) {
        data.focused = 0;
        return;
    }
    graphics_in_dialog();
    large_label_draw(LABEL_X, label_y(), LABEL_WIDTH_BLOCKS, data.focused);
    text_draw_centered(ascii("Accept, and leave a governor here"), LABEL_X, label_y() + 6,
        LABEL_WIDTH, FONT_NORMAL_GREEN, 0);
    graphics_reset_dialog();
}

static int inside(const mouse *m, int x, int y, int w, int h)
{
    return m->x >= x && m->x < x + w && m->y >= y && m->y < y + h;
}

// ---- Choosing the governor, in the victory dialog's own style ----

// Exactly over the victory dialog's own panel
#define PANEL_X 48
#define PANEL_Y 128
#define PANEL_W_BLOCKS 34
#define PANEL_H_BLOCKS 15

static int choice_y(int i)
{
    return PANEL_Y + 80 + i * 64;
}

static void draw_choice_background(void)
{
    window_draw_underlying_window();
    graphics_in_dialog();
    outer_panel_draw(PANEL_X, PANEL_Y, PANEL_W_BLOCKS, PANEL_H_BLOCKS);
    char line[160];
    char name[OLDCITY_NAME_LENGTH * 2] = "the city";
    const fork_oldcity *c = data.recall >= 0 ? fork_oldcity_at(data.recall) : 0;
    if (c) {
        snprintf(name, sizeof(name), "%s", c->name);
    } else if (scenario_name()[0]) {
        encoding_to_utf8(scenario_name(), name, sizeof(name), 0);
    }
    char title[OLDCITY_NAME_LENGTH * 2 + 20];
    snprintf(title, sizeof(title), "A governor for %s", name);
    fork_text_clean(title);
    text_draw_centered(ascii(title), PANEL_X, PANEL_Y + 16, PANEL_W_BLOCKS * 16, FONT_LARGE_BLACK, 0);
    if (c) {
        snprintf(line, sizeof(line), "Who shall replace %s? It costs %d Dn.", c->governor, OLDCITY_REPLACE_COST);
        fork_text_clean(line);
    } else {
        snprintf(line, sizeof(line), "Who shall govern it while you serve Caesar elsewhere?");
    }
    text_draw_centered(ascii(line), PANEL_X, PANEL_Y + 50, PANEL_W_BLOCKS * 16, FONT_NORMAL_BLACK, 0);
    char names[2][OLDCITY_GOVERNOR_LENGTH];
    int traits[2];
    fork_oldcity_candidates(names, traits);
    for (int i = 0; i < 2; i++) {
        static const char *SAYS[OLDCITY_TRAITS] = {
            "Builder: he builds much, and trusts to luck against fire.",
            "Cautious: he guards against every risk, and builds little.",
            "Greedy: he taxes hard, flatters Caesar, and pockets a share."
        };
        snprintf(line, sizeof(line), "%s", SAYS[traits[i]]);
        fork_text_clean(line);
        text_draw_centered(ascii(line), PANEL_X, choice_y(i) + 26, PANEL_W_BLOCKS * 16, FONT_NORMAL_BLACK, 0);
    }
    if (data.notice[0]) {
        text_draw_centered(ascii(data.notice), PANEL_X, choice_y(2) - 18, PANEL_W_BLOCKS * 16, FONT_NORMAL_BLACK,
            COLOR_FONT_RED);
    }
    graphics_reset_dialog();
}

static void draw_choice_foreground(void)
{
    graphics_in_dialog();
    char names[2][OLDCITY_GOVERNOR_LENGTH];
    int traits[2];
    fork_oldcity_candidates(names, traits);
    for (int i = 0; i < 2; i++) {
        large_label_draw(LABEL_X, choice_y(i), LABEL_WIDTH_BLOCKS, data.choice_focus == i + 1);
        char label[96];
        snprintf(label, sizeof(label), "%s", names[i]);
        fork_text_clean(label);
        text_draw_centered(ascii(label), LABEL_X, choice_y(i) + 6, LABEL_WIDTH, FONT_NORMAL_GREEN, 0);
    }
    large_label_draw(LABEL_X, choice_y(2), LABEL_WIDTH_BLOCKS, data.choice_focus == 3);
    text_draw_centered(ascii("Back"), LABEL_X, choice_y(2) + 6, LABEL_WIDTH, FONT_NORMAL_GREEN, 0);
    graphics_reset_dialog();
}

static void handle_choice_input(const mouse *m, const hotkeys *h)
{
    const mouse *md = mouse_in_dialog(m);
    data.choice_focus = 0;
    for (int i = 0; i < 3; i++) {
        if (inside(md, LABEL_X, choice_y(i), LABEL_WIDTH, LABEL_HEIGHT)) {
            data.choice_focus = i + 1;
        }
    }
    if (md->left.went_up && data.choice_focus) {
        if (data.choice_focus == 3) {
            window_go_back();
            return;
        }
        if (data.recall >= 0) {
            const char *why = fork_oldcity_recall(data.recall, data.choice_focus - 1);
            if (why) {
                snprintf(data.notice, sizeof(data.notice), "It cannot be done: %s.", why);
                fork_text_clean(data.notice);
                window_request_refresh();
            } else if (data.recall_back) {
                window_go_back(); // the empire map, with the new governor in its panel
            } else {
                window_city_show(); // from a letter: back to the city, where his letter waits
            }
            return;
        }
        const char *why = fork_oldcity_keep(data.choice_focus - 1);
        if (why) {
            snprintf(data.notice, sizeof(data.notice), "It cannot be done: %s.", why);
            fork_text_clean(data.notice);
            window_request_refresh();
            return;
        }
        window_city_show(); // as the dialog's own "Accept promotion" does: the mission ends from here
        return;
    }
    if (input_go_back_requested(m, h)) {
        window_go_back();
    }
}

void fork_victory_show_recall(int index, int back_to_previous)
{
    data.recall = index;
    data.recall_back = back_to_previous;
    data.choice_focus = 0;
    data.notice[0] = 0;
    window_type window = {
        WINDOW_FORK_OLDCITY,
        draw_choice_background,
        draw_choice_foreground,
        handle_choice_input
    };
    window_show(&window);
    fork_playlog_note("oldcity_choose_successor", 0, 0);
}

void fork_victory_show_choice(void)
{
    data.recall = -1;
    data.choice_focus = 0;
    data.notice[0] = 0;
    window_type window = {
        WINDOW_FORK_OLDCITY,
        draw_choice_background,
        draw_choice_foreground,
        handle_choice_input
    };
    window_show(&window);
    fork_playlog_note("oldcity_choose_governor", 0, 0);
}

/** Empire mode: every city you leave stays yours, so accepting the promotion means choosing its governor */
static int empire_accept(const mouse *m_dialog)
{
    if (city_victory_state() != VICTORY_STATE_WON || !game_campaign_is_active() || !fork_empire_mode_active() ||
        !m_dialog->left.went_up || !inside(m_dialog, ACCEPT_X, ACCEPT_Y, ACCEPT_W, ACCEPT_H)) {
        return 0;
    }
    if (fork_oldcity_can_keep(0)) {
        fork_victory_show_choice();
        return 1;
    }
    // as many old cities as he can govern: this one is given up, the others come along
    fork_oldcity_carry_list();
    fork_empire_mode_carry();
    fork_playlog_note("empire_city_left", 0, 0);
    return 0; // the dialog's own Accept goes on
}

int fork_victory_handle_input(const mouse *m_dialog)
{
    if (empire_accept(m_dialog)) {
        return 1;
    }
    if (!shown()) {
        data.focused = 0;
        return 0;
    }
    data.focused = inside(m_dialog, LABEL_X, label_y(), LABEL_WIDTH, LABEL_HEIGHT);
    if (data.focused && m_dialog->left.went_up) {
        fork_victory_show_choice();
        return 1;
    }
    return data.focused && m_dialog->left.went_down;
}
