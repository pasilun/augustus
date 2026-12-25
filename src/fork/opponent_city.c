#include "fork/opponent_city.h"

#include "city/military.h"
#include "city/warning.h"
#include "core/dir.h"
#include "core/encoding.h"
#include "core/file.h"
#include "core/log.h"
#include "core/string.h"
#include "empire/city.h"
#include "empire/object.h"
#include "fork/conquest.h"
#include "fork/duel.h"
#include "fork/expedition.h"
#include "fork/expedition_state.h"
#include "fork/features.h"
#include "fork/opponent.h"
#include "fork/opponent_kept.h"
#include "fork/opponent_ledger.h"
#include "fork/opponent_lock.h"
#include "fork/opponent_mind.h"
#include "fork/opponent_state.h"
#include "fork/opponent_trade.h"
#include "fork/simulate.h"
#include "fork/spy.h"
#include "fork/visit.h"
#include "game/time.h"
#include "graphics/button.h"
#include "graphics/generic_button.h"
#include "graphics/text.h"
#include "graphics/window.h"
#include "window/popup_dialog.h"
#include "window/select_list.h"

#include <stdio.h>

#define TARRACO "Tarraco"
#define ATTACK_LEGIONS 3
#define PANEL_WIDTH 440 // as the button that opens a trade route
#define LEGIONS_WIDTH 300
#define SPY_WIDTH 230
#define TRADE_WIDTH 220
#define GAP 10
#define LOCK_WAIT_MS 3000 // the program has it only for moments

static int loaded; // his city doesn't belong to the player's game yet

static void button_click(const generic_button *button);
static void spy_click(const generic_button *button);
static void trade_click(const generic_button *button);

static generic_button panel_buttons[] = {
    { 0, 0, LEGIONS_WIDTH, 26, button_click },
    { 0, 0, SPY_WIDTH, 26, spy_click },
    { 0, 0, TRADE_WIDTH, 26, trade_click }
};
static unsigned int focus_button_id;

static struct {
    int x; // of the buttons' row
    int y;
    int chosen;
    fork_player_trade_choice choices[FORK_PLAYER_TRADE_CHOICES];
} trade_list;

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
    fork_opponent_turn_new(0);
    fork_opponent_ledger_cause("he comes");
    // the player's own city is written with this and read again
    if (!*fork_features.opponent_save || fork_visit_quietly(fork_features.opponent_save, keep_city) <= 0) {
        failed = 1;
        fork_opponent_city_state_reset();
        log_error("Opponent: his start save can't be read, he stays away:", fork_features.opponent_save, 0);
    }
}

void fork_opponent_city_on_loaded(void)
{
    loaded = 1;
}

static int take_lock(char *folder)
{
    char path[FILE_NAME_MAX];
    fork_visit_path("", folder);
    int taken = fork_opponent_lock_take(fork_visit_path(fork_opponent_city.file, path), LOCK_WAIT_MS);
    if (!taken) {
        log_error("Opponent: his city is in use, copied all the same", 0, 0);
    }
    return taken;
}

// a copy taken or put back
static void note_copy(const char *what, int number, int before, unsigned int from)
{
    char path[FILE_NAME_MAX], cause[60];
    snprintf(cause, sizeof(cause), "copy %d %s", number, what);
    fork_opponent_ledger_cause(cause);
    fork_visit_path(fork_opponent_city.file, path);
    fork_opponent_ledger_add(path, fork_opponent_city.months - fork_opponent_city.lived, before, fork_opponent_ledger_treasury(path), from);
}

static void go_back(void)
{
    loaded = 0;
    if (!*fork_opponent_city.file) {
        return;
    }
    char folder[FILE_NAME_MAX];
    int kept = fork_opponent_city.kept, taken = take_lock(folder);
    char path[FILE_NAME_MAX];
    int before = fork_opponent_ledger_treasury(fork_visit_path(fork_opponent_city.file, path));
    unsigned int from = fork_opponent_ledger_checksum(path);
    int back = fork_opponent_kept_restore(folder, fork_opponent_city.file, kept);
    if (back) {
        note_copy("back", back, before, from);
    }
    if (!back || back != kept) {
        fork_player_trade_forget_mark(); // it goes by the player's game: set or taken away in one of the next frames
    }
    fork_opponent_turn_new(back);
    if (!back) {
        log_info("Opponent: no copy of his city was kept with this game, it stays as it is", 0, 0);
    } else if (back != kept) {
        log_info("Opponent: the copy of his city kept with this game is gone, the oldest there is is used:", 0, back);
    }
    fork_visit_write_clock();
    if (taken) {
        fork_opponent_lock_release();
    }
}

void fork_opponent_city_on_saving(void)
{
    if (!fork_features.opponent || !*fork_opponent_city.file || fork_visit_active() || fork_simulate_requested() || loaded) {
        return;
    }
    char folder[FILE_NAME_MAX];
    int taken = take_lock(folder);
    fork_opponent_mind_read_orders(); // what he has ordered up to now is in the saved game
    fork_opponent_city.kept = fork_opponent_kept_keep(folder, fork_opponent_city.file);
    if (!fork_opponent_city.kept) {
        log_error("Opponent: no copy of his city could be kept with this game", 0, 0);
    } else {
        char path[FILE_NAME_MAX];
        fork_visit_path(fork_opponent_city.file, path);
        note_copy("kept", fork_opponent_city.kept, fork_opponent_ledger_treasury(path), fork_opponent_ledger_checksum(path));
    }
    if (taken) {
        fork_opponent_lock_release();
    }
}

void fork_opponent_city_on_frame(void)
{
    if (!fork_features.opponent || fork_visit_active() || fork_duel_rests() || !window_is(WINDOW_CITY)) {
        return;
    }
    if (loaded && !fork_duel_on()) { // in a duel only the autopilot loads, to take back what it tried
        go_back();
    }
    if (!*fork_opponent_city.file) {
        start();
        return;
    }
    fork_visit_write_clock(); // he has just come, or a game was loaded
    int after = fork_features.opponent_attack_after_months;
    static int tried = -1;
    if (!after || tried == game_time_total_months() || fork_opponent_city.attacked || fork_opponent_city.months < after) {
        return;
    }
    int sent = fork_opponent_attack(0, ATTACK_LEGIONS);
    if (sent > 0) {
        fork_opponent_city.attacked = 1;
    } else if (sent != FORK_OPPONENT_NOT_NOW) {
        tried = game_time_total_months(); // none of his legions can go: again next month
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
    if (fork_conquest_over()) {
        if (men) {
            snprintf(text, text_size, "This city is loyal to you. %d %s coming home: %d %s to go", men,
                plural(men, "soldier", "soldiers"), months, plural(months, "month", "months"));
        } else {
            snprintf(text, text_size, "This city is loyal to you");
        }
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

// The buttons' row: the legions' if there is one, the spy's and the trade's, all together in the middle. @return its left edge
static int lay_out(int x_min, int x_max, int legions)
{
    int spy = !fork_visit_active() && !fork_conquest_over(), width = fork_visit_active() ? PANEL_WIDTH : LEGIONS_WIDTH;
    panel_buttons[0].width = legions ? width : 0;
    panel_buttons[1].width = spy && fork_spy_can_send() ? SPY_WIDTH : 0;
    panel_buttons[1].x = legions ? LEGIONS_WIDTH + GAP : 0;
    panel_buttons[2].width = fork_player_trade_can_move() ? TRADE_WIDTH : 0;
    panel_buttons[2].x = panel_buttons[1].x + SPY_WIDTH + GAP;
    int all = (legions ? width : 0) + (spy ? SPY_WIDTH + GAP + TRADE_WIDTH : 0) + (legions && spy ? GAP : 0);
    return (x_min + x_max - all) / 2;
}

static void describe_spy(char *text, size_t size)
{
    int months = fork_opponent_spy.months_left;
    if (!fork_opponent_spy.away) {
        snprintf(text, size, "Send a spy: %d Dn", FORK_SPY_PRICE);
    } else if (months) {
        snprintf(text, size, "Your spy reports in %d %s", months, plural(months, "month", "months"));
    } else {
        snprintf(text, size, "Your spy reports any day");
    }
}

static void describe_trade(char *text, size_t size)
{
    static const char *names[] = { "Jan", "Feb", "Mar", "Apr", "May", "Jun", "Jul", "Aug", "Sep", "Oct", "Nov", "Dec" };
    int months = fork_player_trade_months_left();
    if (months) {
        int month = game_time_month() + months, year = game_time_year() + month / 12;
        snprintf(text, size, "Trade hurt until %s %d %s", names[month % 12], year < 0 ? -year : year, year < 0 ? "BC" : "AD");
    } else {
        snprintf(text, size, fork_player_trade_can_move() ? "Hurt his trade" : "His trade is free again");
    }
}

int fork_opponent_city_draw_panel(int city_id, int x_min, int x_max, int y_max)
{
    if (!is_his(city_id)) {
        return 0;
    }
    char text[200], label[100];
    describe(text, sizeof(text), label, sizeof(label));
    int x = lay_out(x_min, x_max, *label != 0);
    text_draw_centered(string_from_ascii(text), x_min, y_max - 71, x_max - x_min, FONT_NORMAL_GREEN, 0);
    if (*label) {
        button_border_draw(x, y_max - 49, panel_buttons[0].width, 26, focus_button_id == 1);
        text_draw_centered(string_from_ascii(label), x, y_max - 40, panel_buttons[0].width, FONT_NORMAL_GREEN, 0);
    }
    if (!fork_visit_active() && !fork_conquest_over()) {
        int trade_x = x + panel_buttons[2].x;
        if (panel_buttons[2].width) {
            button_border_draw(trade_x, y_max - 49, TRADE_WIDTH, 26, focus_button_id == 3);
        }
        describe_trade(text, sizeof(text));
        text_draw_centered(string_from_ascii(text), trade_x, y_max - 40, TRADE_WIDTH, FONT_NORMAL_GREEN, 0);
        x += panel_buttons[1].x;
        if (panel_buttons[1].width) {
            button_border_draw(x, y_max - 49, SPY_WIDTH, 26, focus_button_id == 2);
        }
        describe_spy(text, sizeof(text));
        text_draw_centered(string_from_ascii(text), x, y_max - 40, SPY_WIDTH, FONT_NORMAL_GREEN, 0);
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
    int x = lay_out(x_min, x_max, *label != 0);
    trade_list.x = x;
    trade_list.y = y_max - 49;
    return generic_buttons_handle_mouse(m, x, y_max - 49, panel_buttons, 3, &focus_button_id);
}

static void confirm_trade(int accepted, int checked)
{
    if (accepted) {
        const fork_opponent_trade_option *move = &trade_list.choices[trade_list.chosen].move;
        fork_player_trade_order(move->kind, move->route_id, move->resource);
    }
}

static void trade_chosen(int index)
{
    static char title[100], text[300]; // the window keeps the pointers
    const fork_player_trade_choice *choice = &trade_list.choices[index];
    trade_list.chosen = index;
    if (choice->move.kind == FORK_OPPONENT_TRADE_SQUEEZE) {
        snprintf(title, sizeof(title), "Squeeze his trade?");
        snprintf(text, sizeof(text), "%s takes %d Dn. In %d months it halves his trade in %s, for %d months.", choice->city,
            choice->move.price, FORK_OPPONENT_TRADE_NOTICE_MONTHS, choice->good, FORK_OPPONENT_TRADE_SQUEEZE_MONTHS);
    } else {
        snprintf(title, sizeof(title), "Block his trade?");
        snprintf(text, sizeof(text), "%s takes %d Dn. In %d months it stops all trade with him, for %d months.", choice->city,
            choice->move.price, FORK_OPPONENT_TRADE_NOTICE_MONTHS, FORK_OPPONENT_TRADE_BLOCKADE_MONTHS);
    }
    window_popup_dialog_show_confirmation(string_from_ascii(title), string_from_ascii(text), 0, confirm_trade);
}

static void trade_click(const generic_button *button)
{
    static char texts[FORK_PLAYER_TRADE_CHOICES][120]; // the list keeps the pointers
    static const uint8_t *items[FORK_PLAYER_TRADE_CHOICES];
    int count = fork_player_trade_choices(trade_list.choices);
    if (!count) {
        city_warning_show_custom(string_from_ascii("The merchants know of no trade of his"), NEW_WARNING_SLOT);
        return;
    }
    for (int i = 0; i < count; i++) {
        const fork_player_trade_choice *choice = &trade_list.choices[i];
        if (choice->move.kind == FORK_OPPONENT_TRADE_SQUEEZE) {
            snprintf(texts[i], sizeof(texts[i]), "Squeeze %s in %s: %d Dn", choice->good, choice->city, choice->move.price);
        } else {
            snprintf(texts[i], sizeof(texts[i]), "Block all trade with %s: %d Dn", choice->city, choice->move.price);
        }
        items[i] = string_from_ascii(texts[i]);
    }
    window_select_list_show_text(trade_list.x, trade_list.y, button, items, count, trade_chosen);
}

static void confirm_spy(int accepted, int checked)
{
    if (accepted) {
        fork_spy_send();
    }
}

static void spy_click(const generic_button *button)
{
    static char text[200]; // the window keeps the pointer
    snprintf(text, sizeof(text), "He costs %d Dn and reports in %d months, unless he is caught.", FORK_SPY_PRICE,
        FORK_OPPONENT_SPY_MONTHS);
    window_popup_dialog_show_confirmation(string_from_ascii("Send a spy?"), string_from_ascii(text), 0, confirm_spy);
}

static int raiding; // chosen in the list

static void confirm_send(int accepted, int checked)
{
    if (accepted) {
        if (raiding) {
            fork_expedition_start_raid(0);
        } else {
            fork_expedition_start(0);
        }
        city_military_update_totals(); // they don't count for Caesar any more
    }
}

static void confirm_home(int accepted, int checked)
{
    if (accepted) {
        fork_visit_home();
    }
}

static void purpose_chosen(int index)
{
    static char text[200]; // the window keeps the pointer
    int men = fork_expedition_marked_soldiers();
    raiding = index;
    snprintf(text, sizeof(text), "%d %s against your rival's %s. The march takes %d months each way.", men,
        plural(men, "soldier marches", "soldiers march"), raiding ? "warehouses" : "city", FORK_EXPEDITION_MARCH_MONTHS);
    window_popup_dialog_show_confirmation(string_from_ascii(raiding ? "Raid his stores?" : "Attack his city?"),
        string_from_ascii(text), 0, confirm_send);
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
        static const uint8_t *items[2];
        items[0] = string_from_ascii("Attack his city");
        items[1] = string_from_ascii("Raid his stores");
        window_select_list_show_text(trade_list.x, trade_list.y, button, items, 2, purpose_chosen);
    }
}
