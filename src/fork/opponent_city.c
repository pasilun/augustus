#include "fork/opponent_city.h"

#include "city/military.h"
#include "core/dir.h"
#include "core/encoding.h"
#include "core/log.h"
#include "core/string.h"
#include "empire/city.h"
#include "empire/object.h"
#include "fork/expedition.h"
#include "fork/expedition_state.h"
#include "fork/features.h"
#include "fork/opponent.h"
#include "fork/opponent_state.h"
#include "fork/simulate.h"
#include "fork/visit.h"
#include "graphics/button.h"
#include "graphics/generic_button.h"
#include "graphics/text.h"
#include "graphics/window.h"
#include "window/popup_dialog.h"

#include <stdio.h>

#define TARRACO "Tarraco"
#define ATTACK_LEGIONS 3
#define PANEL_WIDTH 440 // as the button that opens a trade route

static void button_click(const generic_button *button);

static generic_button panel_button = { 0, 0, PANEL_WIDTH, 26, button_click };
static unsigned int focus_button_id;

static int is_distant_roman(const empire_city *city)
{
    return city->in_use &&
        (city->type == EMPIRE_CITY_DISTANT_ROMAN || city->type == EMPIRE_CITY_VULNERABLE_ROMAN);
}

// Tarraco, unless it trades with the player: its panel has no room then. Else the nearest that doesn't trade
static int choose_city(void)
{
    const empire_object *own = 0;
    for (int i = 0; i < empire_object_count() && !own; i++) {
        int id = empire_object_get(i)->type == EMPIRE_OBJECT_CITY ? empire_city_get_for_object(i) : 0;
        own = id && empire_city_get(id)->type == EMPIRE_CITY_OURS ? empire_object_get(i) : 0;
    }
    int best = 0, shortest = 0;
    for (int i = 0; i < empire_object_count(); i++) {
        const empire_object *object = empire_object_get(i);
        int id = object->type == EMPIRE_OBJECT_CITY ? empire_city_get_for_object(i) : 0;
        if (!id || !is_distant_roman(empire_city_get(id))) {
            continue;
        }
        if (string_equals(empire_city_get_name(empire_city_get(id)), string_from_ascii(TARRACO))) {
            return id;
        }
        int x = object->x - (own ? own->x : 0), y = object->y - (own ? own->y : 0);
        if (!best || x * x + y * y < shortest) {
            best = id;
            shortest = x * x + y * y;
        }
    }
    return best;
}

static int keep_city(void)
{
    return 1; // his city is open and gets saved as this game's own copy
}

static void start(void)
{
    static int failed; // said once
    if (failed) {
        return;
    }
    int city_id = choose_city();
    if (!city_id) {
        failed = 1;
        log_error("Opponent: no Roman city on this empire map for him, he stays away", 0, 0);
        return;
    }
    fork_visit_new_city_file(fork_opponent_city.file, sizeof(fork_opponent_city.file));
    fork_opponent_city.city_id = city_id;
    // the player's own city is written with this and read again
    if (!*fork_features.opponent_save || fork_visit_quietly(fork_features.opponent_save, keep_city) <= 0) {
        failed = 1;
        fork_opponent_city_state_reset();
        log_error("Opponent: his start save can't be read, he stays away:", fork_features.opponent_save, 0);
    }
}

void fork_opponent_city_on_frame(void)
{
    if (!fork_features.opponent || fork_visit_active() || fork_simulate_requested() || !window_is(WINDOW_CITY)) {
        return;
    }
    if (!*fork_opponent_city.file) {
        start();
        return;
    }
    int after = fork_features.opponent_attack_after_months;
    if (!after || fork_opponent_city.attacked || fork_opponent_city.months < after) {
        return;
    }
    int sent = fork_opponent_attack(0, ATTACK_LEGIONS);
    if (sent > 0) {
        fork_opponent_city.attacked = 1;
    } else if (sent != FORK_OPPONENT_NOT_NOW) {
        fork_opponent_city.months--; // none of his legions can go: again next month
    }
}

void fork_opponent_city_on_month_end(void)
{
    if (*fork_opponent_city.file) {
        fork_opponent_city.months++;
    }
}

int fork_opponent_city_id(void)
{
    return *fork_opponent_city.file ? fork_opponent_city.city_id : 0;
}

const char *fork_opponent_city_name(void)
{
    static char name[100];
    int id = fork_opponent_city_id();
    if (!id) {
        return TARRACO;
    }
    encoding_to_utf8(empire_city_get_name(empire_city_get(id)), name, sizeof(name), 0);
    return name;
}

// During a visit the map is his own, and the city that is "ours" on it is the one the soldiers are in
static int is_his(int city_id)
{
    if (fork_visit_active()) {
        return city_id && empire_city_get(city_id)->type == EMPIRE_CITY_OURS;
    }
    return city_id && fork_features.opponent && city_id == fork_opponent_city_id();
}

static int count_away(void)
{
    int men = 0;
    for (int i = 0; i < fork_expedition.count; i++) {
        men += fork_expedition.legions[i].men;
    }
    return men;
}

static const char *plural(int number, const char *one, const char *many)
{
    return number == 1 ? one : many;
}

// what the panel says, and the button's text or an empty one
static void describe(char *text, size_t text_size, char *label, size_t label_size)
{
    int months = fork_expedition.months_left, men = fork_visit_active() ? fork_visit_soldiers() : count_away();
    *label = 0;
    if (fork_visit_active()) {
        snprintf(text, text_size, "%d of your soldiers %s fighting in your rival's city", men, plural(men, "is", "are"));
        snprintf(label, label_size, "Call the men home");
        return;
    }
    switch (fork_expedition.phase) {
        case FORK_EXPEDITION_OUT:
            snprintf(text, text_size, "Your rival's city. %d %s on the march: %d %s to go", men,
                plural(men, "soldier", "soldiers"), months, plural(months, "month", "months"));
            return;
        case FORK_EXPEDITION_ARRIVED:
            snprintf(text, text_size, "Your rival's city. Your legions stand before it");
            return;
        case FORK_EXPEDITION_HOMEWARD:
            snprintf(text, text_size, "Your rival's city. %d %s coming home: %d %s to go", men,
                plural(men, "soldier", "soldiers"), months, plural(months, "month", "months"));
            return;
    }
    men = fork_expedition_marked_soldiers();
    if (men) {
        snprintf(text, text_size, "This city is governed by your rival");
        snprintf(label, label_size, "Send the marked legions: %d %s", men, plural(men, "soldier", "soldiers"));
    } else {
        snprintf(text, text_size, "Governed by your rival. Mark legions at the military advisor");
    }
}

int fork_opponent_city_draw_panel(int city_id, int x_min, int x_max, int y_max)
{
    if (!is_his(city_id)) {
        return 0;
    }
    char text[200], label[100];
    describe(text, sizeof(text), label, sizeof(label));
    int x = (x_min + x_max - PANEL_WIDTH) / 2;
    text_draw_centered(string_from_ascii(text), x, y_max - (*label ? 71 : 46), PANEL_WIDTH, FONT_NORMAL_GREEN, 0);
    if (*label) {
        button_border_draw(x, y_max - 49, PANEL_WIDTH, 26, focus_button_id != 0);
        text_draw_centered(string_from_ascii(label), x, y_max - 40, PANEL_WIDTH, FONT_NORMAL_GREEN, 0);
    }
    return 1;
}

int fork_opponent_city_handle_mouse(const mouse *m, int city_id, int x_min, int x_max, int y_max)
{
    focus_button_id = 0;
    char text[200], label[100];
    if (!is_his(city_id)) {
        return 0;
    }
    describe(text, sizeof(text), label, sizeof(label));
    return *label && generic_buttons_handle_mouse(m, (x_min + x_max - PANEL_WIDTH) / 2, y_max - 49, &panel_button, 1,
        &focus_button_id);
}

static void confirm_send(int accepted, int checked)
{
    if (accepted) {
        fork_expedition_start(0);
        city_military_update_totals(); // they don't count for Caesar any more
    }
}

static void confirm_home(int accepted, int checked)
{
    if (accepted) {
        fork_visit_home();
    }
}

static void button_click(const generic_button *button)
{
    static char text[200]; // the window keeps the pointer
    if (fork_visit_active()) {
        int men = fork_visit_soldiers();
        snprintf(text, sizeof(text), "The battle ends, and %d %s home.", men, plural(men, "soldier marches", "soldiers march"));
        window_popup_dialog_show_confirmation(string_from_ascii("Call your men home?"), string_from_ascii(text), 0,
            confirm_home);
    } else {
        int men = fork_expedition_marked_soldiers();
        snprintf(text, sizeof(text), "%d %s against your rival's city. The march takes %d months each way.", men,
            plural(men, "soldier marches", "soldiers march"), FORK_EXPEDITION_MARCH_MONTHS);
        window_popup_dialog_show_confirmation(string_from_ascii("Send your legions?"), string_from_ascii(text), 0,
            confirm_send);
    }
}
