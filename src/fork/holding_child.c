#include "fork/holding_child.h"

#include "building/properties.h"
#include "city/finance.h"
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

static void run_quarter(const holding_command *c, holding_report *r)
{
    double start = now_ms();
    if (game_file_load_saved_game(c->in) != FILE_LOAD_SUCCESS) {
        r->ok = 0;
        snprintf(r->error, sizeof(r->error), "cannot load the holding's save");
        return;
    }
    scenario_invasion_clear(); // design A: the empire raises a holding's threats, the scenario doesn't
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
                    r->spent += cost;
                }
                break;
            }
            case HOLDING_ACT_PREPARE: {
                holding_sim_prepare(a->arg);
                int cost = build_at(a->type, a->x, a->y);
                if (cost) {
                    r->built_type = a->type;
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
            case HOLDING_ACT_BUY_GRAIN: {
                int price = holding_sim_grain_price();
                int bought = holding_sim_buy_grain(a->arg);
                r->grain_bought += bought;
                r->spent += bought * price;
                break;
            }
            default:
                break;
        }
    }

    holding_threat_state t = { 0 };
    t.kind = c->threat.months_left > 0 ? c->threat.kind : HOLDING_THREAT_NONE;
    t.severity = c->threat.severity;
    t.months_left = c->threat.months_left;
    int peak = before.ruins;
    int taxes = 0;
    city_finance_estimate_taxes(); // the yearly total is only refreshed by the estimate
    int taxes_seen = city_finance_overview_this_year()->income.taxes;
    for (int m = 0; m < c->months; m++) {
        if (c->threat.start_at == m && c->threat.kind > HOLDING_THREAT_NONE) {
            r->took = holding_sim_threat_start(&t, c->threat.kind, c->threat.severity);
        }
        holding_sim_threat_month(&t);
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
    r->threat.kind = t.months_left > 0 ? t.kind : HOLDING_THREAT_NONE;
    r->threat.severity = t.severity ? t.severity : 1;
    r->threat.months_left = t.months_left;
    r->threat.start_at = -1;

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
    if (holding_sim_prepare_option(HOLDING_THREAT_FIRE_SEASON, &o)) {
        item_from_option(&r->prepare_fire, &o);
    }
    if (holding_sim_prepare_option(HOLDING_THREAT_SICKNESS, &o)) {
        item_from_option(&r->prepare_sickness, &o);
    }
    r->grain_price = holding_sim_grain_price();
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
