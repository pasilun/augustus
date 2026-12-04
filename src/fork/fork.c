#include "fork/fork.h"

#include "editor/editor.h"

#include "core/log.h"
#include "fork/ai.h"
#include "fork/chronicle.h"
#include "fork/citizens.h"
#include "fork/emperor.h"
#include "fork/meta.h"
#include "fork/save_ext.h"
#include "fork/spend_meter.h"
#include "fork/version.h"
#include "fork/citizen_finder.h"
#include "fork/screencheck.h"
#include "fork/voice.h"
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
    fork_voice_register();
    fork_citizens_register();
    fork_ai_init();
    log_info("Empire fork initialized", FORK_VERSION, 0);
}

void fork_new_game(void)
{
    fork_save_ext_reset_all();
    fork_finder_reset();
}

void fork_on_month_end(void)
{
    fork_emperor_month_end();
    fork_citizens_month_end();
}

void fork_on_frame(void)
{
    // Letters open as pop-ups, so deliver them while the player is looking at the city, or at one of
    // the messages, so his words can replace a notice's text in an open pop-up (new pop-ups queue)
    if (window_is(WINDOW_CITY) || window_is(WINDOW_CITY_MILITARY) ||
        (window_is(WINDOW_MESSAGE_DIALOG) && !editor_is_active())) {
        fork_ai_poll();
    }
    fork_screencheck_on_frame();
    fork_finder_on_frame();
}

int fork_city_handle_input(const mouse *m, const hotkeys *h)
{
    return fork_finder_handle_city_input(m, h);
}

void fork_on_city_message(int message_type, int param1, int param2)
{
    fork_emperor_on_city_message(message_type, param1, param2);
}

const lang_message *fork_message_text(const lang_message *msg, int text_id, int year, int month, int param1)
{
    return fork_emperor_message_text(msg, text_id, year, month, param1);
}

void fork_on_gift_sent(int size, int cost)
{
    fork_emperor_on_gift(size, cost);
}

void fork_on_emperor_change(void)
{
    fork_emperor_on_emperor_change();
}

void fork_draw_city_overlay(void)
{
    fork_spend_meter_draw();
    fork_finder_draw_button();
}

int fork_keeps_favour(void)
{
    return fork_emperor_ai_enabled();
}

void fork_shutdown(void)
{
    fork_ai_shutdown();
}
