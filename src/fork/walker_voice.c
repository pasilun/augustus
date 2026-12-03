#include "fork/walker_voice.h"

#include "building/building.h"
#include "city/finance.h"
#include "city/labor.h"
#include "city/resource.h"
#include "city/sentiment.h"
#include "core/lang.h"
#include "core/string.h"
#include "core/time.h"
#include "figure/figure.h"
#include "figure/type.h"
#include "fork/ai.h"
#include "fork/citizens.h"
#include "fork/walker_cache.h"
#include "game/time.h"
#include "graphics/window.h"

#include <stdio.h>
#include <string.h>

#define ROLE "walker"
#define MAX_WAITING 4
#define STATE_LENGTH 1024

static const char *SYSTEM =
    "You give voice to ordinary people in a Roman provincial city, in a city-building game. "
    "The governor of the city has stopped someone in the street to hear what they think. "
    "Answer with one or two short sentences, under 30 words in all, in the first person, as that "
    "person would say them: plain, concrete words about their own life and work and what they see "
    "in the city. No greeting, no quotation marks, no stage directions, no modern words, no names "
    "of real people. Keep the meaning of what they would usually say, in your own words.";

static struct {
    fork_walker_key current;
    int has_current;
    fork_walker_key waiting[MAX_WAITING];
    time_millis asked_ms[MAX_WAITING];
    int num_waiting;
    int wait_over_drawn;
    int requests;
    uint8_t shown[FORK_WALKER_LINE_LENGTH];
} data;

static int mood_step(void)
{
    int step = city_sentiment() / 20;
    return step < 0 ? 0 : step > 4 ? 4 : step;
}

static int same(const fork_walker_key *a, const fork_walker_key *b)
{
    return a->figure_type == b->figure_type && a->phrase == b->phrase && a->mood_step == b->mood_step;
}

/** The index of key among the lines on their way, or -1 */
static int waiting_index(const fork_walker_key *key)
{
    for (int i = 0; i < data.num_waiting; i++) {
        if (same(&data.waiting[i], key)) {
            return i;
        }
    }
    return -1;
}

static int is_waiting(const fork_walker_key *key)
{
    return waiting_index(key) >= 0;
}

/** Whether the current phrase is held back (shown empty) while its line is on its way */
static int holding_current(void)
{
    int i = data.has_current ? waiting_index(&data.current) : -1;
    return fork_walker_hold_phrase(i >= 0, i >= 0 ? data.asked_ms[i] : 0, time_get_millis());
}

static void stop_waiting(const fork_walker_key *key)
{
    for (int i = 0; i < data.num_waiting; i++) {
        if (same(&data.waiting[i], key)) {
            data.num_waiting--;
            data.waiting[i] = data.waiting[data.num_waiting];
            data.asked_ms[i] = data.asked_ms[data.num_waiting];
            return;
        }
    }
}

/** Game text to plain ASCII, dropping anything else */
static void to_ascii(const uint8_t *text, char *out, size_t size)
{
    size_t n = 0;
    for (; text && *text && n + 1 < size; text++) {
        if (*text >= 32 && *text < 127) {
            out[n++] = (char) *text;
        }
    }
    out[n] = 0;
}

static void on_line(const ai_request *req, const ai_response *resp)
{
    fork_walker_key key;
    if (!req->state || sscanf(req->state, "Walker %d/%d/%d", &key.figure_type, &key.phrase, &key.mood_step) != 3) {
        return;
    }
    stop_waiting(&key);
    if (!resp->ok || !resp->text) {
        window_invalidate(); // the vanilla line shows again
        return;
    }
    char line[FORK_WALKER_LINE_LENGTH * 2];
    snprintf(line, sizeof(line), "%s", resp->text);
    if (fork_walker_clean_line(line)) {
        fork_walker_cache_put(&key, line, game_time_total_months());
    }
    window_invalidate();
}

static void ask(const figure *f, const fork_walker_key *key)
{
    char who[64] = "townsperson", work[64] = "", usual[300] = "", deeds[400] = "";
    if (f->type < FIGURE_NEW_TYPES) {
        to_ascii(lang_get_string(64, f->type), who, sizeof(who));
    }
    building *b = f->building_id ? building_get(f->building_id) : 0;
    if (b && b->state == BUILDING_STATE_IN_USE) {
        to_ascii(lang_get_building_type_string(b->type), work, sizeof(work));
    }
    to_ascii(lang_get_string(130, key->phrase), usual, sizeof(usual));
    fork_citizens_recent_deeds_text(deeds, sizeof(deeds), 2);

    char state[STATE_LENGTH];
    snprintf(state, sizeof(state),
        "Walker %d/%d/%d\n"
        "This person: a %s%s%s.\n"
        "What they would usually say: \"%s\"\n"
        "The city: happiness %d of 100, taxes %d%%, unemployment %d%%, food for %d months.%s%s",
        key->figure_type, key->phrase, key->mood_step, who, work[0] ? " from the " : "", work, usual,
        city_sentiment(), city_finance_tax_percentage(), city_labor_unemployment_percentage(),
        city_resource_food_supply_months(), deeds[0] ? "\nTalk of the town: " : "", deeds);
    ai_request req;
    ai_request_init(&req, AI_REQUEST_GENERATE, ROLE);
    ai_request_set_system(&req, SYSTEM);
    ai_request_set_state(&req, state);
    ai_request_set_question(&req, "What do they say to the governor?");
    if (fork_ai_submit(&req, on_line)) {
        data.waiting[data.num_waiting] = *key;
        data.asked_ms[data.num_waiting++] = time_get_millis();
        data.requests++;
    }
    ai_request_free(&req);
}

void fork_walker_voice_on_click(int figure_id, int phrase)
{
    data.has_current = 0;
    data.wait_over_drawn = 0;
    figure *f = figure_get(figure_id);
    if (!f || f->id <= 0 || phrase < 1) {
        return;
    }
    fork_walker_key key = { f->type, phrase, mood_step() };
    data.current = key;
    data.has_current = 1;
    if (fork_walker_cache_get(&key, game_time_total_months()) || is_waiting(&key) ||
        data.num_waiting >= MAX_WAITING || !fork_ai_role_enabled(ROLE)) {
        return;
    }
    ask(f, &key);
}

const uint8_t *fork_walker_voice_text(int phrase)
{
    if (!data.has_current || data.current.phrase != phrase) {
        return 0;
    }
    const char *line = fork_walker_cache_get(&data.current, game_time_total_months());
    if (!line) {
        if (holding_current()) {
            data.shown[0] = 0; // nothing until the line arrives
            return data.shown;
        }
        return 0;
    }
    string_copy(string_from_ascii(line), data.shown, sizeof(data.shown));
    return data.shown;
}

void fork_walker_voice_on_frame(void)
{
    if (data.has_current && !data.wait_over_drawn && is_waiting(&data.current) && !holding_current()) {
        data.wait_over_drawn = 1;
        window_invalidate(); // waited long enough: the vanilla phrase shows
    }
}

int fork_walker_voice_requests(void)
{
    return data.requests;
}
