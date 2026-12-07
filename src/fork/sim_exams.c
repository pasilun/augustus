#include "fork/sim_exams.h"

#include "building/building.h"
#include "building/destruction.h"
#include "building/granary.h"
#include "building/type.h"
#include "city/constants.h"
#include "city/data_private.h"
#include "fork/holding_play.h"
#include "fork/holding_sim.h"
#include "fork/holding_vanilla.h"
#include "translation/translation.h"
#include "game/resource.h"

#include <stdio.h>
#include <string.h>

static int in_use(const building *b)
{
    return b->state == BUILDING_STATE_IN_USE;
}

// Collapses every building of these types (rubble, as a disaster leaves it); every second one when half is set.
static int collapse(const building_type *types, int n_types, int half)
{
    int n = 0, seen = 0;
    for (int i = 1; i < building_count(); i++) {
        building *b = building_get(i);
        if (!in_use(b)) {
            continue;
        }
        for (int t = 0; t < n_types; t++) {
            if (b->type == types[t]) {
                if (!half || seen++ % 2 == 0) {
                    building_destroy_by_collapse(b);
                    n++;
                }
                break;
            }
        }
    }
    return n;
}

static int empty_granaries(void)
{
    int removed = 0;
    for (int i = 1; i < building_count(); i++) {
        building *b = building_get(i);
        if (!in_use(b) || b->type != BUILDING_GRANARY) {
            continue;
        }
        for (int r = RESOURCE_MIN_FOOD; r < RESOURCE_MAX_FOOD; r++) {
            int amount = building_granary_get_amount(b, r);
            if (amount > 0) {
                removed += building_granary_try_remove_resource(b, r, amount);
            }
        }
    }
    return removed;
}

static const building_type TEMPLES[] = {
    BUILDING_SMALL_TEMPLE_CERES, BUILDING_SMALL_TEMPLE_NEPTUNE, BUILDING_SMALL_TEMPLE_MERCURY,
    BUILDING_SMALL_TEMPLE_MARS, BUILDING_SMALL_TEMPLE_VENUS
};

int sim_exam_break(const char *name, char *description, size_t size)
{
    building_type t;
    int n;
    if (strcmp(name, "granary") == 0) {
        t = BUILDING_GRANARY;
        n = collapse(&t, 1, 0);
        snprintf(description, size, "every granary collapsed (%d)", n);
    } else if (strcmp(name, "food") == 0) {
        n = empty_granaries();
        snprintf(description, size, "the granaries emptied (%d loads)", n);
    } else if (strcmp(name, "markets") == 0) {
        t = BUILDING_MARKET;
        n = collapse(&t, 1, 1);
        snprintf(description, size, "half the markets collapsed (%d)", n);
    } else if (strcmp(name, "prefects") == 0) {
        t = BUILDING_PREFECTURE;
        n = collapse(&t, 1, 0);
        snprintf(description, size, "every prefecture collapsed (%d)", n);
    } else if (strcmp(name, "engineers") == 0) {
        t = BUILDING_ENGINEERS_POST;
        n = collapse(&t, 1, 0);
        snprintf(description, size, "every engineers' post collapsed (%d)", n);
    } else if (strcmp(name, "temples") == 0) {
        n = collapse(TEMPLES, 5, 0);
        snprintf(description, size, "every temple collapsed (%d)", n);
    } else if (strcmp(name, "mars") == 0) {
        city_data.religion.gods[GOD_MARS].happiness = 5;
        city_data.religion.gods[GOD_MARS].target_happiness = 5;
        city_data.religion.gods[GOD_MARS].wrath_bolts = 6;
        snprintf(description, size, "Mars furious (happiness 5, 6 wrath bolts)");
    } else if (strcmp(name, "broke") == 0) {
        city_data.finance.treasury = -1000;
        snprintf(description, size, "the treasury at -1000 Dn");
    } else if (strcmp(name, "wages") == 0) {
        holding_sim_set_tax_wages(-1, 15);
        snprintf(description, size, "wages cut to 15 Dn");
    } else if (strcmp(name, "tax") == 0) {
        holding_sim_set_tax_wages(20, -1);
        snprintf(description, size, "tax raised to 20%%");
    } else {
        return 0;
    }
    return 1;
}

const char *sim_exam_names(void)
{
    return "granary, food, markets, prefects, engineers, temples, mars, broke, wages, tax";
}

// ---- The briefing audit: do the briefing's warnings come true when the city is left alone? ----

#define AUDIT_MAX 8192

static struct {
    unsigned char watched[AUDIT_MAX];   // 1 house predicted to decline, 2 house not, 3 fire-listed, 4 other
    unsigned char level[AUDIT_MAX];     // house level at the start
    unsigned char collapse_listed[AUDIT_MAX];
    int x[AUDIT_MAX], y[AUDIT_MAX];
} audit;

static int predicts_decline(int reason)
{
    return reason < 30 || reason == TR_BUILDING_LATRINES_MISSING_DEVOLVE ||
        reason == TR_BUILDING_FOURTH_FOODTYPE_MISSING_DEVOLVE || reason == TR_BUILDING_FIFTH_FOODTYPE_MISSING_DEVOLVE ||
        reason == TR_BUILDING_FOURTH_GOOD_MISSING_DEVOLVE || reason == TR_BUILDING_FIFTH_GOOD_MISSING_DEVOLVE;
}

void sim_exam_audit_start(void)
{
    memset(&audit, 0, sizeof(audit));
    for (int i = 1; i < building_count() && i < AUDIT_MAX; i++) {
        building *b = building_get(i);
        if (!in_use(b)) {
            continue;
        }
        audit.x[i] = b->x;
        audit.y[i] = b->y;
        if (b->house_size && b->house_population > 0) {
            audit.watched[i] = predicts_decline(holding_play_house_reason(b)) ? 1 : 2;
            audit.level[i] = (unsigned char) b->subtype.house_level;
        } else {
            audit.watched[i] = holding_vanilla_fire_watch(b) ? 3 : 4;
            audit.collapse_listed[i] = holding_vanilla_collapse_watch(b);
        }
    }
}

// Gone: no longer in use, or another building now (an id reused); declined: a lower house level.
static int gone(int i)
{
    building *b = building_get(i);
    return !in_use(b) || b->x != audit.x[i] || b->y != audit.y[i];
}

static struct {
    int snapshots;
    int predicted, predicted_declined, unpredicted, unpredicted_declined;
    int fire_listed, fire_listed_gone, other, other_gone, collapse_listed, collapse_listed_gone;
} totals;

static void audit_score(void)
{
    for (int i = 1; i < building_count() && i < AUDIT_MAX; i++) {
        building *b = building_get(i);
        int w = audit.watched[i];
        if (w == 1 || w == 2) {
            int declined = gone(i) || b->subtype.house_level < audit.level[i];
            if (w == 1) {
                totals.predicted++;
                totals.predicted_declined += declined;
            } else {
                totals.unpredicted++;
                totals.unpredicted_declined += declined;
            }
        } else if (w == 3 || w == 4) {
            if (w == 3) {
                totals.fire_listed++;
                totals.fire_listed_gone += gone(i);
            } else {
                totals.other++;
                totals.other_gone += gone(i);
            }
            if (audit.collapse_listed[i]) {
                totals.collapse_listed++;
                totals.collapse_listed_gone += gone(i);
            }
        }
    }
}

void sim_exam_audit_check(void)
{
    if (totals.snapshots++) {
        audit_score();
    }
    sim_exam_audit_start();
}

void sim_exam_audit_end(int months)
{
    audit_score();
    printf("{\"audit\":\"%d snapshots, each scored 3 months on (%d months)\",\"houses_predicted_to_decline\":%d,"
        "\"of_them_declined\":%d,\"houses_not_predicted\":%d,\"of_them_declined\":%d,\"fire_listed\":%d,"
        "\"of_them_gone\":%d,\"collapse_listed\":%d,\"of_them_gone\":%d,\"other_buildings\":%d,"
        "\"of_them_gone\":%d}\n", totals.snapshots, months, totals.predicted, totals.predicted_declined,
        totals.unpredicted, totals.unpredicted_declined, totals.fire_listed, totals.fire_listed_gone,
        totals.collapse_listed, totals.collapse_listed_gone, totals.other, totals.other_gone);
}
