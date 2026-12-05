#include "fork/screencheck.h"

#include "city/message.h"
#include "core/dir.h"
#include "core/log.h"
#include "fork/citizen_finder.h"
#include "fork/citizens.h"
#include "fork/emperor.h"
#include "fork/fork.h"
#include "fork/reply.h"
#include "fork/holdings.h"
#include "fork/oldcity.h"
#include "fork/features.h"
#include "fork/oldcity_victory.h"
#include "city/victory.h"
#include "figure/figure.h"
#include "window/building_info.h"
#include "window/message_dialog.h"
#include "window/victory_dialog.h"
#include "empire/city.h"
#include "empire/empire.h"
#include "empire/object.h"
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
    STEP_WALKER,
    STEP_REQUEST_CANNED,
    STEP_REQUEST_LETTER,
    STEP_REPLY,
    STEP_EMPIRE,
    STEP_VICTORY,
    STEP_CHOOSE,
    STEP_OLDCITY_WAIT,
    STEP_LETTER,
    STEP_GOVERNOR_REPLY,
    STEP_DONE
} step;

static struct {
    int checked_env;
    const char *save;
    step step;
    long step_started;
    int frames;
    int request_id;
    int walker;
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
                int walker = 0;
                for (int i = 0; i < fork_citizens_count() && !walker; i++) {
                    walker = fork_finder_walker(fork_citizens_get(i));
                }
                if (walker) {
                    window_building_info_show(figure_get(walker)->grid_offset);
                    data.walker = walker;
                } else {
                    fail("no notable citizen is out walking");
                }
                next(STEP_WALKER);
            }
            break;
        case STEP_WALKER:
            if (ready()) {
                shot("02 the game's walker info window, for a notable citizen");
                window_city_show();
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
                // Holdings v2 (off by default): one granted town, seen on the empire map
                fork_features_set_holdings(1);
                window_city_show();
                if (!fork_holdings_count() && fork_holdings_debug_grant()) {
                    fail("grant a holding");
                }
                window_empire_show();
                if (fork_holdings_count()) {
                    const empire_city *city = empire_city_get(fork_holdings_get(0)->city_id);
                    empire_select_object_by_id(city->empire_object_id);
                    const empire_object *obj = empire_object_get(city->empire_object_id);
                    empire_scroll_map(-100000, -100000);
                    if (obj) {
                        empire_scroll_map(obj->x - 300, obj->y - 300);
                    }
                }
                next(STEP_EMPIRE);
            }
            break;
        case STEP_EMPIRE:
            if (ready()) {
                shot("06 empire map with a holding (v2, off by default)");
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
