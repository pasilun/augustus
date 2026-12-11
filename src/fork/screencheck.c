#include "fork/screencheck.h"

#include "city/message.h"
#include "core/dir.h"
#include "core/log.h"
#include "fork/emperor.h"
#include "fork/fork.h"
#include "fork/reply.h"
#include "fork/empire_mode.h"
#include "fork/empire_province.h"
#include "fork/oldcity.h"
#include "city/finance.h"
#include "core/encoding.h"
#include "game/campaign.h"
#include "game/campaign/mission.h"
#include "scenario/property.h"
#include "window/select_campaign.h"
#include "fork/features.h"
#include "fork/oldcity_victory.h"
#include "city/victory.h"
#include "window/message_dialog.h"
#include "window/victory_dialog.h"
#include "empire/empire.h"
#include "graphics/screen.h"
#include "window/empire.h"
#include "game/file.h"
#include "game/resource.h"
#include "game/time.h"
#include "graphics/screenshot.h"
#include "graphics/window.h"
#include "scenario/request.h"
#include "window/city.h"

#include <stdio.h>
#include <stdlib.h>
#include <time.h>

#define WAIT_MS 1200          /**< Screenshot names have a one-second resolution, so steps are apart */
#define AI_TIMEOUT_MS 20000

typedef enum {
    STEP_START = 0,
    STEP_CITY,
    STEP_REQUEST_CANNED,
    STEP_REQUEST_LETTER,
    STEP_REPLY,
    STEP_EMPIRE,
    STEP_VICTORY,
    STEP_CHOOSE,
    STEP_OLDCITY_WAIT,
    STEP_LETTER,
    STEP_GOVERNOR_REPLY,
    STEP_E_WIN,
    STEP_E_CHOOSE,
    STEP_E_NEXT,
    STEP_EMPIRE_WAIT,
    STEP_PROVINCES,
    STEP_HOME,
    STEP_PANEL,
    STEP_LIST,
    STEP_LIST_CLICK,
    STEP_PANEL_GOODS,
    STEP_REPORT_WAIT,
    STEP_REPORT_PANEL,
    STEP_REPORT_LETTER,
    STEP_RECALL,
    STEP_RECALL_LETTER,
    STEP_GOODS_WAIT,
    STEP_GOODS_LETTER,
    STEP_EMPIRE_VICTORY,
    STEP_CAMPAIGNS,
    STEP_DONE
} step;

static struct {
    int checked_env;
    const char *save;
    step step;
    long step_started;
    int frames;
    int request_id;
    int failures;
    int home_dx, home_dy;      /**< how far the map was scrolled to show the new home city */
    int quarters_before;       /**< the old city's quarters before the report step's quarter */
    int cityshot;
} data;

static long elapsed_ms(void)
{
    struct timespec now;
    clock_gettime(CLOCK_MONOTONIC, &now);
    return (long) (now.tv_sec * 1000 + now.tv_nsec / 1000000) - data.step_started;
}

static void next(step s)
{
    struct timespec now;
    clock_gettime(CLOCK_MONOTONIC, &now);
    data.step = s;
    data.step_started = (long) (now.tv_sec * 1000 + now.tv_nsec / 1000000);
    data.frames = 0;
}

static int ready(void)
{
    return data.frames > 5 && elapsed_ms() >= WAIT_MS;
}

static void shot(const char *what)
{
    printf("[fork screencheck] shot: %s (window %d)\n", what, window_get_id());
    fflush(stdout);
    graphics_save_screenshot(SCREENSHOT_DISPLAY);
}

static void fail(const char *what)
{
    printf("[fork screencheck] FAIL: %s\n", what);
    fflush(stdout);
    data.failures++;
}

static int start_request(void)
{
    int id = scenario_request_new();
    const scenario_request *created = id >= 0 ? scenario_request_get(id) : 0;
    if (!created) {
        return -1;
    }
    scenario_request request = *created;
    request.resource = RESOURCE_DENARII;
    request.amount.min = request.amount.max = 200;
    request.deadline_years = 1;
    scenario_request_update(&request);
    return scenario_request_force_start(id) ? id : -1;
}

static int request_letter_ready(void)
{
    int text_id = city_message_get_text_id(MESSAGE_CAESAR_REQUESTS_MONEY);
    int letter = fork_emperor_letter_for_message(0, text_id, game_time_year(), game_time_month(), data.request_id);
    return letter >= 0 && fork_emperor_can_reply(letter);
}

void fork_screencheck_on_frame(void)
{
    if (!data.checked_env) {
        data.checked_env = 1;
        data.save = getenv("FORK_SCREENCHECK");
        if (getenv("FORK_CITYSHOT")) { // one picture of the whole city, then quit (tools/test/look/cityshot.sh)
            data.save = getenv("FORK_CITYSHOT");
            data.cityshot = 1;
        }
        if (!data.save || !*data.save) {
            data.step = STEP_DONE;
            return;
        }
        next(STEP_START);
    }
    if (data.step == STEP_DONE) {
        return;
    }
    data.frames++;
    switch (data.step) {
        case STEP_START:
            if (data.frames < 3) {
                return; // let the main menu draw once
            }
            if (game_file_load_saved_game(dir_get_file_at_location(data.save, PATH_LOCATION_SAVEGAME)) !=
                FILE_LOAD_SUCCESS) {
                fail("load the save");
                fork_shutdown(); // flushes the AI request log
                exit(1);
            }
            window_city_show();
            next(STEP_CITY);
            break;
        case STEP_CITY:
            if (data.cityshot && ready()) {
                graphics_save_screenshot(SCREENSHOT_FULL_CITY);
                printf("[fork screencheck] cityshot done\n");
                fflush(stdout);
                fork_shutdown();
                exit(0);
            }
            if (ready()) {
                shot("01 city view: nothing drawn over the city");
                data.request_id = start_request();
                if (data.request_id < 0) {
                    fail("start a request");
                }
                next(STEP_REQUEST_CANNED);
            }
            break;
        case STEP_REQUEST_CANNED:
            if (ready()) {
                if (!window_is(WINDOW_MESSAGE_DIALOG)) {
                    fail("the request did not open as a pop-up");
                }
                shot("03 request pop-up (the game's text until his words arrive)");
                next(STEP_REQUEST_LETTER);
            }
            break;
        case STEP_REQUEST_LETTER:
            if (request_letter_ready() && ready()) {
                shot("04 request pop-up with his words and the Reply button");
                fork_reply_show();
                next(STEP_REPLY);
            } else if (elapsed_ms() > AI_TIMEOUT_MS) {
                fail("his words never reached the open pop-up");
                shot("04 request pop-up after waiting for his words");
                next(STEP_REPLY);
            }
            break;
        case STEP_REPLY:
            if (ready()) {
                shot("05 reply to the Emperor");
                window_empire_show();
                next(STEP_EMPIRE);
            }
            break;
        case STEP_EMPIRE:
            if (ready()) {
                shot("06 empire map");
                window_city_show();
                city_victory_force_win();
                city_victory_check(); // the game's own check turns the forced win into a won state
                window_victory_dialog_show();
                next(STEP_VICTORY);
            }
            break;
        case STEP_VICTORY:
            if (ready()) {
                shot("07 the victory dialog with 'leave this city to a governor'");
                fork_victory_show_choice();
                next(STEP_CHOOSE);
            }
            break;
        case STEP_CHOOSE:
            if (ready()) {
                if (!window_is(WINDOW_FORK_OLDCITY)) {
                    fail("the governor choice did not open");
                }
                shot("08 choosing a governor");
                city_victory_reset();
                window_city_show();
                if (fork_oldcity_debug_keep_here(OLDCITY_TRAIT_BUILDER) || fork_oldcity_debug_quarter()) {
                    fail("the city could not be kept as an old city");
                }
                next(STEP_OLDCITY_WAIT);
            }
            break;
        case STEP_OLDCITY_WAIT: {
            const fork_oldcity *c = fork_oldcity_get();
            if (c && !fork_oldcity_debug_busy() && c->quarters >= 1) {
                int letter = fork_oldcity_debug_last_letter();
                if (letter <= 0) {
                    fail("the governor wrote no letter");
                    next(STEP_GOVERNOR_REPLY);
                } else {
                    window_message_dialog_show_custom_message(letter, game_time_year(), game_time_month());
                    next(STEP_LETTER);
                }
            } else if (elapsed_ms() > 90000 || !c || c->frozen) {
                fail("the old city's first quarter did not come back");
                next(STEP_GOVERNOR_REPLY);
            }
            break;
        }
        case STEP_LETTER:
            if (ready()) {
                shot("09 the governor's first letter, with Reply");
                fork_reply_show();
                next(STEP_GOVERNOR_REPLY);
            }
            break;
        case STEP_GOVERNOR_REPLY:
            if (ready()) {
                shot("10 reply to the governor");
                next(STEP_E_WIN);
            }
            break;
        // Empire mode, as in play: Syracusae is won, kept with a governor, and the campaign's next mission starts
        case STEP_E_WIN:
            if (data.frames == 2) {
                fork_oldcity_debug_forget();
                if (game_file_load_saved_game(dir_get_file_at_location(data.save, PATH_LOCATION_SAVEGAME)) !=
                    FILE_LOAD_SUCCESS || !game_campaign_is_original()) {
                    fail("reload the campaign save");
                }
                fork_empire_mode_debug_set(1);
                window_city_show();
                city_victory_force_win();
                city_victory_check();
                window_victory_dialog_show();
            }
            if (ready()) {
                shot("11 Syracusae won in Empire mode");
                next(STEP_E_CHOOSE);
            }
            break;
        case STEP_E_CHOOSE:
            if (data.frames == 2) {
                fork_victory_show_choice(); // what Accept promotion opens in Empire mode
            }
            if (ready()) {
                shot("12 choosing the governor of Syracusae");
                next(STEP_E_NEXT);
            }
            break;
        case STEP_E_NEXT:
            if (data.frames == 2) {
                if (fork_oldcity_keep(0)) {
                    fail("Syracusae could not be kept");
                }
                city_victory_reset();
                int current = scenario_campaign_mission();
                const campaign_mission *m = campaign_mission_next(current);
                int id = m ? m->first_scenario : -1;
                const campaign_scenario *cs = id >= 0 ? campaign_mission_get_scenario(id) : 0;
                char was[64], name[96];
                encoding_to_utf8(scenario_name(), was, sizeof(was), 0);
                encoding_to_utf8(cs && cs->name ? cs->name : (const uint8_t *) "", name, sizeof(name), 0);
                printf("[fork screencheck] %s was scenario %d; the next mission is scenario %d (%s)\n", was, current,
                    id, name);
                scenario_set_campaign_mission(id);
                if (id < 0 || !game_campaign_load_scenario(id)) {
                    fail("the next mission did not start");
                }
                encoding_to_utf8(scenario_name(), name, sizeof(name), 0);
                printf("[fork screencheck] now playing %s; Empire mode %d; old cities %d\n", name,
                    fork_empire_mode_active(), fork_oldcity_count());
                if (!fork_empire_mode_active() || fork_oldcity_count() != 1) {
                    fail("Syracusae did not come along into the next mission");
                }
                window_city_show();
            }
            if (ready()) {
                shot("13 the next mission, Syracusae left to its governor");
                fork_oldcity_month_end(); // the new city's first month begins the old one
                next(STEP_EMPIRE_WAIT);
            }
            break;
        case STEP_EMPIRE_WAIT: {
            const fork_oldcity *c = fork_oldcity_at(0);
            if (c && c->home_x > 0 && !fork_oldcity_debug_busy()) {
                printf("[fork screencheck] %s plays on: %d people, at %d,%d on the empire map\n", c->name,
                    c->last.population, c->home_x, c->home_y);
                window_empire_show();
                next(STEP_PROVINCES);
            } else if (elapsed_ms() > 120000) {
                fail("the old city's first quarter did not come back");
                window_empire_show();
                next(STEP_PROVINCES);
            }
            break;
        }
        case STEP_PROVINCES:
            if (data.frames == 4) {
                // bring the first province to the middle of the map
                int x[OLDCITY_MAX], y[OLDCITY_MAX];
                if (fork_empire_province_debug_markers(x, y, OLDCITY_MAX) > 0) {
                    empire_scroll_map(x[0] - screen_width() / 4, y[0] - screen_height() * 2 / 5);
                    window_invalidate();
                }
            }
            if (ready()) {
                int x[OLDCITY_MAX], y[OLDCITY_MAX];
                int n = fork_empire_province_debug_markers(x, y, OLDCITY_MAX);
                printf("[fork screencheck] %d provinces on the map, the first at %d,%d\n", n, x[0], y[0]);
                if (n != fork_oldcity_count()) {
                    fail("not every old city is on the empire map");
                }
                shot("14 the next mission: its empire map, Syracusae a province");
                next(STEP_HOME);
            }
            break;
        case STEP_HOME:
            if (data.frames == 2) {
                int hx, hy, x[OLDCITY_MAX], y[OLDCITY_MAX];
                fork_empire_home_position(&hx, &hy);
                fork_empire_province_debug_markers(x, y, OLDCITY_MAX);
                const fork_oldcity *c = fork_oldcity_at(0);
                // from the province (on screen at x[0]) to the new home city, both in empire-map coordinates
                data.home_dx = hx - c->home_x - (screen_width() / 4 - x[0]) + 120;
                data.home_dy = hy - c->home_y;
                empire_scroll_map(data.home_dx, data.home_dy);
                printf("[fork screencheck] the new home city is at %d,%d on the empire map\n", hx, hy);
                window_invalidate();
            }
            if (ready()) {
                shot("14b the new home city on the same map");
                next(STEP_PANEL);
            }
            break;
        case STEP_PANEL:
            if (data.frames == 2) {
                empire_scroll_map(-data.home_dx, -data.home_dy); // back to Syracusae
                if (!fork_empire_province_debug_select(0)) {
                    fail("the province panel did not open");
                }
            }
            if (ready()) {
                shot("15 the Syracusae panel: tribute in denarii");
                next(STEP_LIST);
            }
            break;
        case STEP_LIST:
            if (data.frames == 2) {
                empire_clear_selected_object(); // no panel: the trade list alone, a province among the trade cities
                fork_empire_province_debug_select(-1);
                window_invalidate();
            }
            if (ready()) {
                shot("15a the empire window's trade list: Syracusae an entry beside the trade cities");
                next(STEP_LIST_CLICK);
            }
            break;
        case STEP_LIST_CLICK:
            if (data.frames == 2) {
                fork_empire_sidebar_click(0); // a click on its entry in the list
            }
            if (ready()) {
                shot("15b the province's panel, opened from the list");
                next(STEP_PANEL_GOODS);
            }
            break;
        case STEP_PANEL_GOODS:
            if (data.frames == 2) {
                fork_oldcity_cycle_form(0);
                fork_oldcity_cycle_form(0); // normal, then heavy, then goods
                fork_empire_province_debug_select(0);
                window_invalidate();
            }
            if (ready()) {
                shot("16 the Syracusae panel: goods once a year");
                next(STEP_REPORT_WAIT);
            }
            break;
        case STEP_REPORT_WAIT: {
            // a quarter with the governor building, then the panel's report on it
            if (data.frames == 2) {
                window_city_show();
                fork_oldcity_debug_quarter();
                data.quarters_before = fork_oldcity_at(0) ? fork_oldcity_at(0)->quarters : 0;
            }
            const fork_oldcity *c = fork_oldcity_at(0);
            if (data.frames > 2 && c && !fork_oldcity_debug_busy() && c->quarters > data.quarters_before) {
                window_empire_show();
                next(STEP_REPORT_PANEL);
            } else if (elapsed_ms() > 120000) {
                fail("the report quarter did not come back");
                next(STEP_REPORT_PANEL);
            }
            break;
        }
        case STEP_REPORT_PANEL:
            if (data.frames == 2) {
                fork_empire_province_debug_select(0);
                window_invalidate();
            }
            if (ready()) {
                shot("16a the province panel with the governor's report on his last quarter");
                next(STEP_REPORT_LETTER);
            }
            break;
        case STEP_REPORT_LETTER:
            if (data.frames == 2) {
                if (fork_oldcity_post_report(0)) {
                    fail("the Report button posted no letter");
                }
                window_message_dialog_show_custom_message(fork_oldcity_debug_last_letter(), game_time_year(),
                    game_time_month());
            }
            if (ready()) {
                shot("16a2 the letter the Report button posts, in his own voice");
                window_empire_show();
                next(STEP_RECALL);
            }
            break;
        case STEP_RECALL:
            if (data.frames == 2) {
                city_finance_process_console(1000);
                fork_victory_show_recall(0, 1); // what "Recall him" opens
            }
            if (ready()) {
                shot("16b recalling the governor of Syracusae: the choice of his successor");
                next(STEP_RECALL_LETTER);
            }
            break;
        case STEP_RECALL_LETTER:
            if (data.frames == 2) {
                if (fork_oldcity_recall(0, 1)) {
                    fail("the governor could not be recalled");
                }
                window_message_dialog_show_custom_message(fork_oldcity_debug_last_letter(), game_time_year(),
                    game_time_month());
            }
            if (ready()) {
                shot("16c the new governor introduces himself");
                next(STEP_GOODS_WAIT);
            }
            break;
        case STEP_GOODS_WAIT: {
            if (data.frames == 2) {
                window_city_show();
                fork_oldcity_debug_goods_now(0, 90);
                fork_oldcity_debug_quarter();
            }
            const fork_oldcity *c = fork_oldcity_at(0);
            if (data.frames > 2 && c && !fork_oldcity_debug_busy() && c->quarters % 4 == 0) {
                window_message_dialog_show_custom_message(fork_oldcity_debug_last_letter(), game_time_year(),
                    game_time_month());
                next(STEP_GOODS_LETTER);
            } else if (elapsed_ms() > 120000) {
                fail("the goods quarter did not come back");
                next(STEP_GOODS_LETTER);
            }
            break;
        }
        case STEP_GOODS_LETTER:
            if (ready()) {
                shot("17 the goods letter from Syracusae");
                next(STEP_EMPIRE_VICTORY);
            }
            break;
        case STEP_EMPIRE_VICTORY:
            if (data.frames == 2) {
                window_city_show();
                city_victory_force_win();
                city_victory_check();
                window_victory_dialog_show();
            }
            if (ready()) {
                shot("18 the next mission won: the victory dialog in Empire mode");
                next(STEP_CAMPAIGNS);
            }
            break;
        case STEP_CAMPAIGNS:
            if (data.frames == 2) {
                city_victory_reset();
                window_select_campaign_show();
                game_campaign_load(FORK_EMPIRE_CAMPAIGN_NAME); // as a click on the entry: its own description
            }
            if (ready()) {
                shot("19 the campaign list with Caesar III: Empire");
                printf("[fork screencheck] %s\n", data.failures ? "FAILED" : "DONE");
                fflush(stdout);
                fork_shutdown(); // flushes the AI request log, stops the background copy
                exit(data.failures ? 1 : 0);
            }
            break;
        default:
            break;
    }
}
