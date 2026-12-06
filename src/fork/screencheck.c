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
    STEP_EMPIRE_WAIT,
    STEP_PROVINCES,
    STEP_PANEL,
    STEP_PANEL_GOODS,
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
                // Empire mode step 1: two more grown saves join as old cities
                fork_empire_mode_debug_set(1);
                static const char *MORE[] = { "Syracusae 03-12-26 21-43.svx", "Syracusae 03-12-26 21-25.svx" };
                for (int i = 0; i < 2; i++) {
                    const char *path = dir_get_file_at_location(MORE[i], PATH_LOCATION_SAVEGAME);
                    if (!path || fork_oldcity_debug_add(path, i + 1)) {
                        fail("a grown save could not be added as an old city");
                    }
                }
                next(STEP_EMPIRE_WAIT);
            }
            break;
        case STEP_EMPIRE_WAIT: {
            int placed = 1;
            for (int i = 0; i < fork_oldcity_count(); i++) {
                placed = placed && fork_oldcity_at(i)->home_x > 0;
            }
            if (data.frames == 2) {
                window_city_show();
            }
            if (placed && !fork_oldcity_debug_busy() && data.frames > 2) {
                window_empire_show();
                next(STEP_PROVINCES);
            } else if (elapsed_ms() > 120000) {
                fail("the old cities' first quarters did not come back");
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
                shot("11 empire map with three old cities as provinces");
                next(STEP_PANEL);
            }
            break;
        case STEP_PANEL:
            if (data.frames == 2 && !fork_empire_province_debug_select(0)) {
                fail("the province panel did not open");
            }
            if (ready()) {
                shot("12 province panel: tribute in denarii");
                next(STEP_PANEL_GOODS);
            }
            break;
        case STEP_PANEL_GOODS:
            if (data.frames == 2) {
                fork_oldcity_cycle_form(1);
                fork_oldcity_cycle_form(1); // normal, then heavy, then goods
                fork_oldcity_cycle_good(1);
                fork_empire_province_debug_select(1);
                window_invalidate();
            }
            if (ready()) {
                shot("13 province panel: goods once a year");
                next(STEP_GOODS_WAIT);
            }
            break;
        case STEP_GOODS_WAIT: {
            if (data.frames == 2) {
                window_city_show();
                fork_oldcity_debug_goods_now(1, 90);
                fork_oldcity_debug_quarter();
            }
            const fork_oldcity *c = fork_oldcity_at(1);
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
                shot("14 the governor's goods letter");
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
                shot("15 the victory dialog in Empire mode (Accept asks for a governor)");
                next(STEP_CAMPAIGNS);
            }
            break;
        case STEP_CAMPAIGNS:
            if (data.frames == 2) {
                city_victory_reset();
                window_select_campaign_show();
            }
            if (ready()) {
                shot("16 the campaign list with Caesar III: Empire");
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
