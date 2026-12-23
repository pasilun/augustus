#include "fork/city_log.h"

#include "building/building.h"
#include "building/house_population.h"
#include "building/properties.h"
#include "city/data_private.h"
#include "city/resource.h"
#include "game/difficulty.h"
#include "game/resource.h"
#include "game/time.h"
#include "scenario/data.h"
#include "scenario/property.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define LEVELS 20

static FILE *open_in(const char *dir, const char *name, const char *mode)
{
    char path[640];
    snprintf(path, sizeof(path), "%s/%s", dir, name);
    return fopen(path, mode);
}

static void write_list(FILE *f, const char *name, const int *values, int count)
{
    fprintf(f, ",\"%s\":[", name);
    for (int i = 0; i < count; i++) {
        fprintf(f, i ? ",%d" : "%d", values[i]);
    }
    fprintf(f, "]");
}

static void type_name(building_type type, char *name, int size)
{
    const char *attr = building_properties_for_type(type)->event_data.attr;
    snprintf(name, size, "%s", attr ? attr : "");
    name[strcspn(name, "|")] = 0;
    if (!*name) {
        snprintf(name, size, "type%d", type);
    }
}

static void write_model(const char *dir)
{
    FILE *f = open_in(dir, "model.json", "wb");
    if (!f) {
        return;
    }
    fprintf(f, "{\"climate\":%d,\"difficulty_money_100\":%d,\"wages_rome\":%d,\"raise_wages\":%d,\"max_wages\":%d,\"lower_wages\":%d,"
        "\"min_wages\":%d,\"contaminated_water\":%d,\"land_trade_problem\":%d,\"sea_trade_problem\":%d,\"buildings\":{",
        scenario_property_climate(), difficulty_adjust_money(100), city_data.labor.wages_rome, scenario.random_events.raise_wages,
        scenario.random_events.max_wages, scenario.random_events.lower_wages, scenario.random_events.min_wages,
        scenario.random_events.contaminated_water, scenario.random_events.land_trade_problem,
        scenario.random_events.sea_trade_problem);
    int first = 1;
    for (building_type t = BUILDING_NONE + 1; t < BUILDING_TYPE_MAX; t++) {
        const model_building *m = model_get_building(t);
        if (building_properties_for_type(t)->size) {
            fprintf(f, "%s\"%d\":[%d,%d,%d,%d,%d,%d]", first ? "" : ",", t, m->cost, m->desirability_value, m->desirability_step,
                m->desirability_step_size, m->desirability_range, m->laborers);
            first = 0;
        }
    }
    fprintf(f, "},\"houses\":[");
    for (int i = 0; i < LEVELS; i++) {
        const model_house *h = model_get_house(i);
        fprintf(f, "%s[%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d]", i ? "," : "", h->devolve_desirability,
            h->evolve_desirability, h->entertainment, h->water, h->religion, h->education, h->barber, h->bathhouse, h->health,
            h->food_types, h->pottery, h->oil, h->furniture, h->wine, h->prosperity, h->max_people, h->tax_multiplier);
    }
    fprintf(f, "]}\n");
    fclose(f);
}

// The needs of one level, as building/house_evolution.c tests them, without its counters
static int needs_met(const building *b, int level)
{
    const model_house *m = model_get_house(level);
    if (!b->has_water_access && (m->water > 2 || (m->water > 1 && !b->has_latrines_access) ||
        (m->water == 1 && !b->has_well_access))) {
        return 0;
    }
    int kinds = 0;
    for (resource_type r = RESOURCE_MIN_FOOD; r < RESOURCE_MAX_FOOD; r++) {
        kinds += b->resources[r] && resource_is_inventory(r);
    }
    return b->data.house.entertainment >= m->entertainment && b->data.house.education >= m->education &&
        b->data.house.num_gods >= m->religion && b->data.house.barber >= m->barber &&
        b->data.house.bathhouse >= m->bathhouse && b->data.house.health >= m->health && kinds >= m->food_types &&
        b->resources[RESOURCE_POTTERY] >= m->pottery && b->resources[RESOURCE_OIL] >= m->oil &&
        b->resources[RESOURCE_FURNITURE] >= m->furniture && (!m->wine || b->resources[RESOURCE_WINE] > 0);
}

static int level_by_needs(const building *b)
{
    int level = 0;
    while (level + 1 < LEVELS && needs_met(b, level + 1)) {
        level++;
    }
    return level;
}

static int level_by_surroundings(const building *b)
{
    int level = b->subtype.house_level;
    if (b->desirability <= model_get_house(level)->devolve_desirability) {
        while (level > 0 && b->desirability <= model_get_house(level)->devolve_desirability) {
            level--;
        }
        return level;
    }
    while (level + 1 < LEVELS && b->desirability >= model_get_house(level)->evolve_desirability) {
        level++;
    }
    return level;
}

static void write_houses(FILE *f)
{
    int homes[LEVELS] = { 0 }, people[LEVELS] = { 0 }, capacity[LEVELS] = { 0 }, needs[LEVELS] = { 0 }, ground[LEVELS] = { 0 };
    int target_homes[LEVELS] = { 0 }, target_capacity[LEVELS] = { 0 }, target_people[LEVELS] = { 0 };
    int taxed = 0, taxed_weight = 0, weight = 0, lots = 0, empty = 0;
    for (building_type type = BUILDING_HOUSE_SMALL_TENT; type <= BUILDING_HOUSE_LUXURY_PALACE; type++) {
        for (building *b = building_first_of_type(type); b; b = b->next_of_type) {
            if (b->state != BUILDING_STATE_IN_USE || !b->house_size) {
                continue;
            }
            int level = b->subtype.house_level, n = b->house_population;
            int tax = difficulty_adjust_money(model_get_house(level)->tax_multiplier);
            homes[level]++;
            people[level] += n;
            capacity[level] += house_population_get_capacity(b);
            lots += b->house_size * b->house_size;
            empty += !n;
            weight += n * tax;
            if (b->house_tax_coverage) {
                taxed += n;
                taxed_weight += n * tax;
            }
            int by_needs = level_by_needs(b), by_ground = level_by_surroundings(b);
            int target = by_needs < by_ground ? by_needs : by_ground;
            if (b->house_size == 1 && !b->house_is_merged && target > HOUSE_MEDIUM_INSULA) {
                target = HOUSE_MEDIUM_INSULA;
            }
            needs[by_needs] += n;
            ground[by_ground] += n;
            target_homes[target]++;
            target_people[target] += n;
            int tiles = target < HOUSE_LARGE_INSULA ? b->house_size * b->house_size : 1;
            target_capacity[target] += model_get_house(target)->max_people * tiles;
        }
    }
    fprintf(f, ",\"lots\":%d,\"empty_homes\":%d,\"taxed_people\":%d,\"taxed_weight\":%d,\"weight\":%d", lots, empty, taxed,
        taxed_weight, weight);
    write_list(f, "homes", homes, LEVELS);
    write_list(f, "at_level", people, LEVELS);
    write_list(f, "capacity", capacity, LEVELS);
    write_list(f, "by_needs", needs, LEVELS);
    write_list(f, "by_ground", ground, LEVELS);
    write_list(f, "target_homes", target_homes, LEVELS);
    write_list(f, "target_people", target_people, LEVELS);
    write_list(f, "target_capacity", target_capacity, LEVELS);
}

static void write_buildings(FILE *f)
{
    int first = 1;
    fprintf(f, ",\"buildings\":{");
    for (building_type t = BUILDING_NONE + 1; t < BUILDING_TYPE_MAX; t++) {
        if (t >= BUILDING_HOUSE_SMALL_TENT && t <= BUILDING_HOUSE_LUXURY_PALACE) {
            continue;
        }
        int count = 0, workers = 0;
        for (building *b = building_first_of_type(t); b; b = b->next_of_type) {
            if (b->state == BUILDING_STATE_IN_USE) {
                count++;
                workers += b->num_workers;
            }
        }
        if (count) {
            char name[64];
            type_name(t, name, sizeof(name));
            // how many, workers there, workers for a full staff each
            fprintf(f, "%s\"%s\":[%d,%d,%d]", first ? "" : ",", name, count, workers, model_get_building(t)->laborers);
            first = 0;
        }
    }
    fprintf(f, "}");
}

static void write_books(FILE *f, const char *name, const finance_overview *o, int taxes, int wages, int interest, int salary, int misc)
{
    fprintf(f, ",\"%s\":{\"taxes\":%d,\"exports\":%d,\"donated\":%d,\"misc\":%d,\"imports\":%d,\"wages\":%d,\"construction\":%d,"
        "\"interest\":%d,\"salary\":%d,\"levies\":%d,\"sundries\":%d,\"tribute\":%d}", name, taxes, o->income.exports,
        o->income.donated, misc, o->expenses.imports, wages, o->expenses.construction, interest, salary, o->expenses.levies,
        o->expenses.sundries, o->expenses.tribute);
}

void city_log_month(const char *dir, int month)
{
    static int started;
    const char *on = getenv("FORK_CITY_LOG");
    if (!on || strcmp(on, "1") != 0) {
        return;
    }
    if (!started) {
        started = 1;
        write_model(dir);
    }
    FILE *f = open_in(dir, "city.jsonl", "ab");
    if (!f) {
        return;
    }
    int needed = 0;
    for (int i = 0; i < 10; i++) {
        needed += city_data.labor.categories[i].workers_needed;
    }
    fprintf(f, "{\"m\":%d,\"year\":%d,\"month\":%d,\"people\":%d,\"treasury\":%d", month, game_time_year(), game_time_month(),
        city_data.population.population, city_data.finance.treasury);
    fprintf(f, ",\"available\":%d,\"employed\":%d,\"needed\":%d,\"unemployment\":%d,\"plebs_pct\":%d,\"wages\":%d,\"wages_rome\":%d,\"tax\":%d",
        city_data.labor.workers_available, city_data.labor.workers_employed, needed, city_data.labor.unemployment_percentage,
        city_data.population.percentage_plebs, city_data.labor.wages, city_data.labor.wages_rome, city_data.finance.tax_percentage);
    int ages[100];
    for (int i = 0; i < 100; i++) {
        ages[i] = city_data.population.at_age[i];
    }
    write_list(f, "ages", ages, 100);
    fprintf(f, ",\"births\":%d,\"deaths\":%d,\"lost_homeless\":%d,\"room\":%d,\"total_capacity\":%d", city_data.population.yearly_births,
        city_data.population.yearly_deaths, city_data.population.lost_homeless, city_data.population.room_in_houses,
        city_data.population.total_capacity);
    fprintf(f, ",\"mood\":%d,\"health\":%d,\"health_target\":%d,\"migration\":%d", city_data.sentiment.value, city_data.health.value,
        city_data.health.target_value, city_data.migration.percentage);
    write_houses(f);
    write_books(f, "year_so_far", &city_data.finance.this_year, city_data.taxes.yearly.collected_plebs +
        city_data.taxes.yearly.collected_patricians, city_data.finance.wages_so_far, city_data.finance.interest_so_far,
        city_data.finance.salary_so_far, city_data.finance.misc_this_year);
    const finance_overview *last = &city_data.finance.last_year;
    write_books(f, "last_year", last, last->income.taxes, last->expenses.wages, last->expenses.interest, last->expenses.salary,
        city_data.finance.misc_last_year);
    fprintf(f, ",\"salary\":%d,\"food_stored\":%d,\"food_made\":%d,\"food_eaten\":%d,\"food_needed\":%d,\"food_months\":%d",
        city_data.emperor.salary_amount, city_data.resource.granary_total_stored, city_data.resource.food_produced_last_month,
        city_data.resource.food_consumed_last_month, city_data.resource.food_needed_per_month, city_data.resource.food_supply_months);
    write_buildings(f);
    fprintf(f, "}\n");
    fclose(f);
}
