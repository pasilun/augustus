#include "fork/spend_meter.h"

#include "ai/budget.h"
#include "core/string.h"
#include "core/time.h"
#include "fork/ai.h"
#include "graphics/color.h"
#include "graphics/font.h"
#include "graphics/graphics.h"
#include "graphics/screen.h"
#include "graphics/text.h"
#include "city/message.h"
#include "core/log.h"
#include "scenario/custom_messages.h"
#include "scenario/message_media_text_blob.h"

#include <stdlib.h>
#include <string.h>

#define MARGIN 8
#define PADDING 4
#define LINE_HEIGHT 20

static int shown(void)
{
    // A developer's display only: nothing is drawn over the player's city (the fifth pillar)
    const char *setting = getenv("FORK_SPEND_METER");
    return setting && *setting && strcmp(setting, "0") != 0;
}

void fork_spend_meter_draw(void)
{
    if (!shown()) {
        return;
    }
    uint64_t now = time_get_millis();
    ai_budget_level level = ai_budget_level_at(now);
    char line[96];
    ai_budget_describe(ai_budget_spent(now), ai_budget_per_hour(), level, line, sizeof(line));
    uint8_t text[96];
    string_copy(string_from_ascii(line), text, sizeof(text));
    static const color_t COLORS[] = {
        COLOR_FONT_LIGHT_GRAY, COLOR_FONT_YELLOW, COLOR_FONT_ORANGE_LIGHT, COLOR_FONT_RED
    };
    int width = text_get_width(text, FONT_NORMAL_WHITE);
    int y = screen_height() - LINE_HEIGHT - MARGIN;
    graphics_shade_rect(MARGIN - PADDING, y - PADDING, width + 2 * PADDING, LINE_HEIGHT + PADDING, 5);
    text_draw(text, MARGIN, y, FONT_NORMAL_WHITE, COLORS[level]);
}

void fork_spend_meter_month_end(void)
{
    static uint64_t told_at;
    uint64_t now = time_get_millis();
    // Only when the AI is on: with no budget (AI off) the level reads as exhausted
    int ai_on = fork_ai_role_enabled("emperor") || fork_ai_role_enabled("citizen") ||
        fork_ai_role_enabled("governor_plan");
    if (!ai_on || ai_budget_per_hour() <= 0 || ai_budget_level_at(now) != AI_BUDGET_EXHAUSTED ||
        (told_at && now - told_at < 3600000)) {
        return;
    }
    told_at = now;
    custom_message_t *message = custom_messages_create_blank();
    if (!message) {
        log_error("Spend meter: unable to create the message", 0, 0);
        return;
    }
    message->title = message_media_text_blob_add_encoded("The voices fall quiet");
    message->display_text = message_media_text_blob_add_encoded("The scribes have used this hour's allowance. Caesar, "
        "your governors and your citizens act by custom, without new words, until the hour is out.");
    city_message_post(0, MESSAGE_CUSTOM_MESSAGE, message->id, 0);
}
