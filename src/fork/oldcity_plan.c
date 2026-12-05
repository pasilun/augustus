#include "fork/oldcity_plan.h"

#include "building/type.h"
#include "cJSON/cJSON.h"

#include <stdarg.h>
#include <stdio.h>
#include <string.h>

// holding_sim.h's threats, repeated so this file stays free of game code
enum { THREAT_NONE = 0, THREAT_FIRE = 1, THREAT_SICKNESS = 2, THREAT_LEVY = 3 };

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
        case BUILDING_GOLD_MINE: return "a gold mine";
        case BUILDING_SAND_PIT: return "a sand pit";
        case BUILDING_STONE_QUARRY: return "a stone quarry";
        case BUILDING_CONCRETE_MAKER: return "a concrete maker";
        case BUILDING_BRICKWORKS: return "a brickworks";
        default: return "a workshop";
    }
}

const char *oldcity_threat_words(int kind)
{
    switch (kind) {
        case THREAT_FIRE: return "a fire season";
        case THREAT_SICKNESS: return "a sickness";
        case THREAT_LEVY: return "a grain levy";
        default: return "nothing";
    }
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
            return "You fear disaster more than you love glory: you prepare for every threat Rome warns of, mend what "
                "is broken and keep a full chest; you build only when the treasury is deep. You talk of prudence.";
        case OLDCITY_TRAIT_GREEDY:
            return "You love a full purse, the city's and quietly your own: you raise taxes while the people bear it, "
                "build what sells. When Rome calls a threat severe, you always prepare first, because ruins pay no tax. You "
                "talk of profit.";
        default:
            return "You want the city bigger and busier: idle hands put to work, new workshops and farms; you prepare "
                "only when Rome calls a threat severe, and ask the capital for money without shame. You talk of stone and crews.";
    }
}

static const char *severity_word(int severity)
{
    return severity >= 3 ? "severe" : severity == 2 ? "serious" : "mild";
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

void oldcity_plan_menu(const holding_report *r, const oldcity_forecast *f, oldcity_menu *m)
{
    memset(m, 0, sizeof(*m));
    int threat = f ? f->kind : THREAT_NONE;
    if (threat == THREAT_FIRE || threat == THREAT_SICKNESS) {
        const holding_menu_item *item = threat == THREAT_FIRE ? &r->prepare_fire : &r->prepare_sickness;
        const char *staff = threat == THREAT_FIRE ? "prefects" : "doctors";
        if (item->type) {
            add(m, OLDCITY_OPT_PREPARE, item->cost, "Prepare for the %s %s: build %s by the houses most at "
                "risk (%d denarii) and put %s first for workers.", severity_word(f->severity),
                oldcity_threat_words(threat) + 2,
                oldcity_building_name(item->type), item->cost, staff);
            m->options[m->count - 1].item = *item;
        } else {
            add(m, OLDCITY_OPT_PREPARE, 0, "Prepare for the %s %s: put %s first for workers (no free plot "
                "for more).", severity_word(f->severity), oldcity_threat_words(threat) + 2, staff);
        }
        m->options[m->count - 1].threat = threat;
    } else if (threat == THREAT_LEVY && r->grain_price > 0) {
        int cost = OLDCITY_GRAIN_LOADS * r->grain_price;
        add(m, OLDCITY_OPT_PREPARE, cost, "Prepare for the %s grain levy: buy %d loads of food at Rome's price "
            "(%d denarii) and put farms first for workers.", severity_word(f->severity), OLDCITY_GRAIN_LOADS, cost);
        m->options[m->count - 1].threat = threat;
        m->options[m->count - 1].loads = OLDCITY_GRAIN_LOADS;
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

int oldcity_plan_rule(const oldcity_menu *m, const holding_report *r, const oldcity_forecast *f, int trait,
    int *picks)
{
    int budget = r->treasury - OLDCITY_RESERVE;
    if (budget < 0) {
        budget = 0;
    }
    int n = 0;
    int severe = f && f->severity >= 3;
    switch (trait) {
        case OLDCITY_TRAIT_CAUTIOUS:
            n = take(picks, n, find(m, OLDCITY_OPT_PREPARE, 0), m, &budget);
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
            if (severe) {
                n = take(picks, n, find(m, OLDCITY_OPT_PREPARE, 0), m, &budget);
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
            if (severe) {
                n = take(picks, n, find(m, OLDCITY_OPT_PREPARE, 0), m, &budget);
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
                if (o->loads > 0) {
                    a.kind = HOLDING_ACT_BUY_GRAIN;
                    a.arg = o->loads;
                    // and labour to the farms: a second action if there is room
                    if (count < HOLDING_PROTO_MAX_ACTIONS - 1) {
                        holding_action p;
                        memset(&p, 0, sizeof(p));
                        p.kind = HOLDING_ACT_PREPARE;
                        p.arg = o->threat;
                        out[count++] = p;
                    }
                } else {
                    a.kind = HOLDING_ACT_PREPARE;
                    a.arg = o->threat;
                    a.type = o->item.type;
                    a.x = o->item.x;
                    a.y = o->item.y;
                }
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
            s = trait == OLDCITY_TRAIT_CAUTIOUS ? "Rome has warned us, and I would rather spend now than bury the city later." :
                trait == OLDCITY_TRAIT_GREEDY ? "Ruins pay no tax; we prepare." : "Rome's warning is too grave to ignore.";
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
