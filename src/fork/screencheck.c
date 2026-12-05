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
#include "fork/oldcity_ui.h"
#include "fork/holdings_ui.h"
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
    STEP_PANEL,
    STEP_FOLLOW,
    STEP_REQUEST_CANNED,
    STEP_REQUEST_LETTER,
    STEP_REPLY,
    STEP_HOLDINGS,
    STEP_EMPIRE,
    STEP_OLDCITY_EMPTY,
    STEP_OLDCITY_WAIT,
    STEP_OLDCITY_WAIT2,
    STEP_OLDCITY_FULL,
    STEP_OLDCITY_BUTTON,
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

static int most_urgent_serial(void)
{
    int best = 0;
    int best_urgency = -1;
    for (int i = 0; i < fork_citizens_count(); i++) {
        const fork_citizen *c = fork_citizens_get(i);
        fork_finder_row row;
        fork_citizens_explain(c, &row);
        if (row.urgency > best_urgency) {
            best_urgency = row.urgency;
            best = c->serial;
        }
    }
    return best;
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
                shot("01 city view with the Citizens button");
                fork_finder_show_panel();
                next(STEP_PANEL);
            }
            break;
        case STEP_PANEL:
            if (ready()) {
                shot("02 Citizens panel");
                window_city_show();
                fork_finder_follow(most_urgent_serial());
                next(STEP_FOLLOW);
            }
            break;
        case STEP_FOLLOW:
            if (ready() && elapsed_ms() >= 3 * WAIT_MS) {
                if (!fork_finder_following()) {
                    fail("following stopped by itself");
                }
                shot("03 following the most urgent citizen");
                fork_finder_stop_following();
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
                shot("04 request pop-up (the game's text until his words arrive)");
                next(STEP_REQUEST_LETTER);
            }
            break;
        case STEP_REQUEST_LETTER:
            if (request_letter_ready() && ready()) {
                shot("05 request pop-up with his words and the Reply button");
                fork_reply_show();
                next(STEP_REPLY);
            } else if (elapsed_ms() > AI_TIMEOUT_MS) {
                fail("his words never reached the open pop-up");
                shot("05 request pop-up after waiting for his words");
                next(STEP_REPLY);
            }
            break;
        case STEP_REPLY:
            if (ready()) {
                shot("06 reply window");
                // Two holdings, the second in revolt, so the panel shows its warning line
                window_city_show();
                while (fork_holdings_count() < 2 && !fork_holdings_debug_grant()) {
                }
                if (fork_holdings_count() < 2) {
                    fail("grant two holdings");
                } else {
                    fork_holdings_debug_mood(1, 10); // the second close to revolt, so its warning shows
                    fork_holdings_debug_plan(0);     // the first with a plan and its reason
                }
                fork_holdings_show_panel();
                next(STEP_HOLDINGS);
            }
            break;
        case STEP_HOLDINGS:
            if (ready()) {
                if (!window_is(WINDOW_FORK_HOLDINGS)) {
                    fail("the holdings panel did not open");
                }
                shot("07 holdings panel");
                window_empire_show();
                if (fork_holdings_count()) {
                    const empire_city *city = empire_city_get(fork_holdings_get(0)->city_id);
                    empire_select_object_by_id(city->empire_object_id);
                    const empire_object *obj = empire_object_get(city->empire_object_id);
                    empire_scroll_map(-100000, -100000);
                    if (obj) {
                        empire_scroll_map(obj->x - 300, obj->y - 300); // the holding and its pennant in view
                    }
                }
                next(STEP_EMPIRE);
            }
            break;
        case STEP_EMPIRE:
            if (ready()) {
                shot("08 empire map with a holding selected");
                window_city_show();
                fork_oldcity_show_window();
                next(STEP_OLDCITY_EMPTY);
            }
            break;
        case STEP_OLDCITY_EMPTY:
            if (ready()) {
                if (!window_is(WINDOW_FORK_OLDCITY)) {
                    fail("the old city window did not open");
                }
                shot("09 old city window, none kept yet");
                window_city_show();
                if (fork_oldcity_debug_keep_here(OLDCITY_TRAIT_BUILDER) || fork_oldcity_debug_quarter()) {
                    fail("the city could not be kept as an old city");
                }
                next(STEP_OLDCITY_WAIT);
            }
            break;
        case STEP_OLDCITY_WAIT:
        case STEP_OLDCITY_WAIT2: {
            const fork_oldcity *c = fork_oldcity_get();
            int want = data.step == STEP_OLDCITY_WAIT ? 1 : 2;
            if (c && !fork_oldcity_debug_busy() && c->quarters >= want) {
                if (want == 1) {
                    fork_oldcity_debug_threat(1, 2);
                    fork_oldcity_debug_quarter();
                    next(STEP_OLDCITY_WAIT2);
                } else {
                    fork_oldcity_debug_threat(2, 3); // a warning to show in the window
                    fork_oldcity_show_window();
                    next(STEP_OLDCITY_FULL);
                }
            } else if (elapsed_ms() > 90000 || !c || c->frozen) {
                fail("the old city's quarters did not come back");
                next(STEP_OLDCITY_BUTTON);
            }
            break;
        }
        case STEP_OLDCITY_FULL:
            if (ready()) {
                shot("10 old city window after two quarters, a warning from Rome");
                window_city_show();
                next(STEP_OLDCITY_BUTTON);
            }
            break;
        case STEP_OLDCITY_BUTTON:
            if (ready()) {
                shot("11 city view with the Old city button");
                printf("[fork screencheck] %s\n", data.failures ? "FAILED" : "DONE");
                fflush(stdout);
                fork_shutdown(); // flushes the AI request log
                exit(data.failures ? 1 : 0);
            }
            break;
        default:
            break;
    }
}
