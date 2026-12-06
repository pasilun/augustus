#include "fork/holding_proto.h"

#include "cJSON/cJSON.h"

#include <stdio.h>
#include <string.h>

static int bounded(int v, int lo, int hi)
{
    return v < lo ? lo : v > hi ? hi : v;
}

static int get_int(const cJSON *o, const char *key, int fallback)
{
    const cJSON *v = cJSON_GetObjectItemCaseSensitive(o, key);
    return cJSON_IsNumber(v) ? (int) v->valuedouble : fallback;
}

static void get_str(const cJSON *o, const char *key, char *out, int size)
{
    const cJSON *v = cJSON_GetObjectItemCaseSensitive(o, key);
    out[0] = 0;
    if (cJSON_IsString(v) && v->valuestring && (int) strlen(v->valuestring) < size) {
        strcpy(out, v->valuestring);
    }
}

static int finish(cJSON *root, char *out, int size)
{
    int ok = root && cJSON_PrintPreallocated(root, out, size, 0);
    cJSON_Delete(root);
    if (!ok && size > 0) {
        out[0] = 0;
    }
    return ok;
}

int holding_proto_write_command(const holding_command *c, char *out, int size)
{
    cJSON *root = cJSON_CreateObject();
    cJSON_AddNumberToObject(root, "seq", c->seq);
    cJSON_AddStringToObject(root, "cmd", c->cmd == HOLDING_CMD_QUIT ? "quit" : "quarter");
    if (c->cmd == HOLDING_CMD_QUARTER) {
        cJSON_AddStringToObject(root, "in", c->in);
        cJSON_AddStringToObject(root, "out", c->out);
        cJSON_AddNumberToObject(root, "months", c->months);
        cJSON_AddNumberToObject(root, "invasions", c->invasions);
        cJSON_AddNumberToObject(root, "good", c->good);
        cJSON_AddNumberToObject(root, "goods_loads", c->goods_loads);
        cJSON *acts = cJSON_AddArrayToObject(root, "actions");
        for (int i = 0; i < c->n_actions && i < HOLDING_PROTO_MAX_ACTIONS; i++) {
            const holding_action *a = &c->actions[i];
            cJSON *o = cJSON_CreateObject();
            cJSON_AddNumberToObject(o, "kind", a->kind);
            cJSON_AddNumberToObject(o, "arg", a->arg);
            cJSON_AddNumberToObject(o, "arg2", a->arg2);
            cJSON_AddNumberToObject(o, "type", a->type);
            cJSON_AddNumberToObject(o, "x", a->x);
            cJSON_AddNumberToObject(o, "y", a->y);
            cJSON_AddItemToArray(acts, o);
        }
    }
    return finish(root, out, size);
}

int holding_proto_parse_command(const char *line, holding_command *c)
{
    memset(c, 0, sizeof(*c));
    cJSON *root = cJSON_Parse(line);
    if (!cJSON_IsObject(root)) {
        cJSON_Delete(root);
        return 0;
    }
    c->seq = get_int(root, "seq", -1);
    char cmd[16];
    get_str(root, "cmd", cmd, sizeof(cmd));
    if (strcmp(cmd, "quit") == 0) {
        c->cmd = HOLDING_CMD_QUIT;
    } else if (strcmp(cmd, "quarter") == 0) {
        c->cmd = HOLDING_CMD_QUARTER;
        get_str(root, "in", c->in, sizeof(c->in));
        get_str(root, "out", c->out, sizeof(c->out));
        c->months = bounded(get_int(root, "months", 3), 1, 12);
        c->invasions = get_int(root, "invasions", 0) != 0;
        c->good = bounded(get_int(root, "good", 0), 0, 200);
        c->goods_loads = bounded(get_int(root, "goods_loads", 0), 0, 8);
        const cJSON *acts = cJSON_GetObjectItemCaseSensitive(root, "actions");
        const cJSON *a;
        cJSON_ArrayForEach(a, acts) {
            if (c->n_actions >= HOLDING_PROTO_MAX_ACTIONS) {
                break;
            }
            int kind = get_int(a, "kind", 0);
            if (kind <= HOLDING_ACT_NONE || kind >= HOLDING_ACT_COUNT) {
                continue;
            }
            holding_action *x = &c->actions[c->n_actions++];
            x->kind = kind;
            x->arg = bounded(get_int(a, "arg", 0), 0, 100000);
            x->arg2 = bounded(get_int(a, "arg2", 0), 0, 100000);
            x->type = bounded(get_int(a, "type", 0), 0, 10000);
            x->x = bounded(get_int(a, "x", 0), 0, 1000);
            x->y = bounded(get_int(a, "y", 0), 0, 1000);
        }
        if (!c->in[0] || !c->out[0]) {
            c->cmd = HOLDING_CMD_NONE;
        }
    }
    cJSON_Delete(root);
    return c->seq >= 0 && c->cmd != HOLDING_CMD_NONE;
}

static cJSON *item_to_json(const holding_menu_item *m)
{
    cJSON *o = cJSON_CreateObject();
    cJSON_AddNumberToObject(o, "type", m->type);
    cJSON_AddNumberToObject(o, "cost", m->cost);
    cJSON_AddNumberToObject(o, "workers", m->workers);
    cJSON_AddNumberToObject(o, "x", m->x);
    cJSON_AddNumberToObject(o, "y", m->y);
    cJSON_AddNumberToObject(o, "food", m->is_food);
    return o;
}

static void item_from_json(const cJSON *o, holding_menu_item *m)
{
    memset(m, 0, sizeof(*m));
    if (!cJSON_IsObject(o)) {
        return;
    }
    m->type = bounded(get_int(o, "type", 0), 0, 10000);
    m->cost = bounded(get_int(o, "cost", 0), 0, 1000000);
    m->workers = bounded(get_int(o, "workers", 0), 0, 1000);
    m->x = bounded(get_int(o, "x", 0), 0, 1000);
    m->y = bounded(get_int(o, "y", 0), 0, 1000);
    m->is_food = get_int(o, "food", 0) != 0;
}

#define INT_FIELDS(X) X(population) X(houses) X(buildings) X(ruins) X(treasury) X(mood) X(health) \
    X(unemployed_pct) X(idle_workers) X(food_months) X(prefects) X(doctors) X(year) X(month) X(tax) X(taxes) \
    X(tribute) X(built_type) X(built) X(spent) X(repaired) X(festival) X(complied) X(burned) X(peak_ruins) X(ms) \
    X(ev_fires) X(ev_collapses) X(ev_sickness) X(ev_riots) X(ev_god_wrath) X(ev_gods_unhappy) X(ev_caesar_request) \
    X(ev_caesar_wrath) X(ev_prices) X(ev_debt) X(ev_food_short) X(ev_wages) X(fire_risk) X(collapse_risk) \
    X(no_doctor) X(favor) X(request_id) X(request_resource) X(request_amount) X(request_months) \
    X(request_can_comply) X(angry_god) X(god_mood) X(god_bolts) X(festival_cost) X(wages) X(rome_wages) \
    X(home_x) X(home_y) X(best_good) X(best_good_loads) X(goods_resource) X(goods_sent) X(good_stock)

int holding_proto_write_report(const holding_report *r, char *out, int size)
{
    cJSON *root = cJSON_CreateObject();
    cJSON_AddNumberToObject(root, "seq", r->seq);
    cJSON_AddBoolToObject(root, "ok", r->ok);
    if (r->error[0]) {
        cJSON_AddStringToObject(root, "error", r->error);
    }
#define ADD(name) cJSON_AddNumberToObject(root, #name, r->name);
    INT_FIELDS(ADD)
#undef ADD
    cJSON_AddItemToObject(root, "people", cJSON_CreateIntArray(r->people, 5));
    cJSON *g = cJSON_AddArrayToObject(root, "growth");
    for (int i = 0; i < r->n_growth && i < HOLDING_PROTO_MAX_GROWTH; i++) {
        cJSON_AddItemToArray(g, item_to_json(&r->growth[i]));
    }
    cJSON_AddItemToObject(root, "prepare_fire", item_to_json(&r->prepare_fire));
    cJSON_AddItemToObject(root, "prepare_health", item_to_json(&r->prepare_health));
    cJSON_AddItemToObject(root, "prepare_collapse", item_to_json(&r->prepare_collapse));
    return finish(root, out, size);
}

int holding_proto_parse_report(const char *line, holding_report *r)
{
    memset(r, 0, sizeof(*r));
    cJSON *root = cJSON_Parse(line);
    if (!cJSON_IsObject(root)) {
        cJSON_Delete(root);
        return 0;
    }
    r->seq = get_int(root, "seq", -1);
    r->ok = cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(root, "ok"));
    get_str(root, "error", r->error, sizeof(r->error));
#define GET(name) r->name = get_int(root, #name, 0);
    INT_FIELDS(GET)
#undef GET
    r->mood = bounded(r->mood, 0, 100);
    r->health = bounded(r->health, 0, 100);
    r->unemployed_pct = bounded(r->unemployed_pct, 0, 100);
    const cJSON *people = cJSON_GetObjectItemCaseSensitive(root, "people");
    for (int i = 0; i < 5; i++) {
        const cJSON *p = cJSON_GetArrayItem(people, i);
        r->people[i] = cJSON_IsNumber(p) ? (int) p->valuedouble : 0;
    }
    r->angry_god = bounded(r->angry_god, -1, 4);
    const cJSON *g = cJSON_GetObjectItemCaseSensitive(root, "growth");
    const cJSON *item;
    cJSON_ArrayForEach(item, g) {
        if (r->n_growth >= HOLDING_PROTO_MAX_GROWTH) {
            break;
        }
        item_from_json(item, &r->growth[r->n_growth]);
        if (r->growth[r->n_growth].type) {
            r->n_growth++;
        }
    }
    item_from_json(cJSON_GetObjectItemCaseSensitive(root, "prepare_fire"), &r->prepare_fire);
    item_from_json(cJSON_GetObjectItemCaseSensitive(root, "prepare_health"), &r->prepare_health);
    item_from_json(cJSON_GetObjectItemCaseSensitive(root, "prepare_collapse"), &r->prepare_collapse);
    cJSON_Delete(root);
    return r->seq >= 0;
}

void holding_line_reader_reset(holding_line_reader *r)
{
    r->len = 0;
    r->overflow = 0;
}

void holding_line_reader_feed(holding_line_reader *r, const char *bytes, int n)
{
    for (int i = 0; i < n; i++) {
        if (r->len >= (int) sizeof(r->buf) - 1) {
            r->overflow = 1; // too long: drop until the next newline
            r->len = 0;
        }
        if (r->overflow) {
            if (bytes[i] == '\n') {
                r->overflow = 0;
            }
            continue;
        }
        r->buf[r->len++] = bytes[i];
    }
}

int holding_line_reader_next(holding_line_reader *r, char *out, int size)
{
    char *nl = memchr(r->buf, '\n', r->len);
    if (!nl) {
        return 0;
    }
    int line_len = (int) (nl - r->buf);
    int copy = line_len < size - 1 ? line_len : size - 1;
    memcpy(out, r->buf, copy);
    out[copy] = 0;
    int rest = r->len - line_len - 1;
    memmove(r->buf, nl + 1, rest);
    r->len = rest;
    return 1;
}

int holding_supply_short(int workshops, int producers)
{
    return workshops > (producers > 0 ? producers : 0);
}
