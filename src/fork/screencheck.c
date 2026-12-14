#include "fork/screencheck.h"

#include "city/message.h"
#include "core/dir.h"
#include "core/log.h"
#include "fork/fork.h"
#include "window/message_dialog.h"
#include "graphics/screen.h"
#include "window/empire.h"
#include "game/file.h"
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
    STEP_EMPIRE,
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
                shot("03 request pop-up");
                window_empire_show();
                next(STEP_EMPIRE);
            }
            break;
        case STEP_EMPIRE:
            if (ready()) {
                shot("06 empire map");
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
