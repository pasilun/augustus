#include "fork/absence.h"

#include "building/building.h"
#include "city/finance.h"
#include "city/population.h"
#include "city/victory.h"
#include "core/time.h"
#include "fork/duel.h"
#include "fork/expedition.h"
#include "game/tick.h"
#include "game/time.h"

#include <stdio.h>
#include <stdlib.h>

#define TICKS_PER_DAY 50
#define TICKS_PER_MONTH (GAME_TIME_DAYS_PER_MONTH * TICKS_PER_DAY)

static int running;
static void (*watcher)(void);

int fork_absence_now(void)
{
    return (game_time_total_months() * GAME_TIME_DAYS_PER_MONTH + game_time_day()) * TICKS_PER_DAY + game_time_tick();
}

int fork_absence_running(void)
{
    return running;
}

void fork_absence_watch(void (*on_tick)(void))
{
    watcher = on_tick;
}

// a building of several parts counts once
static int stands(const building *b)
{
    return b->state == BUILDING_STATE_IN_USE && b->type != BUILDING_BURNING_RUIN && !b->prev_part_building_id;
}

// houses that grow together or stand empty also disappear, so only those in ruins count
static int is_lost(const building *b, building_type before)
{
    if (b->state == BUILDING_STATE_RUBBLE || (b->state == BUILDING_STATE_IN_USE && b->type == BUILDING_BURNING_RUIN)) {
        return 1;
    }
    return !building_is_house(before) && before != BUILDING_HOUSE_VACANT_LOT &&
        (b->state == BUILDING_STATE_UNUSED || b->state == BUILDING_STATE_DELETED_BY_GAME);
}

static void post(int months, int people, int treasury, int lost)
{
    char text[500], buildings[60] = "No building was lost";
    if (lost) {
        snprintf(buildings, sizeof(buildings), "%d %s lost", lost, lost == 1 ? "building was" : "buildings were");
    }
    snprintf(text, sizeof(text), "You were away from your city for %d %s, and nobody governed it. It had %d people when you "
        "left and has %d now. The treasury went from %d to %d Dn. %s.", months, months == 1 ? "month" : "months", people,
        city_population(), treasury, city_finance_treasury(), buildings);
    fork_expedition_post("While you were away", text);
}

void fork_absence_catch_up(int ticks_away)
{
    int months = (ticks_away + TICKS_PER_MONTH / 2) / TICKS_PER_MONTH;
    if (months <= 0) {
        return;
    }
    int count = building_count(), people = city_population(), treasury = city_finance_treasury(), lost = 0;
    building_type *before = calloc(count, sizeof(*before));
    for (int i = 1; before && i < count; i++) {
        before[i] = stands(building_get(i)) ? building_get(i)->type : BUILDING_NONE;
    }
    // houses evolve only when the clock has moved since the last time
    time_millis clock = time_get_millis();
    int start = game_time_total_months();
    running = 1;
    // when the player has won or lost his city, the rest waits for him; in a duel nobody is there and the game goes on
    for (int tick = 1; tick <= months * TICKS_PER_MONTH &&
        (city_victory_state() == VICTORY_STATE_NONE || fork_duel_on()); tick++) {
        time_set_millis(clock + tick);
        game_tick_run();
        if (watcher) {
            watcher();
        }
    }
    running = 0;
    time_set_millis(clock);
    for (int i = 1; before && i < count; i++) {
        lost += before[i] && is_lost(building_get(i), before[i]);
    }
    free(before);
    post(game_time_total_months() - start, people, treasury, lost);
}
