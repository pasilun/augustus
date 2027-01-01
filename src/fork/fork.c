#include "fork/fork.h"

#include "editor/editor.h"

#include "core/log.h"
#include "core/dir.h"
#include "fork/ai.h"
#include "fork/battlemind.h"
#include "fork/conquest.h"
#include "fork/conquest_state.h"
#include "fork/raid_state.h"
#include "fork/expedition.h"
#include "fork/expedition_state.h"
#include "fork/features.h"
#include "fork/opponent.h"
#include "fork/opponent_city.h"
#include "fork/opponent_mind.h"
#include "fork/opponent_state.h"
#include "fork/opponent_trade.h"
#include "fork/playlog.h"
#include "fork/simulate.h"
#include "fork/spy.h"
#include "city/finance.h"
#include "city/population.h"
#include "city/ratings.h"
#include "city/sentiment.h"
#include "fork/meta.h"
#include "fork/save_ext.h"
#include "fork/spend_meter.h"
#include "fork/version.h"
#include "fork/visit.h"
#include "fork/screencheck.h"
#include "graphics/window.h"

void fork_init(void)
{
    static int initialized;
    if (initialized) {
        return;
    }
    initialized = 1;
    fork_meta_register();
    fork_expedition_state_register();
    fork_opponent_state_register();
    fork_conquest_state_register();
    fork_raid_state_register();
    if (fork_features_load(dir_get_file_at_location("features.json", PATH_LOCATION_CONFIG)) < 0) {
        log_error("Features: features.json isn't valid JSON, everything in it is off", 0, 0);
    }
    fork_ai_init();
    log_info("Empire fork initialized", FORK_VERSION, 0);
}

void fork_new_game(void)
{
    fork_visit_on_other_game();
    fork_save_ext_reset_all();
    fork_playlog_note("game_started", 0, 0);
}

void fork_on_month_end(void)
{
    if (!fork_visit_active()) {
        fork_expedition_on_month_end();
        fork_opponent_on_month_end();
        fork_opponent_city_on_month_end();
        fork_opponent_trade_on_month_end();
        fork_spy_on_month_end();
        fork_opponent_mind_on_month_end(); // the last: it tells the program of all the others
    }
    if (fork_simulate_requested() || fork_visit_active()) {
        return; // a background city is played as Caesar III alone: no citizens or holdings in it
    }
    fork_playlog_line line;
    fork_playlog_begin(&line, "month");
    fork_playlog_line_int(&line, "treasury", city_finance_treasury());
    fork_playlog_line_int(&line, "population", city_population());
    fork_playlog_line_int(&line, "happiness", city_sentiment());
    fork_playlog_line_int(&line, "favour", city_rating_favor());
    fork_playlog_line_int(&line, "tax", city_finance_tax_percentage());
    fork_playlog_write(&line);
    fork_spend_meter_month_end();
}

void fork_on_frame(void)
{
    // Finished AI answers are handed over while the player is looking at the city or at a message
    if (window_is(WINDOW_CITY) || window_is(WINDOW_CITY_MILITARY) ||
        (window_is(WINDOW_MESSAGE_DIALOG) && !editor_is_active())) {
        fork_ai_poll();
    }
    fork_visit_on_frame();
    fork_opponent_city_on_frame();
    if (!fork_conquest_over()) {
        fork_opponent_trade_on_frame();
    }
    fork_opponent_mind_on_frame();
    fork_opponent_on_frame(); // before the player's legions open his city
    fork_spy_on_frame();
    fork_expedition_on_frame();
    fork_battlemind_on_frame();
    fork_screencheck_on_frame();
    fork_attackcheck_on_frame();
    fork_framelog_on_frame();
}

void fork_draw_city_overlay(void)
{
    fork_spend_meter_draw(); // only with FORK_SPEND_METER=1: a developer's display
    fork_battlemind_draw(); // only with FORK_OPPONENT_THOUGHTS=1: another
}

void fork_shutdown(void)
{
    fork_playlog_note("game_closed", 0, 0);
    fork_playlog_close();
    fork_ai_shutdown();
}
