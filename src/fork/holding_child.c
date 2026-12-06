#include "fork/holding_child.h"

#include "building/warehouse.h"
#include "city/resource.h"
#include "fork/empire_mode.h"
#include "fork/save_ext.h"
#include "game/resource.h"

#include "building/properties.h"
#include "city/finance.h"
#include "city/victory.h"
#include "city/message.h"
#include "fork/holding_proto.h"
#include "fork/holding_sim.h"
#include "fork/simulate.h"
#include "game/file.h"
#include "game/time.h"
#include "scenario/invasion.h"

#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

int fork_holding_child_requested(void)
{
    const char *v = getenv("FORK_HOLDING_CHILD");
    return v && *v && strcmp(v, "0") != 0;
}

static double now_ms(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return ts.tv_sec * 1000.0 + ts.tv_nsec / 1000000.0;
}

// The game's own messages this quarter: what the player would have read (fork_on_city_message, in the child)
static holding_report *counting;

void fork_holding_child_on_message(int type)
{
    holding_report *r = counting;
    if (!r) {
        return;
    }
    switch (type) {
        case MESSAGE_FIRE: r->ev_fires++; break;
        case MESSAGE_COLLAPSED_BUILDING: r->ev_collapses++; break;
        case MESSAGE_HEALTH_ILLNESS: case MESSAGE_HEALTH_DISEASE: case MESSAGE_HEALTH_PESTILENCE: r->ev_sickness++; break;
        case MESSAGE_RIOT: case MESSAGE_LOCAL_UPRISING: r->ev_riots++; break;
        case MESSAGE_WRATH_OF_CERES: case MESSAGE_WRATH_OF_NEPTUNE_NO_SEA_TRADE: case MESSAGE_WRATH_OF_MERCURY:
        case MESSAGE_WRATH_OF_MARS_NO_MILITARY: case MESSAGE_WRATH_OF_VENUS: case MESSAGE_WRATH_OF_NEPTUNE:
        case MESSAGE_WRATH_OF_MARS: case MESSAGE_GODS_WRATHFUL: r->ev_god_wrath++; break;
        case MESSAGE_GODS_UNHAPPY: r->ev_gods_unhappy++; break;
        case MESSAGE_CAESAR_REQUESTS_GOODS: case MESSAGE_CAESAR_REQUESTS_MONEY: case MESSAGE_CAESAR_REQUESTS_ARMY:
            r->ev_caesar_request++; break;
        case MESSAGE_CAESAR_WRATH: r->ev_caesar_wrath++; break;
        case MESSAGE_PRICE_INCREASED: case MESSAGE_PRICE_DECREASED: r->ev_prices++; break;
        case MESSAGE_CITY_IN_DEBT: case MESSAGE_CITY_IN_DEBT_AGAIN: r->ev_debt++; break;
        case MESSAGE_NOT_ENOUGH_FOOD: case MESSAGE_FOOD_NOT_DELIVERED: r->ev_food_short++; break;
        case MESSAGE_ROME_RAISES_WAGES: case MESSAGE_ROME_LOWERS_WAGES: r->ev_wages++; break;
        default: break;
    }
}

static int build_at(int type, int x, int y)
{
    if (type <= 0 || type >= BUILDING_TYPE_MAX) {
        return 0;
    }
    holding_growth_option o;
    memset(&o, 0, sizeof(o));
    o.type = type;
    o.cost = model_get_building(type)->cost;
    o.plots = 1;
    o.x[0] = x;
    o.y[0] = y;
    return holding_sim_build(&o, 0);
}

static void item_from_option(holding_menu_item *m, const holding_growth_option *o)
{
    memset(m, 0, sizeof(*m));
    if (!o || !o->plots) {
        return;
    }
    m->type = o->type;
    m->cost = o->cost;
    m->workers = o->workers;
    m->x = o->x[0];
    m->y = o->y[0];
    m->is_food = o->is_food;
}

/** The goods tribute: up to half of what its warehouses hold of the good, as the city's own stores show it */
static void take_goods(const holding_command *c, holding_report *r)
{
    city_resource_calculate_warehouse_stocks();
    for (int res = RESOURCE_MIN; res < RESOURCE_MAX; res++) {
        int loads = building_warehouses_count_available_resource(res, 0, 0);
        if (loads > r->best_good_loads) {
            r->best_good = res;
            r->best_good_loads = loads;
        }
    }
    int good = c->good > RESOURCE_NONE && c->good < RESOURCE_MAX ? c->good : r->best_good;
    if (good <= RESOURCE_NONE) {
        return;
    }
    int stock = building_warehouses_count_available_resource(good, 0, 0);
    int send = c->goods_loads < stock / 2 ? c->goods_loads : stock / 2;
    if (send > 0) {
        int left = building_warehouses_remove_resource(good, send);
        r->goods_sent = send - left;
        r->goods_resource = good;
        city_resource_calculate_warehouse_stocks();
    }
    r->good_stock = building_warehouses_count_available_resource(good, 0, 0);
    if (!r->goods_resource) {
        r->goods_resource = good;
    }
}

static void run_quarter(const holding_command *c, holding_report *r)
{
    double start = now_ms();
    if (game_file_load_saved_game(c->in) != FILE_LOAD_SUCCESS) {
        r->ok = 0;
        snprintf(r->error, sizeof(r->error), "cannot load the holding's save");
        return;
    }
    // A city kept from the victory dialog was saved in its won state: like a player who chose "Continue
    // governing", the copy governs on, so the game's own victory check never ends its mission again.
    city_victory_continue_governing(1200);
    if (!c->invasions) {
        scenario_invasion_clear(); // design A: no scenario invasions in an old city (switch v3_invasions)
    }
    holding_sim_remove_herds();
    holding_status before;
    holding_sim_status(&before);
    int tribute_percent = 0;

    for (int i = 0; i < c->n_actions; i++) {
        const holding_action *a = &c->actions[i];
        switch (a->kind) {
            case HOLDING_ACT_BUILD: {
                int cost = build_at(a->type, a->x, a->y);
                if (cost) {
                    r->built_type = a->type;
                    r->built++;
                    r->spent += cost;
                }
                break;
            }
            case HOLDING_ACT_PREPARE: {
                holding_sim_prepare(a->arg);
                int cost = build_at(a->type, a->x, a->y);
                if (cost) {
                    r->built_type = a->type;
                    r->built++;
                    r->spent += cost;
                }
                break;
            }
            case HOLDING_ACT_REPAIR: {
                int repaired = 0, let_go = 0;
                r->spent += holding_sim_repair(&repaired, &let_go);
                r->repaired += repaired;
                break;
            }
            case HOLDING_ACT_TAX:
                holding_sim_set_tax_wages(city_finance_tax_percentage() + a->arg - 10, -1);
                break;
            case HOLDING_ACT_FUND:
                if (a->arg > 0) {
                    city_finance_process_donation(a->arg);
                }
                break;
            case HOLDING_ACT_TRIBUTE:
                tribute_percent = a->arg > 100 ? 100 : a->arg;
                break;
            case HOLDING_ACT_FESTIVAL: {
                int cost = holding_sim_festival();
                if (cost) {
                    r->festival = 1;
                    r->spent += cost;
                }
                break;
            }
            case HOLDING_ACT_COMPLY:
                r->complied += holding_sim_comply(a->arg);
                break;
            default:
                break;
        }
    }

    int peak = before.ruins;
    int taxes = 0;
    city_finance_estimate_taxes(); // the yearly total is only refreshed by the estimate
    int taxes_seen = city_finance_overview_this_year()->income.taxes;
    counting = r;
    for (int m = 0; m < c->months; m++) {
        fork_background_run_month(0);
        city_finance_estimate_taxes();
        int now_taxes = city_finance_overview_this_year()->income.taxes;
        taxes += now_taxes >= taxes_seen ? now_taxes - taxes_seen : now_taxes; // a new year starts from zero
        taxes_seen = now_taxes;
        holding_sim_remove_herds();
        holding_status mid;
        holding_sim_status(&mid);
        if (mid.ruins + mid.burning > peak) {
            peak = mid.ruins + mid.burning;
        }
    }
    counting = 0;

    r->taxes = taxes;
    if (tribute_percent > 0 && taxes > 0) {
        int tribute = taxes * tribute_percent / 100;
        if (tribute > city_finance_treasury()) {
            tribute = city_finance_treasury() > 0 ? city_finance_treasury() : 0;
        }
        if (tribute > 0) {
            city_finance_process_sundry(tribute);
            r->tribute = tribute;
        }
    }
    r->tax = city_finance_tax_percentage();
    take_goods(c, r);
    fork_empire_home_position(&r->home_x, &r->home_y);
    if (!game_file_write_saved_game(c->out)) {
        r->ok = 0;
        snprintf(r->error, sizeof(r->error), "cannot write the holding's save");
        return;
    }
    holding_status s;
    holding_sim_status(&s);
    r->ok = 1;
    r->population = s.population;
    r->houses = s.houses;
    r->buildings = s.buildings;
    r->ruins = s.ruins;
    r->treasury = s.treasury;
    r->mood = s.mood;
    r->health = s.health;
    r->unemployed_pct = s.unemployed_pct;
    r->idle_workers = s.idle_workers;
    r->food_months = s.food_months;
    r->prefects = s.prefects;
    r->doctors = s.doctors;
    memcpy(r->people, s.people, sizeof(r->people));
    r->year = game_time_year();
    r->month = game_time_month();
    int lost = (s.ruins + s.burning) - (before.ruins + before.burning) + r->repaired;
    r->burned = lost > 0 ? lost : 0;
    r->peak_ruins = peak;

    holding_growth_option options[HOLDING_SIM_MAX_OPTIONS];
    int n = holding_sim_growth_options(options, HOLDING_PROTO_MAX_GROWTH);
    for (int i = 0; i < n; i++) {
        item_from_option(&r->growth[r->n_growth++], &options[i]);
    }
    holding_growth_option o;
    if (holding_sim_prepare_option(HOLDING_RISK_FIRE, &o)) {
        item_from_option(&r->prepare_fire, &o);
    }
    if (holding_sim_prepare_option(HOLDING_RISK_HEALTH, &o)) {
        item_from_option(&r->prepare_health, &o);
    }
    if (holding_sim_prepare_option(HOLDING_RISK_COLLAPSE, &o)) {
        item_from_option(&r->prepare_collapse, &o);
    }
    holding_briefing b;
    holding_sim_briefing(&b);
    r->fire_risk = b.fire_risk;
    r->collapse_risk = b.collapse_risk;
    r->no_doctor = b.no_doctor;
    r->favor = b.favor;
    r->request_id = b.request_id;
    r->request_resource = b.request_resource;
    r->request_amount = b.request_amount;
    r->request_months = b.request_months;
    r->request_can_comply = b.request_can_comply;
    r->angry_god = b.angry_god;
    r->god_mood = b.god_mood;
    r->god_bolts = b.god_bolts;
    r->festival_cost = b.festival_cost;
    r->wages = b.wages;
    r->rome_wages = b.rome_wages;
    r->ms = (int) (now_ms() - start);
}

static int write_all(int fd, const char *s, size_t n)
{
    while (n > 0) {
        ssize_t w = write(fd, s, n);
        if (w < 0) {
            if (errno == EINTR) {
                continue;
            }
            return 0;
        }
        s += w;
        n -= (size_t) w;
    }
    return 1;
}

int fork_holding_child_run(void (*pump_window_events)(void))
{
    (void) pump_window_events;
    signal(SIGPIPE, SIG_IGN);
    // Nothing of the game's own files (its log, the AI request log) stays open here: only 0-4
    long max_fd = sysconf(_SC_OPEN_MAX);
    if (max_fd < 0 || max_fd > 4096) {
        max_fd = 4096;
    }
    if (fcntl(3, F_GETFD) != -1) { // started by the game, not by hand
        for (int fd = 5; fd < max_fd; fd++) {
            close(fd);
        }
    }
    fork_background_setup();
    fork_save_ext_set_bare(1); // its saves are plain cities: the empire's state lives in the player's save only
    int in_fd = fcntl(3, F_GETFD) != -1 ? 3 : 0;
    int out_fd = fcntl(4, F_GETFD) != -1 ? 4 : 1;
    FILE *in = fdopen(in_fd, "r");
    if (!in) {
        return 1;
    }
    static char line[HOLDING_PROTO_MAX_LINE];
    static char out[HOLDING_PROTO_MAX_LINE];
    while (fgets(line, sizeof(line), in)) {
        holding_command c;
        holding_report r;
        memset(&r, 0, sizeof(r));
        if (!holding_proto_parse_command(line, &c)) {
            r.seq = 0;
            snprintf(r.error, sizeof(r.error), "bad command");
        } else if (c.cmd == HOLDING_CMD_QUIT) {
            break;
        } else {
            r.seq = c.seq;
            run_quarter(&c, &r);
        }
        if (!holding_proto_write_report(&r, out, sizeof(out) - 1)) {
            snprintf(out, sizeof(out), "{\"seq\":%d,\"ok\":false,\"error\":\"report too long\"}", r.seq);
        }
        size_t len = strlen(out);
        out[len++] = '\n';
        if (!write_all(out_fd, out, len)) {
            break;
        }
    }
    return 0;
}
