#include "fork/fork.h"

#include "core/log.h"
#include "fork/ai.h"
#include "fork/chronicle.h"
#include "fork/citizens.h"
#include "fork/emperor.h"
#include "fork/meta.h"
#include "fork/save_ext.h"
#include "fork/spend_meter.h"
#include "fork/version.h"
#include "fork/voice.h"
#include "fork/walker_cache.h"
#include "fork/walker_voice.h"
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
    fork_walker_cache_clear();
}

void fork_on_month_end(void)
{
    fork_emperor_month_end();
    fork_citizens_month_end();
}

void fork_on_frame(void)
{
    // Letters open as pop-ups, so only deliver them while the player is looking at the city
    if (window_is(WINDOW_CITY) || window_is(WINDOW_CITY_MILITARY)) {
        fork_ai_poll();
    } else if (window_is(WINDOW_BUILDING_INFO)) {
        fork_ai_poll_role("walker");
        fork_walker_voice_on_frame();
    }
}

void fork_on_figure_phrase(int figure_id, int sound_id, int phrase_id)
{
    if (sound_id >= 1 && phrase_id >= 0) {
        fork_walker_voice_on_click(figure_id, 21 * (sound_id - 1) + phrase_id + 1);
    } else {
        fork_walker_voice_on_click(figure_id, 0);
    }
}

const uint8_t *fork_text_override(int group, int number, const uint8_t *str)
{
    const uint8_t *voice = group == 130 ? fork_walker_voice_text(number) : 0;
    return voice ? voice : str;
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
}

int fork_keeps_favour(void)
{
    return fork_emperor_ai_enabled();
}

void fork_shutdown(void)
{
    fork_ai_shutdown();
}
