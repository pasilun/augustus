#include "test.h"

#include "building/type.h"
#include "fork/holding_proto.h"
#include "fork/oldcity_plan.h"

#include <string.h>

static void test_command_round_trip(void)
{
    holding_command c, back;
    memset(&c, 0, sizeof(c));
    c.seq = 42;
    c.cmd = HOLDING_CMD_QUARTER;
    strcpy(c.in, "/tmp/a in.svx");
    strcpy(c.out, "/tmp/b.svx");
    c.months = 3;
    c.n_actions = 2;
    c.actions[0].kind = HOLDING_ACT_BUILD;
    c.actions[0].type = BUILDING_OIL_WORKSHOP;
    c.actions[0].x = 83;
    c.actions[0].y = 74;
    c.actions[1].kind = HOLDING_ACT_FUND;
    c.actions[1].arg = 1500;
    c.threat.kind = 1;
    c.threat.severity = 2;
    c.threat.months_left = 0;
    c.threat.start_at = 1;
    char line[HOLDING_PROTO_MAX_LINE];
    CHECK(holding_proto_write_command(&c, line, sizeof(line)));
    CHECK(!strchr(line, '\n'));
    CHECK(holding_proto_parse_command(line, &back));
    CHECK(back.seq == 42 && back.cmd == HOLDING_CMD_QUARTER && back.months == 3);
    CHECK(strcmp(back.in, "/tmp/a in.svx") == 0 && strcmp(back.out, "/tmp/b.svx") == 0);
    CHECK(back.n_actions == 2 && back.actions[0].type == BUILDING_OIL_WORKSHOP && back.actions[0].x == 83);
    CHECK(back.actions[1].kind == HOLDING_ACT_FUND && back.actions[1].arg == 1500);
    CHECK(back.threat.kind == 1 && back.threat.severity == 2 && back.threat.start_at == 1);

    c.cmd = HOLDING_CMD_QUIT;
    CHECK(holding_proto_write_command(&c, line, sizeof(line)));
    CHECK(holding_proto_parse_command(line, &back) && back.cmd == HOLDING_CMD_QUIT);
}

static void test_command_bounds(void)
{
    holding_command c;
    CHECK(!holding_proto_parse_command("not json", &c));
    CHECK(!holding_proto_parse_command("{\"seq\":1,\"cmd\":\"dance\"}", &c));
    CHECK(!holding_proto_parse_command("{\"seq\":1,\"cmd\":\"quarter\"}", &c)); // no paths
    CHECK(holding_proto_parse_command("{\"seq\":3,\"cmd\":\"quarter\",\"in\":\"a\",\"out\":\"b\",\"months\":99,"
        "\"actions\":[{\"kind\":99},{\"kind\":1,\"type\":-5,\"x\":99999},{\"kind\":3},{\"kind\":3},{\"kind\":3}],"
        "\"threat\":{\"kind\":9,\"severity\":0,\"months_left\":50,\"start_at\":7}}", &c));
    CHECK(c.months == 12);
    CHECK(c.n_actions == 3); // the unknown kind is skipped, the list is capped
    CHECK(c.actions[0].kind == HOLDING_ACT_BUILD && c.actions[0].type == 0 && c.actions[0].x == 1000);
    CHECK(c.threat.kind == 3 && c.threat.severity == 1 && c.threat.months_left == 12 && c.threat.start_at == 2);
}

static void sample_report(holding_report *r)
{
    memset(r, 0, sizeof(*r));
    r->seq = 7;
    r->ok = 1;
    r->population = 1316;
    r->people[1] = 1221;
    r->treasury = 2000;
    r->mood = 60;
    r->health = 78;
    r->tax = 8;
    r->unemployed_pct = 18;
    r->idle_workers = 101;
    r->food_months = 7;
    r->ruins = 6;
    r->grain_price = 27;
    r->n_growth = 2;
    r->growth[0].type = BUILDING_OIL_WORKSHOP;
    r->growth[0].cost = 50;
    r->growth[0].workers = 10;
    r->growth[0].x = 83;
    r->growth[1].type = BUILDING_WHEAT_FARM;
    r->growth[1].cost = 40;
    r->growth[1].workers = 10;
    r->growth[1].is_food = 1;
    r->prepare_fire.type = BUILDING_PREFECTURE;
    r->prepare_fire.cost = 30;
    r->prepare_fire.x = 69;
    r->prepare_fire.y = 49;
    r->threat.kind = 1;
    r->threat.severity = 2;
    r->threat.months_left = 3;
    r->threat.start_at = -1;
}

static void test_report_round_trip(void)
{
    holding_report r, back;
    sample_report(&r);
    strcpy(r.error, "");
    char line[HOLDING_PROTO_MAX_LINE];
    CHECK(holding_proto_write_report(&r, line, sizeof(line)));
    CHECK(holding_proto_parse_report(line, &back));
    CHECK(back.seq == 7 && back.ok && back.population == 1316 && back.people[1] == 1221);
    CHECK(back.n_growth == 2 && back.growth[1].is_food && back.growth[0].x == 83);
    CHECK(back.prepare_fire.type == BUILDING_PREFECTURE && back.prepare_sickness.type == 0);
    CHECK(back.threat.kind == 1 && back.threat.months_left == 3);
    CHECK(holding_proto_parse_report("{\"seq\":1,\"mood\":500,\"health\":-3}", &back) && back.mood == 100 &&
        back.health == 0 && !back.ok);
    CHECK(!holding_proto_parse_report("[1,2]", &back));
}

static void test_line_reader(void)
{
    holding_line_reader r;
    holding_line_reader_reset(&r);
    char out[64];
    holding_line_reader_feed(&r, "{\"a\":1}\n{\"b\"", 12);
    CHECK(holding_line_reader_next(&r, out, sizeof(out)) && strcmp(out, "{\"a\":1}") == 0);
    CHECK(!holding_line_reader_next(&r, out, sizeof(out)));
    holding_line_reader_feed(&r, ":2}\n", 4);
    CHECK(holding_line_reader_next(&r, out, sizeof(out)) && strcmp(out, "{\"b\":2}") == 0);
    // an overlong line is dropped whole; the next one still arrives
    static char big[HOLDING_PROTO_MAX_LINE + 100];
    memset(big, 'x', sizeof(big));
    holding_line_reader_feed(&r, big, sizeof(big));
    holding_line_reader_feed(&r, "tail\nnext\n", 10);
    CHECK(holding_line_reader_next(&r, out, sizeof(out)) && strcmp(out, "next") == 0);
    CHECK(!holding_line_reader_next(&r, out, sizeof(out)));
}

static int count_kind(const oldcity_menu *m, int kind)
{
    int n = 0;
    for (int i = 0; i < m->count; i++) {
        n += m->options[i].kind == kind;
    }
    return n;
}

static int first_kind(const oldcity_menu *m, const int *picks, int n, int kind)
{
    for (int i = 0; i < n; i++) {
        if (m->options[picks[i]].kind == kind) {
            return 1;
        }
    }
    return 0;
}

static void test_menu(void)
{
    holding_report r;
    sample_report(&r);
    oldcity_forecast f = { 1, 2, 0 };
    oldcity_menu m;
    oldcity_plan_menu(&r, &f, &m);
    CHECK(m.options[0].kind == OLDCITY_OPT_PREPARE && m.options[0].item.type == BUILDING_PREFECTURE);
    CHECK(strstr(m.options[0].text, "fire season") != 0);
    CHECK(count_kind(&m, OLDCITY_OPT_BUILD) == 2);
    CHECK(count_kind(&m, OLDCITY_OPT_REPAIR) == 1);
    CHECK(count_kind(&m, OLDCITY_OPT_ASK) == 0);  // not poor
    CHECK(count_kind(&m, OLDCITY_OPT_TAX_UP) == 1);
    CHECK(m.options[m.count - 1].kind == OLDCITY_OPT_SAVE);

    oldcity_forecast none = { 0, 0, 0 };
    r.treasury = 100;
    r.ruins = 0;
    r.mood = 40;
    oldcity_plan_menu(&r, &none, &m);
    CHECK(count_kind(&m, OLDCITY_OPT_PREPARE) == 0 && count_kind(&m, OLDCITY_OPT_REPAIR) == 0);
    CHECK(count_kind(&m, OLDCITY_OPT_ASK) == 1 && count_kind(&m, OLDCITY_OPT_TAX_UP) == 0 &&
        count_kind(&m, OLDCITY_OPT_TAX_DOWN) == 1);

    oldcity_forecast levy = { 3, 3, 0 };
    sample_report(&r);
    oldcity_plan_menu(&r, &levy, &m);
    CHECK(m.options[0].kind == OLDCITY_OPT_PREPARE && m.options[0].loads == OLDCITY_GRAIN_LOADS &&
        m.options[0].cost == OLDCITY_GRAIN_LOADS * 27);
}

static void test_rules(void)
{
    holding_report r;
    sample_report(&r);
    oldcity_forecast f = { 1, 2, 0 };
    oldcity_menu m;
    oldcity_plan_menu(&r, &f, &m);
    int picks[OLDCITY_MAX_PICKS];

    int n = oldcity_plan_rule(&m, &r, &f, OLDCITY_TRAIT_BUILDER, picks);
    CHECK(n >= 1 && n <= OLDCITY_MAX_PICKS);
    CHECK(first_kind(&m, picks, n, OLDCITY_OPT_BUILD));
    CHECK(!first_kind(&m, picks, n, OLDCITY_OPT_PREPARE)); // a serious threat: the builder builds

    n = oldcity_plan_rule(&m, &r, &f, OLDCITY_TRAIT_CAUTIOUS, picks);
    CHECK(m.options[picks[0]].kind == OLDCITY_OPT_PREPARE);
    CHECK(!first_kind(&m, picks, n, OLDCITY_OPT_BUILD)); // not rich enough to build

    n = oldcity_plan_rule(&m, &r, &f, OLDCITY_TRAIT_GREEDY, picks);
    CHECK(first_kind(&m, picks, n, OLDCITY_OPT_TAX_UP));
    for (int i = 0; i < n; i++) {
        CHECK(!(m.options[picks[i]].kind == OLDCITY_OPT_BUILD && m.options[picks[i]].item.is_food));
    }

    f.severity = 3; // severe: everyone prepares
    oldcity_plan_menu(&r, &f, &m);
    for (int t = 0; t < OLDCITY_TRAITS; t++) {
        n = oldcity_plan_rule(&m, &r, &f, t, picks);
        CHECK(first_kind(&m, picks, n, OLDCITY_OPT_PREPARE));
    }

    // never past the treasury, less his reserve
    r.treasury = OLDCITY_RESERVE + 45;
    oldcity_plan_menu(&r, &f, &m);
    for (int t = 0; t < OLDCITY_TRAITS; t++) {
        n = oldcity_plan_rule(&m, &r, &f, t, picks);
        int spent = 0;
        for (int i = 0; i < n; i++) {
            spent += m.options[picks[i]].cost;
        }
        CHECK(spent <= 45);
    }
}

static void test_parse(void)
{
    holding_report r;
    sample_report(&r);
    oldcity_forecast f = { 1, 2, 0 };
    oldcity_menu m;
    oldcity_plan_menu(&r, &f, &m);
    int picks[OLDCITY_MAX_PICKS];
    char why[OLDCITY_WHY];
    int n = oldcity_plan_parse("Here: {\"picks\": [1, 2], \"why\": \"Fire comes; we ready the watch.\"}", &m, 2000,
        picks, why, sizeof(why));
    CHECK(n == 2 && picks[0] == 0 && picks[1] == 1 && strcmp(why, "Fire comes; we ready the watch.") == 0);
    CHECK(oldcity_plan_parse("{\"picks\": [99, 0, -1], \"why\": \"x\"}", &m, 2000, picks, why, sizeof(why)) == 0);
    CHECK(oldcity_plan_parse("{\"picks\": [1, 1, 1, 2], \"why\": \"x\"}", &m, 2000, picks, why, sizeof(why)) == 2);
    CHECK(oldcity_plan_parse("{\"picks\": [1]}", &m, 2000, picks, why, sizeof(why)) == 0); // no reason
    CHECK(oldcity_plan_parse("I choose the first.", &m, 2000, picks, why, sizeof(why)) == 0);
    // over his treasury: what doesn't fit is dropped
    CHECK(oldcity_plan_parse("{\"picks\": [2, 3], \"why\": \"Build!\"}", &m, 60, picks, why, sizeof(why)) == 1);
}

static void test_actions(void)
{
    holding_report r;
    sample_report(&r);
    oldcity_forecast levy = { 3, 2, 0 };
    oldcity_menu m;
    oldcity_plan_menu(&r, &levy, &m);
    int picks[2] = { 0, 1 };
    holding_action a[HOLDING_PROTO_MAX_ACTIONS];
    int ask = -1;
    int n = oldcity_plan_actions(&m, picks, 2, a, &ask);
    CHECK(n == 3 && ask == 0);
    CHECK(a[0].kind == HOLDING_ACT_PREPARE && a[0].arg == 3);
    CHECK(a[1].kind == HOLDING_ACT_BUY_GRAIN && a[1].arg == OLDCITY_GRAIN_LOADS);
    CHECK(a[2].kind == HOLDING_ACT_BUILD && a[2].type == BUILDING_OIL_WORKSHOP);

    r.treasury = 100;
    oldcity_forecast none = { 0, 0, 0 };
    oldcity_plan_menu(&r, &none, &m);
    int ask_index = -1;
    for (int i = 0; i < m.count; i++) {
        if (m.options[i].kind == OLDCITY_OPT_ASK) {
            ask_index = i;
        }
    }
    CHECK(ask_index >= 0);
    n = oldcity_plan_actions(&m, &ask_index, 1, a, &ask);
    CHECK(n == 0 && ask == OLDCITY_ASK_AMOUNT);
    char why[OLDCITY_WHY];
    oldcity_plan_rule_why(&m, &ask_index, 1, OLDCITY_TRAIT_BUILDER, why, sizeof(why));
    CHECK(why[0] != 0);
}

void test_holding_v3(void)
{
    test_command_round_trip();
    test_command_bounds();
    test_report_round_trip();
    test_line_reader();
    test_menu();
    test_rules();
    test_parse();
    test_actions();
}
