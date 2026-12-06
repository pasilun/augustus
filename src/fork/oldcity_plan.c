#include "fork/oldcity_plan.h"

#include "building/type.h"
#include "cJSON/cJSON.h"

#include <stdarg.h>
#include <stdio.h>
#include <string.h>

// holding_sim.h's risks, repeated so this file stays free of game code
enum { RISK_NONE = 0, RISK_FIRE = 1, RISK_HEALTH = 2, RISK_COLLAPSE = 3 };

const char *oldcity_building_name(int type)
{
    switch (type) {
        case BUILDING_WHEAT_FARM: return "a wheat farm";
        case BUILDING_VEGETABLE_FARM: return "a vegetable farm";
        case BUILDING_FRUIT_FARM: return "a fruit farm";
        case BUILDING_OLIVE_FARM: return "an olive farm";
        case BUILDING_VINES_FARM: return "a vineyard";
        case BUILDING_PIG_FARM: return "a pig farm";
        case BUILDING_MARBLE_QUARRY: return "a marble quarry";
        case BUILDING_IRON_MINE: return "an iron mine";
        case BUILDING_TIMBER_YARD: return "a timber yard";
        case BUILDING_CLAY_PIT: return "a clay pit";
        case BUILDING_WINE_WORKSHOP: return "a wine workshop";
        case BUILDING_OIL_WORKSHOP: return "an oil workshop";
        case BUILDING_WEAPONS_WORKSHOP: return "a weapons workshop";
        case BUILDING_FURNITURE_WORKSHOP: return "a furniture workshop";
        case BUILDING_POTTERY_WORKSHOP: return "a pottery workshop";
        case BUILDING_PREFECTURE: return "a prefecture";
        case BUILDING_DOCTOR: return "a doctor's clinic";
        case BUILDING_ENGINEERS_POST: return "an engineer's post";
        case BUILDING_GOLD_MINE: return "a gold mine";
        case BUILDING_SAND_PIT: return "a sand pit";
        case BUILDING_STONE_QUARRY: return "a stone quarry";
        case BUILDING_CONCRETE_MAKER: return "a concrete maker";
        case BUILDING_BRICKWORKS: return "a brickworks";
        default: return "a workshop";
    }
}

const char *oldcity_god_name(int god)
{
    static const char *NAMES[5] = { "Ceres", "Neptune", "Mercury", "Mars", "Venus" };
    return god >= 0 && god < 5 ? NAMES[god] : "the gods";
}

static const char *TRAIT_NAMES[OLDCITY_TRAITS] = { "builder", "cautious", "greedy" };

const char *oldcity_trait_name(int trait)
{
    return trait >= 0 && trait < OLDCITY_TRAITS ? TRAIT_NAMES[trait] : "builder";
}

const char *oldcity_trait_line(int trait)
{
    switch (trait) {
        case OLDCITY_TRAIT_CAUTIOUS:
            return "You fear disaster more than you love glory: you guard against every risk you see, keep the gods "
                "and Caesar content, mend what is broken and keep a full chest; you build only when the treasury is "
                "deep. You talk of prudence.";
        case OLDCITY_TRAIT_GREEDY:
            return "You love a full purse, the city's and quietly your own: you raise taxes while the people bear it, "
                "build what sells, and keep Caesar sweet, for his favour pays. You guard against a risk only when it grows "
                "large, because ruins pay no tax. You talk of profit.";
        default:
            return "You want the city bigger and busier: idle hands put to work, new workshops and farms; you prepare "
                "against a risk only when it grows large, and ask the capital for money without shame. You talk of stone and crews.";
    }
}

static void add(oldcity_menu *m, int kind, int cost, const char *format, ...)
{
    if (m->count >= OLDCITY_MAX_OPTIONS) {
        return;
    }
    oldcity_option *o = &m->options[m->count++];
    memset(o, 0, sizeof(*o));
    o->kind = kind;
    o->cost = cost;
    va_list args;
    va_start(args, format);
    vsnprintf(o->text, sizeof(o->text), format, args);
    va_end(args);
}

static void add_prepare(oldcity_menu *m, int risk, const holding_menu_item *item, const char *format, int count)
{
    if (!item->type) {
        return;
    }
    char why[120];
    snprintf(why, sizeof(why), format, count);
    add(m, OLDCITY_OPT_PREPARE, item->cost, "Build %s %s, and put them first for workers (%d denarii).",
        oldcity_building_name(item->type), why, item->cost);
    m->options[m->count - 1].risk = risk;
    m->options[m->count - 1].item = *item;
}

void oldcity_plan_menu(const holding_report *r, oldcity_menu *m)
{
    memset(m, 0, sizeof(*m));
    if (r->fire_risk >= OLDCITY_RISK_SHOWN) {
        add_prepare(m, RISK_FIRE, &r->prepare_fire, "where no prefect reaches (%d buildings at risk of fire)",
            r->fire_risk);
    }
    if (r->collapse_risk >= OLDCITY_RISK_SHOWN) {
        add_prepare(m, RISK_COLLAPSE, &r->prepare_collapse, "where no engineer reaches (%d buildings cracking)",
            r->collapse_risk);
    }
    if (r->no_doctor >= OLDCITY_NO_DOCTOR_SHOWN && (r->health < 70 || r->ev_sickness)) {
        add_prepare(m, RISK_HEALTH, &r->prepare_health, "for the %d people no doctor reaches", r->no_doctor);
    }
    if (r->request_can_comply && r->request_id >= 0) {
        add(m, OLDCITY_OPT_COMPLY, 0, "Send Caesar what he asks for now (due in %d months; his favour is %d).",
            r->request_months, r->favor);
        m->options[m->count - 1].request = r->request_id;
    }
    if (r->angry_god >= 0 && r->festival_cost > 0) {
        add(m, OLDCITY_OPT_FESTIVAL, r->festival_cost, "Hold a small festival for %s, who is %s (%d denarii).",
            oldcity_god_name(r->angry_god), r->god_bolts ? "wrathful" : "unhappy", r->festival_cost);
    }
    for (int i = 0; i < r->n_growth && i < 3; i++) {
        const holding_menu_item *g = &r->growth[i];
        add(m, OLDCITY_OPT_BUILD, g->cost, "Build %s (%d denarii): work for about %d of the %d idle hands%s.",
            oldcity_building_name(g->type), g->cost, g->workers, r->idle_workers,
            g->is_food ? ", and more food" : "");
        m->options[m->count - 1].item = *g;
    }
    if (r->ruins > 0) {
        int estimate = r->ruins * 25;
        add(m, OLDCITY_OPT_REPAIR, estimate, "Rebuild the %d ruin%s, houses first (about %d denarii).", r->ruins,
            r->ruins == 1 ? "" : "s", estimate);
    }
    if (r->tax < 20 && r->mood >= 45) {
        add(m, OLDCITY_OPT_TAX_UP, 0, "Raise taxes: more tribute and treasury, people a little less content.");
    }
    if (r->tax >= 4 && r->mood < 60) {
        add(m, OLDCITY_OPT_TAX_DOWN, 0, "Lower taxes: people happier, less tribute.");
    }
    if (r->treasury < OLDCITY_ASK_BELOW) {
        add(m, OLDCITY_OPT_ASK, 0, "Ask the capital for %d denarii (the treasury holds %d).", OLDCITY_ASK_AMOUNT,
            r->treasury);
        m->options[m->count - 1].amount = OLDCITY_ASK_AMOUNT;
    }
    add(m, OLDCITY_OPT_SAVE, 0, "Do nothing more this quarter and keep the treasury (%d denarii).", r->treasury);
}

static int append(char *out, int size, int len, const char *text)
{
    if (len >= size - 1) {
        return len;
    }
    return len + snprintf(out + len, size - len, "%s%s", len ? "; " : "", text);
}

static const char *count_words(int n, const char *one, const char *many, char *buf, int size)
{
    static const char *WORDS[] = { "no", "one", "two", "three", "four", "five", "six" };
    if (n == 1) {
        snprintf(buf, size, "%s %s", WORDS[1], one);
    } else if (n < 7) {
        snprintf(buf, size, "%s %s", WORDS[n], many);
    } else {
        snprintf(buf, size, "many %s", many);
    }
    return buf;
}

void oldcity_plan_events(const holding_report *r, char *out, int size)
{
    int len = 0;
    char buf[64];
    out[0] = 0;
    if (r->ev_fires) {
        len = append(out, size, len, count_words(r->ev_fires, "fire", "fires", buf, sizeof(buf)));
    }
    if (r->ev_collapses) {
        len = append(out, size, len, count_words(r->ev_collapses, "building collapsed", "buildings collapsed", buf,
            sizeof(buf)));
    }
    if (r->ev_sickness) {
        len = append(out, size, len, "sickness in the houses");
    }
    if (r->ev_riots) {
        len = append(out, size, len, "riots in the streets");
    }
    if (r->ev_god_wrath) {
        len = append(out, size, len, "a god struck the city in wrath");
    } else if (r->ev_gods_unhappy) {
        len = append(out, size, len, "the temples grumble");
    }
    if (r->ev_caesar_request) {
        len = append(out, size, len, "Caesar sent a request");
    }
    if (r->ev_caesar_wrath) {
        len = append(out, size, len, "Caesar is angry with the city");
    }
    if (r->ev_food_short) {
        len = append(out, size, len, "food ran short");
    }
    if (r->ev_debt) {
        len = append(out, size, len, "the treasury fell into debt");
    }
    if (r->ev_prices || r->ev_wages) {
        len = append(out, size, len, "Rome changed prices or wages");
    }
    if (!len) {
        snprintf(out, size, "A quiet quarter.");
    } else if (len < size - 1) {
        out[0] = (char) (out[0] >= 'a' && out[0] <= 'z' ? out[0] - 32 : out[0]);
        snprintf(out + len, size - len, ".");
    }
}

void oldcity_plan_concerns(const holding_report *r, char *out, int size)
{
    int len = 0;
    char buf[120];
    out[0] = 0;
    if (r->fire_risk >= OLDCITY_RISK_SHOWN) {
        snprintf(buf, sizeof(buf), "%d buildings no prefect reaches", r->fire_risk);
        len = append(out, size, len, buf);
    }
    if (r->collapse_risk >= OLDCITY_RISK_SHOWN) {
        snprintf(buf, sizeof(buf), "%d buildings cracking, no engineer near", r->collapse_risk);
        len = append(out, size, len, buf);
    }
    if (r->no_doctor >= OLDCITY_NO_DOCTOR_SHOWN) {
        snprintf(buf, sizeof(buf), "%d people without a doctor", r->no_doctor);
        len = append(out, size, len, buf);
    }
    if (r->angry_god >= 0) {
        snprintf(buf, sizeof(buf), "%s is %s", oldcity_god_name(r->angry_god), r->god_bolts ? "wrathful" : "unhappy");
        len = append(out, size, len, buf);
    }
    if (r->request_id >= 0 && r->request_amount > 0) {
        snprintf(buf, sizeof(buf), "Caesar's request is due in %d months%s", r->request_months,
            r->request_can_comply ? "" : ", and the city lacks the goods");
        len = append(out, size, len, buf);
    }
    if (r->food_months < 2) {
        len = append(out, size, len, "little food in store");
    }
    if (len && len < size - 1) {
        snprintf(out + len, size - len, ".");
    }
}

static int find(const oldcity_menu *m, int kind, int nth)
{
    for (int i = 0; i < m->count; i++) {
        if (m->options[i].kind == kind && nth-- == 0) {
            return i;
        }
    }
    return -1;
}

static int take(int *picks, int n, int index, const oldcity_menu *m, int *budget)
{
    if (index < 0 || n >= OLDCITY_MAX_PICKS) {
        return n;
    }
    for (int i = 0; i < n; i++) {
        if (picks[i] == index) {
            return n;
        }
    }
    int cost = m->options[index].cost;
    if (cost > *budget) {
        return n;
    }
    *budget -= cost;
    picks[n] = index;
    return n + 1;
}

static int prepare_for(const oldcity_menu *m, int risk)
{
    for (int i = 0; i < m->count; i++) {
        if (m->options[i].kind == OLDCITY_OPT_PREPARE && m->options[i].risk == risk) {
            return i;
        }
    }
    return -1;
}

#define LARGE_RISK 12  /**< buildings at risk before a builder or a greedy governor guards against it */

int oldcity_plan_rule(const oldcity_menu *m, const holding_report *r, int trait, int *picks)
{
    int budget = r->treasury - OLDCITY_RESERVE;
    if (budget < 0) {
        budget = 0;
    }
    int n = 0;
    switch (trait) {
        case OLDCITY_TRAIT_CAUTIOUS:
            n = take(picks, n, prepare_for(m, RISK_FIRE), m, &budget);
            n = take(picks, n, prepare_for(m, RISK_COLLAPSE), m, &budget);
            n = take(picks, n, find(m, OLDCITY_OPT_COMPLY, 0), m, &budget);
            n = take(picks, n, find(m, OLDCITY_OPT_FESTIVAL, 0), m, &budget);
            n = take(picks, n, prepare_for(m, RISK_HEALTH), m, &budget);
            n = take(picks, n, find(m, OLDCITY_OPT_REPAIR, 0), m, &budget);
            if (r->mood < 45) {
                n = take(picks, n, find(m, OLDCITY_OPT_TAX_DOWN, 0), m, &budget);
            }
            if (r->treasury > 2000) {
                n = take(picks, n, find(m, OLDCITY_OPT_BUILD, 0), m, &budget);
            }
            if (!n && r->treasury < OLDCITY_ASK_BELOW / 2) {
                n = take(picks, n, find(m, OLDCITY_OPT_ASK, 0), m, &budget);
            }
            break;
        case OLDCITY_TRAIT_GREEDY:
            if (r->mood >= 55) {
                n = take(picks, n, find(m, OLDCITY_OPT_TAX_UP, 0), m, &budget);
            }
            n = take(picks, n, find(m, OLDCITY_OPT_COMPLY, 0), m, &budget);
            if (r->fire_risk >= LARGE_RISK) {
                n = take(picks, n, prepare_for(m, RISK_FIRE), m, &budget);
            }
            if (r->god_bolts > 0) {
                n = take(picks, n, find(m, OLDCITY_OPT_FESTIVAL, 0), m, &budget);
            }
            for (int i = 0; n < OLDCITY_MAX_PICKS; i++) { // what sells, not food
                int b = find(m, OLDCITY_OPT_BUILD, i);
                if (b < 0) {
                    break;
                }
                if (!m->options[b].item.is_food) {
                    n = take(picks, n, b, m, &budget);
                    break;
                }
            }
            n = take(picks, n, find(m, OLDCITY_OPT_ASK, 0), m, &budget);
            break;
        default: // builder
            if (r->fire_risk >= LARGE_RISK) {
                n = take(picks, n, prepare_for(m, RISK_FIRE), m, &budget);
            }
            if (r->collapse_risk >= LARGE_RISK) {
                n = take(picks, n, prepare_for(m, RISK_COLLAPSE), m, &budget);
            }
            n = take(picks, n, find(m, OLDCITY_OPT_BUILD, 0), m, &budget);
            n = take(picks, n, find(m, OLDCITY_OPT_BUILD, 1), m, &budget);
            n = take(picks, n, find(m, OLDCITY_OPT_REPAIR, 0), m, &budget);
            n = take(picks, n, find(m, OLDCITY_OPT_ASK, 0), m, &budget);
            break;
    }
    if (!n) {
        picks[n++] = find(m, OLDCITY_OPT_SAVE, 0);
    }
    return n;
}

int oldcity_plan_parse(const char *text, const oldcity_menu *m, int treasury, int *picks, char *why, int size)
{
    if (!text) {
        return 0;
    }
    const char *open = strchr(text, '{');
    const char *close = strrchr(text, '}');
    if (!open || !close || close < open) {
        return 0;
    }
    char json[1024];
    int len = (int) (close - open + 1);
    if (len >= (int) sizeof(json)) {
        return 0;
    }
    memcpy(json, open, len);
    json[len] = 0;
    cJSON *root = cJSON_Parse(json);
    if (!root) {
        return 0;
    }
    int n = 0;
    int budget = treasury;
    const cJSON *arr = cJSON_GetObjectItemCaseSensitive(root, "picks");
    const cJSON *p;
    cJSON_ArrayForEach(p, arr) {
        if (!cJSON_IsNumber(p)) {
            continue;
        }
        int index = (int) p->valuedouble - 1;
        if (index < 0 || index >= m->count) {
            continue;
        }
        n = take(picks, n, index, m, &budget); // never past his treasury
    }
    const cJSON *w = cJSON_GetObjectItemCaseSensitive(root, "why");
    if (why && size > 0) {
        why[0] = 0;
        if (cJSON_IsString(w) && w->valuestring) {
            snprintf(why, size, "%s", w->valuestring);
        }
    }
    cJSON_Delete(root);
    if (n && why && !why[0]) {
        return 0; // a choice without a reason is no letter
    }
    return n;
}

int oldcity_plan_actions(const oldcity_menu *m, const int *picks, int n, holding_action *out, int *ask)
{
    int count = 0;
    if (ask) {
        *ask = 0;
    }
    for (int i = 0; i < n; i++) {
        if (picks[i] < 0 || picks[i] >= m->count) {
            continue;
        }
        const oldcity_option *o = &m->options[picks[i]];
        holding_action a;
        memset(&a, 0, sizeof(a));
        switch (o->kind) {
            case OLDCITY_OPT_PREPARE:
                a.kind = HOLDING_ACT_PREPARE;
                a.arg = o->risk;
                a.type = o->item.type;
                a.x = o->item.x;
                a.y = o->item.y;
                break;
            case OLDCITY_OPT_FESTIVAL:
                a.kind = HOLDING_ACT_FESTIVAL;
                break;
            case OLDCITY_OPT_COMPLY:
                a.kind = HOLDING_ACT_COMPLY;
                a.arg = o->request;
                break;
            case OLDCITY_OPT_BUILD:
                a.kind = HOLDING_ACT_BUILD;
                a.type = o->item.type;
                a.x = o->item.x;
                a.y = o->item.y;
                break;
            case OLDCITY_OPT_REPAIR:
                a.kind = HOLDING_ACT_REPAIR;
                break;
            case OLDCITY_OPT_TAX_UP:
                a.kind = HOLDING_ACT_TAX;
                a.arg = 12;
                break;
            case OLDCITY_OPT_TAX_DOWN:
                a.kind = HOLDING_ACT_TAX;
                a.arg = 8;
                break;
            case OLDCITY_OPT_ASK:
                if (ask) {
                    *ask = o->amount;
                }
                continue;
            default:
                continue;
        }
        if (count < HOLDING_PROTO_MAX_ACTIONS) {
            out[count++] = a;
        }
    }
    return count;
}

void oldcity_plan_rule_why(const oldcity_menu *m, const int *picks, int n, int trait, char *why, int size)
{
    int kind = n > 0 && picks[0] >= 0 && picks[0] < m->count ? m->options[picks[0]].kind : OLDCITY_OPT_SAVE;
    const char *s;
    switch (kind) {
        case OLDCITY_OPT_PREPARE:
            s = trait == OLDCITY_TRAIT_CAUTIOUS ? "I would rather spend now than bury the city later." :
                trait == OLDCITY_TRAIT_GREEDY ? "Ruins pay no tax; we guard the streets." :
                "Too many roofs unguarded; the crews can wait a quarter.";
            break;
        case OLDCITY_OPT_FESTIVAL:
            s = "An angry god costs more than a festival.";
            break;
        case OLDCITY_OPT_COMPLY:
            s = trait == OLDCITY_TRAIT_GREEDY ? "Caesar's favour pays better than these goods." :
                "Caesar asked; the city answers.";
            break;
        case OLDCITY_OPT_BUILD:
            s = trait == OLDCITY_TRAIT_GREEDY ? "Idle hands earn nothing; this will sell." :
                "Idle hands and empty ground: we build.";
            break;
        case OLDCITY_OPT_REPAIR:
            s = "First we mend what is broken.";
            break;
        case OLDCITY_OPT_TAX_UP:
            s = "The people can bear a little more, and the chest needs it.";
            break;
        case OLDCITY_OPT_TAX_DOWN:
            s = "The people grumble; a lighter tax will quiet them.";
            break;
        case OLDCITY_OPT_ASK:
            s = "The chest is nearly empty; the capital must help.";
            break;
        default:
            s = "Nothing is worth the money this quarter.";
            break;
    }
    snprintf(why, size, "%s", s);
}

// ---- Empire mode step 1 ----

int oldcity_goods_loads(int loyalty)
{
    loyalty = loyalty < 0 ? 0 : loyalty > 100 ? 100 : loyalty;
    return 1 + loyalty * 7 / 100;
}

const char *oldcity_loyalty_word(int loyalty)
{
    return loyalty >= 75 ? "devoted" : loyalty >= 60 ? "loyal" : loyalty >= 40 ? "dutiful" : loyalty >= 25 ? "cool" :
        "resentful";
}

static int is_free(int x, int y, const int *tx, const int *ty, int nt, const int *px, const int *py, int np, int r)
{
    for (int i = 0; i < nt; i++) {
        if ((x - tx[i]) * (x - tx[i]) + (y - ty[i]) * (y - ty[i]) < r * r) {
            return 0;
        }
    }
    for (int i = 0; i < np; i++) {
        if ((x - px[i]) * (x - px[i]) + (y - py[i]) * (y - py[i]) < r * r) {
            return 0;
        }
    }
    return 1;
}

void oldcity_place_markers(const int *want_x, const int *want_y, int n, const int *taken_x, const int *taken_y,
    int n_taken, int radius, int *out_x, int *out_y)
{
    static const int DIRS[8][2] = { { 1, 0 }, { 0, 1 }, { -1, 0 }, { 0, -1 }, { 1, 1 }, { -1, 1 }, { -1, -1 },
        { 1, -1 } };
    for (int i = 0; i < n; i++) {
        out_x[i] = want_x[i];
        out_y[i] = want_y[i];
        if (is_free(want_x[i], want_y[i], taken_x, taken_y, n_taken, out_x, out_y, i, radius)) {
            continue;
        }
        int placed = 0;
        for (int ring = 1; ring <= 6 && !placed; ring++) {
            for (int d = 0; d < 8 && !placed; d++) {
                int x = want_x[i] + DIRS[d][0] * radius * ring;
                int y = want_y[i] + DIRS[d][1] * radius * ring;
                if (is_free(x, y, taken_x, taken_y, n_taken, out_x, out_y, i, radius)) {
                    out_x[i] = x;
                    out_y[i] = y;
                    placed = 1;
                }
            }
        }
    }
}

int oldcity_sidebar_compare(int by_name, const char *name_a, int prov_a, const char *name_b, int prov_b)
{
    if (by_name || (prov_a && prov_b)) {
        return strcmp(name_a, name_b);
    }
    return (prov_a != 0) - (prov_b != 0);
}

int oldcity_sidebar_matches(int trade_route_filter, int by_resource, int by_sells, int by_buys, int selected, int good)
{
    if (trade_route_filter) {
        return 0;
    }
    if (!by_resource && !by_sells && !by_buys) {
        return 1;
    }
    if (!(by_resource || by_sells) || good <= 0) {
        return 0;
    }
    return selected <= 0 || selected == good;
}

// ---- The province panel's report on the city ----

int oldcity_plan_built(const holding_report *r)
{
    if (r->built > 0) {
        return r->built;
    }
    return r->built_type ? 1 : 0;
}

const char *oldcity_mood_word(int mood)
{
    return mood >= 75 ? "happy" : mood >= 55 ? "content" : mood >= 40 ? "uneasy" : mood >= 20 ? "unhappy" :
        "on the edge of revolt";
}

static int put(char *out, int size, int len, const char *format, ...)
{
    if (len >= size - 1) {
        return len;
    }
    va_list args;
    va_start(args, format);
    int n = vsnprintf(out + len, size - len, format, args);
    va_end(args);
    return n < 0 ? len : len + n;
}

void oldcity_plan_did(const holding_report *r, char *out, int size)
{
    int len = 0;
    out[0] = 0;
    int built = oldcity_plan_built(r);
    if (built == 1) {
        len = put(out, size, len, "built %s", oldcity_building_name(r->built_type));
    } else if (built > 1) {
        len = put(out, size, len, "built %d buildings, the last %s", built, oldcity_building_name(r->built_type));
    }
    if (r->repaired > 0) {
        len = put(out, size, len, "%srebuilt %d ruin%s", len ? ", " : "", r->repaired, r->repaired == 1 ? "" : "s");
    }
    if (r->festival) {
        len = put(out, size, len, "%sheld a festival", len ? ", " : "");
    }
    if (r->complied) {
        len = put(out, size, len, "%ssent Caesar his request", len ? ", " : "");
    }
    if (r->tribute > 0) {
        len = put(out, size, len, "%ssent %d Dn home", len ? ", " : "", r->tribute);
    }
    if (!len) {
        snprintf(out, size, "kept the books and built nothing");
    }
}

static int summary(const holding_report *r, int prev_population, int built_total, int me,
    char clauses[OLDCITY_CLAUSES][OLDCITY_CLAUSE_LENGTH])
{
    const char *he = me ? "I" : "he";
    int n = 0;
    char buf[OLDCITY_CLAUSE_LENGTH];
    int change = prev_population > 0 ? r->population - prev_population : 0;
    if (change != 0) {
        snprintf(clauses[n++], OLDCITY_CLAUSE_LENGTH, "%d people (%s %d), %s.", r->population,
            change < 0 ? "down" : "up", change < 0 ? -change : change, oldcity_mood_word(r->mood));
    } else {
        snprintf(clauses[n++], OLDCITY_CLAUSE_LENGTH, "%d people, %s.", r->population, oldcity_mood_word(r->mood));
    }
    if (r->treasury >= 0) {
        snprintf(clauses[n++], OLDCITY_CLAUSE_LENGTH, "Treasury %d Dn.", r->treasury);
    } else {
        snprintf(clauses[n++], OLDCITY_CLAUSE_LENGTH, "In debt by %d Dn.", -r->treasury);
    }
    if (built_total > 0) {
        snprintf(clauses[n++], OLDCITY_CLAUSE_LENGTH, "%d buildings, %d built since %s took charge.", r->buildings,
            built_total, he);
    } else {
        snprintf(clauses[n++], OLDCITY_CLAUSE_LENGTH, "%d buildings, none built since %s took charge.",
            r->buildings, he);
    }
    oldcity_plan_did(r, buf, sizeof(buf));
    snprintf(clauses[n++], OLDCITY_CLAUSE_LENGTH, "Last quarter %s %s.", he, buf);
    oldcity_plan_concerns(r, buf, sizeof(buf));
    if (buf[0]) {
        snprintf(clauses[n++], OLDCITY_CLAUSE_LENGTH, "%s concerned: %s", me ? "I am" : "He is", buf);
    }
    oldcity_plan_events(r, buf, sizeof(buf));
    if (strcmp(buf, "A quiet quarter.") != 0 && buf[0]) {
        buf[0] = (char) (buf[0] >= 'A' && buf[0] <= 'Z' ? buf[0] + 32 : buf[0]);
        snprintf(clauses[n++], OLDCITY_CLAUSE_LENGTH, "It brought %s", buf);
    }
    return n;
}

int oldcity_plan_summary(const holding_report *r, int prev_population, int built_total,
    char clauses[OLDCITY_CLAUSES][OLDCITY_CLAUSE_LENGTH])
{
    return summary(r, prev_population, built_total, 0, clauses);
}

void oldcity_plan_report_letter(const holding_report *r, int prev_population, int built_total, const char *why,
    const char *city, const char *governor, char *out, int size)
{
    char clauses[OLDCITY_CLAUSES][OLDCITY_CLAUSE_LENGTH];
    int n = summary(r, prev_population, built_total, 1, clauses);
    int len = put(out, size, 0, "You asked how %s fares. ", city);
    for (int i = 0; i < n; i++) {
        len = put(out, size, len, "%s ", clauses[i]);
    }
    if (why && why[0]) {
        len = put(out, size, len, "%s ", why);
    }
    put(out, size, len, "%s, governor.", governor);
}
