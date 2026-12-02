#include "fork/fork.h"

#include "core/log.h"
#include "fork/ai.h"
#include "fork/chronicle.h"
#include "fork/emperor.h"
#include "fork/meta.h"
#include "fork/save_ext.h"
#include "fork/version.h"
#include "graphics/window.h"

void fork_init(void)
{
    static int initialized;
    if (initialized) {
        return;
    }
    initialized = 1;
    fork_meta_register();
    fork_chronicle_register();
    fork_emperor_register();
    fork_ai_init();
    log_info("Empire fork initialized", FORK_VERSION, 0);
}

void fork_new_game(void)
{
    fork_save_ext_reset_all();
}

void fork_on_month_end(void)
{
    fork_emperor_month_end();
}

void fork_on_frame(void)
{
    // Letters open as pop-ups, so only deliver them while the player is looking at the city
    if (window_is(WINDOW_CITY) || window_is(WINDOW_CITY_MILITARY)) {
        fork_ai_poll();
    }
}

void fork_on_gift_sent(int size, int cost)
{
    fork_emperor_on_gift(size, cost);
}

void fork_on_emperor_change(void)
{
    fork_emperor_on_emperor_change();
}

int fork_keeps_favour(void)
{
    return fork_emperor_ai_enabled();
}

void fork_shutdown(void)
{
    fork_ai_shutdown();
}
