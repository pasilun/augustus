#include "fork/citizen_finder.h"

#include "building/building.h"
#include "core/string.h"
#include "figure/figure.h"
#include "figure/type.h"
#include "core/time.h"
#include "fork/citizen_finder_rules.h"
#include "fork/citizens_rules.h"
#include "fork/text.h"
#include "graphics/color.h"
#include "graphics/text.h"

#include <stdio.h>
#include <string.h>

#define MAX_TAGS 16

typedef struct {
    int serial;
    int figure_id;
} walker_tag;

static struct {
    walker_tag tags[MAX_TAGS];
} data;

static const uint8_t *ascii(const char *text)
{
    const uint8_t *converted = string_from_ascii(text);
    return converted ? converted : string_from_ascii("?");
}

// ---- Who walks as whom ----

static int walker_type(const fork_citizen *c)
{
    switch (c->kind) {
        case FORK_CITIZEN_PRIEST:
            return FIGURE_PRIEST;
        case FORK_CITIZEN_MERCHANT:
            if (c->building_type == BUILDING_MARKET) {
                return FIGURE_MARKET_TRADER;
            }
            return c->building_type == BUILDING_WAREHOUSE ? FIGURE_WAREHOUSEMAN : FIGURE_NONE;
        case FORK_CITIZEN_GUILD:
            return FIGURE_CART_PUSHER;
        case FORK_CITIZEN_PATRICIAN:
            return FIGURE_PATRICIAN;
        default:
            return FIGURE_NONE;
    }
}

static walker_tag *tag_for(int serial)
{
    walker_tag *free_tag = 0;
    for (int i = 0; i < MAX_TAGS; i++) {
        if (data.tags[i].serial == serial) {
            return &data.tags[i];
        }
        if (!free_tag && !data.tags[i].serial) {
            free_tag = &data.tags[i];
        }
    }
    if (!free_tag) {
        // Reclaim a tag whose citizen has gone, so a living citizen's walker never changes name
        for (int i = 0; i < MAX_TAGS && !free_tag; i++) {
            int alive = 0;
            for (int c = 0; c < fork_citizens_count(); c++) {
                const fork_citizen *citizen = fork_citizens_get(c);
                alive |= citizen && citizen->serial == data.tags[i].serial;
            }
            if (!alive) {
                free_tag = &data.tags[i];
            }
        }
    }
    if (!free_tag) {
        free_tag = &data.tags[0]; // more than MAX_TAGS living citizens cannot happen (at most 8)
    }
    free_tag->serial = serial;
    free_tag->figure_id = 0;
    return free_tag;
}

int fork_finder_walker(const fork_citizen *c)
{
    if (!c || !c->active) {
        return 0;
    }
    int type = walker_type(c);
    if (type == FIGURE_NONE) {
        return 0;
    }
    // Read only: alive walkers of their type from their building. Nothing in the game changes.
    int candidates[32];
    int count = 0;
    unsigned int total = figure_count();
    for (unsigned int id = 1; id < total && count < 32; id++) {
        const figure *f = figure_get(id);
        if (f && f->state == FIGURE_STATE_ALIVE && f->type == type && f->building_id == (unsigned int) c->building_id) {
            candidates[count++] = (int) id;
        }
    }
    walker_tag *tag = tag_for(c->serial);
    tag->figure_id = fork_finder_pick_walker(tag->figure_id, candidates, count);
    return tag->figure_id;
}

static const fork_citizen *citizen_by_serial(int serial)
{
    for (int i = 0; i < fork_citizens_count(); i++) {
        const fork_citizen *c = fork_citizens_get(i);
        if (c && c->serial == serial) {
            return c;
        }
    }
    return 0;
}

void fork_finder_reset(void)
{
    memset(data.tags, 0, sizeof(data.tags));
}

const fork_citizen *fork_finder_citizen_for_walker(int figure_id)
{
    // The info window draws every frame: remember the last answer for a second rather than scanning again
    static int cached_figure, cached_serial;
    static uint64_t cached_at;
    uint64_t now = time_get_millis();
    if (figure_id <= 0) {
        return 0;
    }
    if (figure_id == cached_figure && now - cached_at < 1000) {
        for (int i = 0; i < fork_citizens_count(); i++) {
            const fork_citizen *c = fork_citizens_get(i);
            if (c && c->active && c->serial == cached_serial) {
                return c;
            }
        }
        return 0;
    }
    cached_figure = figure_id;
    cached_at = now;
    cached_serial = 0;
    for (int i = 0; i < fork_citizens_count(); i++) {
        const fork_citizen *c = fork_citizens_get(i);
        if (c && c->active && fork_finder_walker(c) == figure_id) {
            cached_serial = c->serial;
            return c;
        }
    }
    return 0;
}

// ---- The game's own walker info window: who this walker is ----

void fork_figure_info_draw(int figure_id, int x_offset, int y_offset, int width_blocks)
{
    const fork_citizen *c = fork_finder_citizen_for_walker(figure_id);
    if (!c) {
        return;
    }
    fork_finder_row row;
    fork_citizens_explain(c, &row);
    char text[400];
    // The walker is one of his people (his market's trader, his temple's priest): say whom he serves
    snprintf(text, sizeof(text), "In the service of %s, a notable %s. %s.%s%s%s", c->name, fork_citizen_kind_name(c->kind),
        row.grievance, row.risk[0] ? " " : "", row.risk, row.risk[0] ? "." : "");
    fork_text_clean(text);
    text_draw_multiline(ascii(text), x_offset + 28, y_offset + 204, 16 * (width_blocks - 4), 0, FONT_NORMAL_BROWN, 0);
}
