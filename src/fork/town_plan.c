#include "fork/town_plan.h"

#include "cJSON/cJSON.h"

#include <stdio.h>
#include <string.h>

static int batch_of(int building)
{
    return building == TOWN_FARM || building == TOWN_FARM2 || building == TOWN_RAW || building == TOWN_WORKSHOP ? 2 :
        building == TOWN_FOUNTAIN ? 3 : 1;
}

/**
 * How much the town would gain: each need's improvement, weighted by the people it matters to (a tier and
 * the one below, who would move up), so fixing one of several gaps still counts
 */
static int need_gain(const town_state *s, const town_report *now, const town_report *then)
{
    int gain = 0;
    for (int tier = 1; tier < TOWN_TIERS; tier++) {
        int people = s->people[tier] + s->people[tier - 1] / 2;
        for (int n = 0; n < 6; n++) {
            int delta = then->needs[tier][n] - now->needs[tier][n];
            if (delta > 0) {
                gain += delta * people / 100;
            }
        }
    }
    return gain;
}

static int option_score(const town_state *s, const town_tables *t, int building, char *forecast, int size)
{
    town_state after = *s;
    after.buildings[building] += batch_of(building);
    town_report now, then;
    town_report_now(s, t, &now);
    town_report_now(&after, t, &then);
    int people = town_population(s);
    int score = need_gain(s, &now, &then) / 5;
    forecast[0] = 0;
    switch (building) {
        case TOWN_HOUSING: {
            int room = town_capacity(s, t) - people;
            // Homes only help a town people want to move to
            score = s->mood < 50 ? 0 : room < people / 10 ? 45 : room < people / 5 ? 15 : 0;
            snprintf(forecast, size, "room for %d more people (now %d free)", t->housing_per_block, room > 0 ? room : 0);
            break;
        }
        case TOWN_FARM:
        case TOWN_FARM2: {
            int eats = people / 2;
            int makes = (s->buildings[TOWN_FARM] * t->staple_per_month + s->buildings[TOWN_FARM2] * t->food2_per_month) *
                now.farms_staffed / 100;
            int more = batch_of(building) * (building == TOWN_FARM ? t->staple_per_month : t->food2_per_month);
            int covered = eats > 0 ? makes * 100 / eats : 100;
            int will = eats > 0 ? (makes + more) * 100 / eats : 100;
            if (covered < 100) {
                score += (will > 100 ? 100 : will) - covered + (now.food_months < 2 ? 30 : 0) +
                    (now.food_months <= 0 ? 100 : 0); // a famine comes before everything
            }
            if (building == TOWN_FARM2 && now.food_types < 2) {
                score += s->people[2] > 0 ? 15 : 0;
                snprintf(forecast, size, "a second food: villas can grow; farms feed %d%% -> %d%%", covered,
                    will > 999 ? 999 : will);
            } else {
                snprintf(forecast, size, "farms feed %d%% -> %d%% of the town", covered, will > 999 ? 999 : will);
            }
            if (building == TOWN_FARM2 && s->buildings[TOWN_FARM2] > 0 && covered >= 100) {
                score = 0;
            }
            break;
        }
        case TOWN_FOUNTAIN:
            snprintf(forecast, size, "water %d%% -> %d%% of homes", now.water, then.water);
            break;
        case TOWN_TEMPLE:
            snprintf(forecast, size, "%s; temples reach %d%% -> %d%%", s->buildings[TOWN_TEMPLE] < 2 ?
                "a second god, as villas need" : "another god", now.religion, then.religion);
            break;
        case TOWN_THEATRE:
        case TOWN_ARENA:
            snprintf(forecast, size, "entertainment %d -> %d (insulae need 25, villas 35)", now.entertainment,
                then.entertainment);
            break;
        case TOWN_CIVIC:
            snprintf(forecast, size, "schooling, doctors and baths %d%% -> %d%%", now.civic, then.civic);
            break;
        case TOWN_RAW:
        case TOWN_WORKSHOP: {
            int more = building == TOWN_RAW ? batch_of(building) * t->raw_per_month :
                batch_of(building) * t->workshop_per_month;
            int loads = more * 3 / TOWN_UNITS_PER_LOAD;
            if (building == TOWN_WORKSHOP && s->buildings[TOWN_WORKSHOP] * t->workshop_per_month >=
                s->buildings[TOWN_RAW] * t->raw_per_month) {
                loads = 0; // no raw material to work
            }
            score = loads * 8 + (s->order == TOWN_ORDER_EXPORT ? 25 : 0);
            if (now.unemployed > 10) {
                score += 15; // work for idle hands
            }
            if (building == TOWN_RAW && s->export_good >= 0) {
                snprintf(forecast, size, "more raw material for the %s workshops", town_good_name(s->export_good));
            } else if (loads == 0) {
                snprintf(forecast, size, "no raw material to work: it only gives idle hands jobs");
            } else {
                snprintf(forecast, size, "about %d more load%s of %s to ship each quarter", loads,
                    loads == 1 ? "" : "s", s->export_good >= 0 ? town_good_name(s->export_good) : "its trade good");
            }
            break;
        }
        default:
            break;
    }
    if (building != TOWN_HOUSING && building != TOWN_RAW && building != TOWN_WORKSHOP && then.jobs > now.workers) {
        score -= 10; // not enough hands to staff it
    }
    if (s->order == TOWN_ORDER_EXPORT && building != TOWN_RAW && building != TOWN_WORKSHOP) {
        score -= 10;
    }
    return score;
}

void town_plan_menu(const town_state *s, const town_tables *t, town_menu *menu)
{
    memset(menu, 0, sizeof(*menu));
    int scores[TOWN_BUILDINGS];
    char forecasts[TOWN_BUILDINGS][120];
    for (int b = 0; b < TOWN_BUILDINGS; b++) {
        int plots = b == TOWN_HOUSING ? 2 : 1;
        int possible = s->project < 0 && s->land >= plots && !(b == TOWN_WORKSHOP && s->export_good < 0) &&
            !(b == TOWN_TEMPLE && s->buildings[TOWN_TEMPLE] >= 5);
        scores[b] = possible ? option_score(s, t, b, forecasts[b], sizeof(forecasts[b])) : -1;
    }
    // Most useful first, up to five; then "save the money"
    while (menu->count < TOWN_MENU_MAX - 1) {
        int best = -1;
        for (int b = 0; b < TOWN_BUILDINGS; b++) {
            if (scores[b] > 0 && (best < 0 || scores[b] > scores[best])) {
                best = b;
            }
        }
        if (best < 0) {
            break;
        }
        town_option *o = &menu->options[menu->count++];
        o->building = best;
        o->cost = t->cost[best];
        o->needs_grant = o->cost > s->treasury;
        if (!o->needs_grant && o->cost > s->treasury - 100) {
            int used = (int) strlen(forecasts[best]);
            snprintf(forecasts[best] + used, sizeof(forecasts[best]) - used, ", which empties the treasury");
        }
        o->months = t->build_months[best];
        snprintf(o->forecast, sizeof(o->forecast), "%s", forecasts[best]);
        scores[best] = -1;
    }
    town_option *save = &menu->options[menu->count++];
    save->building = -1;
    snprintf(save->forecast, sizeof(save->forecast), "keep the treasury (%d denarii) for later", s->treasury);
}

int town_plan_rule_pick(const town_state *s, const town_menu *menu, int trait)
{
    int save = menu->count - 1;
    if (s->order == TOWN_ORDER_SAVE && !(menu->count > 1 && s->mood < 35)) {
        return save;
    }
    int first_affordable = -1, first = menu->count > 1 ? 0 : save, priciest = -1;
    for (int i = 0; i < menu->count - 1; i++) {
        if (!menu->options[i].needs_grant && first_affordable < 0) {
            first_affordable = i;
        }
        if (i < 3 && (priciest < 0 || menu->options[i].cost > menu->options[priciest].cost)) {
            priciest = i;
        }
    }
    switch (trait) {
        case TOWN_TRAIT_MISER:
            return first_affordable >= 0 && menu->options[first_affordable].cost * 3 <= s->treasury ?
                first_affordable : save;
        case TOWN_TRAIT_BUILDER:
            // He builds whatever he can now, and asks the capital only when nothing is affordable
            return first_affordable >= 0 && first_affordable < 3 ? first_affordable : first;
        case TOWN_TRAIT_AMBITIOUS:
            return priciest >= 0 ? priciest : save;
        default:
            // He saves up for what matters most rather than buying whatever is cheap
            return first_affordable >= 0 && first_affordable < 2 ? first_affordable : save;
    }
}

int town_plan_parse(const char *json, const town_menu *menu, char *why, int why_size)
{
    why[0] = 0;
    if (!json) {
        return -1;
    }
    // Models sometimes wrap JSON in a code fence: take the outermost braces
    const char *start = strchr(json, '{');
    const char *end = strrchr(json, '}');
    if (!start || !end || end < start) {
        return -1;
    }
    char text[1024];
    int length = (int) (end - start + 1);
    if (length >= (int) sizeof(text)) {
        return -1;
    }
    memcpy(text, start, length);
    text[length] = 0;
    cJSON *root = cJSON_Parse(text);
    int result = -1;
    if (cJSON_IsObject(root) && cJSON_GetArraySize(root) == 2) {
        const cJSON *pick = cJSON_GetObjectItemCaseSensitive(root, "pick");
        const cJSON *reason = cJSON_GetObjectItemCaseSensitive(root, "why");
        if (cJSON_IsNumber(pick) && cJSON_IsString(reason) && reason->valuestring[0] &&
            pick->valueint >= 1 && pick->valueint <= menu->count && pick->valuedouble == (double) pick->valueint) {
            result = pick->valueint - 1;
            int n = 0;
            for (const char *c = reason->valuestring; *c && n < why_size - 1; c++) {
                unsigned char ch = (unsigned char) *c;
                why[n++] = ch >= 32 && ch < 127 ? (char) ch : ch == '\n' ? ' ' : '?';
            }
            why[n] = 0;
        }
    }
    cJSON_Delete(root);
    return result;
}

const char *town_trait_name(int trait)
{
    static const char *NAMES[] = { "honest", "greedy", "ambitious", "timid", "builder", "miser" };
    return trait >= 0 && trait < TOWN_TRAITS ? NAMES[trait] : "honest";
}
