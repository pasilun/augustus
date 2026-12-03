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

#include <stdlib.h>
#include <string.h>

#define MARGIN 8
#define PADDING 4
#define LINE_HEIGHT 20

static int shown(void)
{
    const char *setting = getenv("FORK_SPEND_METER");
    if (setting && strcmp(setting, "0") == 0) {
        return 0;
    }
    return fork_ai_role_enabled("emperor") || fork_ai_role_enabled("citizen") || fork_ai_role_enabled("walker");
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
