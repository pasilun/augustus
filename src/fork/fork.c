#include "fork/fork.h"

#include "editor/editor.h"

#include "core/log.h"
#include "fork/ai.h"
#include "fork/chronicle.h"
#include "fork/citizens.h"
#include "fork/emperor.h"
#include "fork/playlog.h"
#include "fork/simulate.h"
#include "fork/features.h"
#include "fork/holdings.h"
#include "fork/holdings_ui.h"
#include "fork/holding_child.h"
#include "fork/oldcity.h"
#include "fork/oldcity_ui.h"
#include "city/finance.h"
#include "city/population.h"
#include "city/ratings.h"
#include "city/sentiment.h"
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
    fork_holdings_register();
    fork_oldcity_register();
    fork_features_load();
    fork_ai_init();
    log_info("Empire fork initialized", FORK_VERSION, 0);
}

void fork_new_game(void)
{
    fork_save_ext_reset_all();
    fork_oldcity_on_new_game();
    fork_finder_reset();
    fork_playlog_note("game_started", 0, 0);
}

void fork_on_month_end(void)
{
    if (fork_simulate_requested()) {
        return; // a background city is played as Caesar III alone: no Emperor, citizens or holdings in it
    }
    fork_playlog_line line;
    fork_playlog_begin(&line, "month");
    fork_playlog_line_int(&line, "treasury", city_finance_treasury());
    fork_playlog_line_int(&line, "population", city_population());
    fork_playlog_line_int(&line, "happiness", city_sentiment());
    fork_playlog_line_int(&line, "favour", city_rating_favor());
    fork_playlog_line_int(&line, "tax", city_finance_tax_percentage());
    fork_playlog_line_int(&line, "trust", fork_emperor_trust());
    fork_playlog_line_int(&line, "citizens", fork_citizens_count());
    fork_playlog_line_int(&line, "holdings", fork_holdings_count());
    fork_playlog_write(&line);
    fork_emperor_month_end();
    fork_citizens_month_end();
    fork_holdings_month_end();
    fork_oldcity_month_end();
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
    fork_framelog_on_frame();
    fork_oldcity_on_frame();
}

int fork_city_handle_input(const mouse *m, const hotkeys *h)
{
    return fork_finder_handle_city_input(m, h) || fork_holdings_handle_city_input(m, h) ||
        fork_oldcity_handle_city_input(m, h);
}

void fork_on_city_message(int message_type, int param1, int param2)
{
    if (fork_holding_child_requested()) {
        fork_holding_child_on_message(message_type); // a background old city: counted for its governor
        return;
    }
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
    fork_holdings_draw_city_button();
    fork_oldcity_draw_city_button();
}

int fork_empire_handle_input(const mouse *m, const hotkeys *h)
{
    return fork_holdings_handle_empire_input(m, h);
}

void fork_empire_draw_markers(int x_offset, int y_offset)
{
    fork_holdings_draw_empire_markers(x_offset, y_offset);
}

void fork_empire_draw_foreground(int x_min, int x_max, int y_max)
{
    fork_holdings_draw_empire_foreground(x_min, x_max, y_max);
}

int fork_keeps_favour(void)
{
    return fork_emperor_ai_enabled();
}

void fork_shutdown(void)
{
    fork_playlog_note("game_closed", 0, 0);
    fork_playlog_close();
    fork_oldcity_shutdown();
    fork_ai_shutdown();
}
