#include "test.h"

#include "building/type.h"
#include "fork/holding_proto.h"
#include "fork/oldcity_plan.h"

#include <stdlib.h>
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
    c.invasions = 1;
    char line[HOLDING_PROTO_MAX_LINE];
    CHECK(holding_proto_write_command(&c, line, sizeof(line)));
    CHECK(!strchr(line, '\n'));
    CHECK(holding_proto_parse_command(line, &back));
    CHECK(back.seq == 42 && back.cmd == HOLDING_CMD_QUARTER && back.months == 3);
    CHECK(strcmp(back.in, "/tmp/a in.svx") == 0 && strcmp(back.out, "/tmp/b.svx") == 0);
    CHECK(back.n_actions == 2 && back.actions[0].type == BUILDING_OIL_WORKSHOP && back.actions[0].x == 83);
    CHECK(back.actions[1].kind == HOLDING_ACT_FUND && back.actions[1].arg == 1500);
    CHECK(back.invasions == 1);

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
        "\"actions\":[{\"kind\":99},{\"kind\":1,\"type\":-5,\"x\":99999},{\"kind\":3},{\"kind\":3},{\"kind\":3}]}",
        &c));
    CHECK(c.months == 12);
    CHECK(c.n_actions == 3); // the unknown kind is skipped, the list is capped
    CHECK(c.actions[0].kind == HOLDING_ACT_BUILD && c.actions[0].type == 0 && c.actions[0].x == 1000);
    CHECK(!c.invasions);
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
    r->fire_risk = 14;
    r->collapse_risk = 1;
    r->no_doctor = 300;
    r->health = 60;
    r->favor = 55;
    r->request_id = 2;
    r->request_resource = 3;
    r->request_amount = 10;
    r->request_months = 4;
    r->request_can_comply = 1;
    r->angry_god = 0;
    r->god_mood = 30;
    r->festival_cost = 40;
    r->ev_fires = 2;
    r->ev_sickness = 1;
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
    CHECK(back.prepare_fire.type == BUILDING_PREFECTURE && back.prepare_health.type == 0);
    CHECK(back.fire_risk == 14 && back.request_can_comply && back.angry_god == 0 && back.ev_fires == 2);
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

static int index_of(const oldcity_menu *m, int kind)
{
    for (int i = 0; i < m->count; i++) {
        if (m->options[i].kind == kind) {
            return i;
        }
    }
    return -1;
}

static void test_menu(void)
{
    holding_report r;
    sample_report(&r);
    oldcity_menu m;
    oldcity_plan_menu(&r, &m);
    CHECK(m.options[0].kind == OLDCITY_OPT_PREPARE && m.options[0].item.type == BUILDING_PREFECTURE);
    CHECK(strstr(m.options[0].text, "no prefect reaches") != 0);
    CHECK(count_kind(&m, OLDCITY_OPT_PREPARE) == 1); // collapse risk too low, no clinic offered (none on file)
    CHECK(count_kind(&m, OLDCITY_OPT_COMPLY) == 1 && m.options[index_of(&m, OLDCITY_OPT_COMPLY)].request == 2);
    CHECK(count_kind(&m, OLDCITY_OPT_FESTIVAL) == 1 && strstr(m.options[index_of(&m, OLDCITY_OPT_FESTIVAL)].text,
        "Ceres") != 0);
    CHECK(count_kind(&m, OLDCITY_OPT_BUILD) == 2);
    CHECK(count_kind(&m, OLDCITY_OPT_REPAIR) == 1);
    CHECK(count_kind(&m, OLDCITY_OPT_ASK) == 0);  // not poor
    CHECK(count_kind(&m, OLDCITY_OPT_TAX_UP) == 1);
    CHECK(m.options[m.count - 1].kind == OLDCITY_OPT_SAVE);
    for (int i = 0; i < m.count; i++) {
        CHECK(!strstr(m.options[i].text, "Rome warns"));
    }

    r.treasury = 100;
    r.ruins = 0;
    r.mood = 40;
    r.fire_risk = 0;
    r.request_can_comply = 0;
    r.angry_god = -1;
    oldcity_plan_menu(&r, &m);
    CHECK(count_kind(&m, OLDCITY_OPT_PREPARE) == 0 && count_kind(&m, OLDCITY_OPT_REPAIR) == 0);
    CHECK(count_kind(&m, OLDCITY_OPT_COMPLY) == 0 && count_kind(&m, OLDCITY_OPT_FESTIVAL) == 0);
    CHECK(count_kind(&m, OLDCITY_OPT_ASK) == 1 && count_kind(&m, OLDCITY_OPT_TAX_UP) == 0 &&
        count_kind(&m, OLDCITY_OPT_TAX_DOWN) == 1);
}

static void test_rules(void)
{
    holding_report r;
    sample_report(&r);
    oldcity_menu m;
    oldcity_plan_menu(&r, &m);
    int picks[OLDCITY_MAX_PICKS];

    int n = oldcity_plan_rule(&m, &r, OLDCITY_TRAIT_BUILDER, picks);
    CHECK(n >= 1 && n <= OLDCITY_MAX_PICKS);
    CHECK(first_kind(&m, picks, n, OLDCITY_OPT_BUILD));
    CHECK(first_kind(&m, picks, n, OLDCITY_OPT_PREPARE)); // fourteen at risk is a large risk

    n = oldcity_plan_rule(&m, &r, OLDCITY_TRAIT_CAUTIOUS, picks);
    CHECK(m.options[picks[0]].kind == OLDCITY_OPT_PREPARE);
    CHECK(first_kind(&m, picks, n, OLDCITY_OPT_COMPLY) && first_kind(&m, picks, n, OLDCITY_OPT_FESTIVAL));
    CHECK(!first_kind(&m, picks, n, OLDCITY_OPT_BUILD)); // three picks went to risks, Caesar and the gods

    n = oldcity_plan_rule(&m, &r, OLDCITY_TRAIT_GREEDY, picks);
    CHECK(first_kind(&m, picks, n, OLDCITY_OPT_TAX_UP) && first_kind(&m, picks, n, OLDCITY_OPT_COMPLY));
    for (int i = 0; i < n; i++) {
        CHECK(!(m.options[picks[i]].kind == OLDCITY_OPT_BUILD && m.options[picks[i]].item.is_food));
    }

    r.fire_risk = 4; // a small risk: the builder builds
    oldcity_plan_menu(&r, &m);
    n = oldcity_plan_rule(&m, &r, OLDCITY_TRAIT_BUILDER, picks);
    CHECK(!first_kind(&m, picks, n, OLDCITY_OPT_PREPARE));
    n = oldcity_plan_rule(&m, &r, OLDCITY_TRAIT_CAUTIOUS, picks);
    CHECK(first_kind(&m, picks, n, OLDCITY_OPT_PREPARE));

    // never past the treasury, less his reserve
    r.treasury = OLDCITY_RESERVE + 45;
    oldcity_plan_menu(&r, &m);
    for (int t = 0; t < OLDCITY_TRAITS; t++) {
        n = oldcity_plan_rule(&m, &r, t, picks);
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
    oldcity_menu m;
    oldcity_plan_menu(&r, &m);
    int picks[OLDCITY_MAX_PICKS];
    char why[OLDCITY_WHY];
    int n = oldcity_plan_parse("Here: {\"picks\": [1, 2], \"why\": \"The roofs are dry; the watch walks tonight.\"}", &m,
        2000, picks, why, sizeof(why));
    CHECK(n == 2 && picks[0] == 0 && picks[1] == 1 && strcmp(why, "The roofs are dry; the watch walks tonight.") == 0);
    CHECK(oldcity_plan_parse("{\"picks\": [99, 0, -1], \"why\": \"x\"}", &m, 2000, picks, why, sizeof(why)) == 0);
    CHECK(oldcity_plan_parse("{\"picks\": [1, 1, 1, 2], \"why\": \"x\"}", &m, 2000, picks, why, sizeof(why)) == 2);
    CHECK(oldcity_plan_parse("{\"picks\": [1]}", &m, 2000, picks, why, sizeof(why)) == 0); // no reason
    CHECK(oldcity_plan_parse("I choose the first.", &m, 2000, picks, why, sizeof(why)) == 0);
    // over his treasury: what doesn't fit is dropped (the prefecture costs 30, the festival 40)
    CHECK(oldcity_plan_parse("{\"picks\": [1, 3], \"why\": \"Both!\"}", &m, 60, picks, why, sizeof(why)) == 1);
}

static void test_actions(void)
{
    holding_report r;
    sample_report(&r);
    oldcity_menu m;
    oldcity_plan_menu(&r, &m);
    int picks[3] = { 0, index_of(&m, OLDCITY_OPT_COMPLY), index_of(&m, OLDCITY_OPT_FESTIVAL) };
    holding_action a[HOLDING_PROTO_MAX_ACTIONS];
    int ask = -1;
    int n = oldcity_plan_actions(&m, picks, 3, a, &ask);
    CHECK(n == 3 && ask == 0);
    CHECK(a[0].kind == HOLDING_ACT_PREPARE && a[0].arg == 1 && a[0].type == BUILDING_PREFECTURE && a[0].x == 69);
    CHECK(a[1].kind == HOLDING_ACT_COMPLY && a[1].arg == 2);
    CHECK(a[2].kind == HOLDING_ACT_FESTIVAL);

    r.treasury = 100;
    oldcity_plan_menu(&r, &m);
    int ask_index = index_of(&m, OLDCITY_OPT_ASK);
    CHECK(ask_index >= 0);
    n = oldcity_plan_actions(&m, &ask_index, 1, a, &ask);
    CHECK(n == 0 && ask == OLDCITY_ASK_AMOUNT);
    char why[OLDCITY_WHY];
    oldcity_plan_rule_why(&m, &ask_index, 1, OLDCITY_TRAIT_BUILDER, why, sizeof(why));
    CHECK(why[0] != 0);
}

static void test_letters(void)
{
    holding_report r;
    sample_report(&r);
    char out[300];
    oldcity_plan_events(&r, out, sizeof(out));
    CHECK(strcmp(out, "Two fires; sickness in the houses.") == 0);
    oldcity_plan_concerns(&r, out, sizeof(out));
    CHECK(strstr(out, "14 buildings no prefect reaches") && strstr(out, "Ceres is unhappy") &&
        strstr(out, "Caesar's request is due in 4 months"));
    memset(&r, 0, sizeof(r));
    r.angry_god = -1;
    r.food_months = 6;
    oldcity_plan_events(&r, out, sizeof(out));
    CHECK(strcmp(out, "A quiet quarter.") == 0);
    oldcity_plan_concerns(&r, out, sizeof(out));
    CHECK(out[0] == 0);
}

static void test_empire_step1(void)
{
    // goods: one load when resentful, eight when devoted, bounded
    CHECK(oldcity_goods_loads(0) == 1);
    CHECK(oldcity_goods_loads(60) == 5);
    CHECK(oldcity_goods_loads(100) == 8);
    CHECK(oldcity_goods_loads(-5) == 1);
    CHECK(oldcity_goods_loads(500) == 8);
    CHECK(strcmp(oldcity_loyalty_word(80), "devoted") == 0);
    CHECK(strcmp(oldcity_loyalty_word(60), "loyal") == 0);
    CHECK(strcmp(oldcity_loyalty_word(10), "resentful") == 0);
    // three old cities that all stood at 934,585 (empires 11, 19, 20), with the new home city there too
    int wx[3] = { 934, 934, 934 }, wy[3] = { 585, 585, 585 };
    int tx[2] = { 934, 600 }, ty[2] = { 585, 300 };
    int ox[3], oy[3];
    oldcity_place_markers(wx, wy, 3, tx, ty, 2, 28, ox, oy);
    for (int i = 0; i < 3; i++) {
        for (int j = 0; j < 2; j++) {
            CHECK((ox[i] - tx[j]) * (ox[i] - tx[j]) + (oy[i] - ty[j]) * (oy[i] - ty[j]) >= 28 * 28);
        }
        for (int j = 0; j < i; j++) {
            CHECK((ox[i] - ox[j]) * (ox[i] - ox[j]) + (oy[i] - oy[j]) * (oy[i] - oy[j]) >= 28 * 28);
        }
        CHECK(abs(ox[i] - 934) <= 28 && abs(oy[i] - 585) <= 28); // as close to home as it can be
    }
    // a free spot is kept as it is
    int fx = 100, fy = 100;
    oldcity_place_markers(&fx, &fy, 1, tx, ty, 2, 28, ox, oy);
    CHECK(ox[0] == 100 && oy[0] == 100);
    // the trade list: sorted by name a province mixes in; by anything else it follows the trade cities
    CHECK(oldcity_sidebar_compare(1, "Capua", 0, "Miletus", 1) < 0);
    CHECK(oldcity_sidebar_compare(1, "Tarentum", 0, "Miletus", 1) > 0);
    CHECK(oldcity_sidebar_compare(1, "Miletus", 1, "Syracusae", 1) < 0);
    CHECK(oldcity_sidebar_compare(0, "Capua", 0, "Aaa", 1) < 0);
    CHECK(oldcity_sidebar_compare(0, "Aaa", 1, "Capua", 0) > 0);
    CHECK(oldcity_sidebar_compare(0, "Miletus", 1, "Syracusae", 1) < 0);
    // filters: none lists it; trade-route filters hide it; resource filters match the good it sends
    CHECK(oldcity_sidebar_matches(0, 0, 0, 0, 0, 0) == 1);
    CHECK(oldcity_sidebar_matches(1, 0, 0, 0, 0, 7) == 0);
    CHECK(oldcity_sidebar_matches(0, 1, 0, 0, 0, 7) == 1);   /* any good */
    CHECK(oldcity_sidebar_matches(0, 1, 0, 0, 0, 0) == 0);   /* denarii: no good */
    CHECK(oldcity_sidebar_matches(0, 1, 0, 0, 7, 7) == 1);
    CHECK(oldcity_sidebar_matches(0, 1, 0, 0, 8, 7) == 0);
    CHECK(oldcity_sidebar_matches(0, 0, 1, 0, 7, 7) == 1);   /* sells */
    CHECK(oldcity_sidebar_matches(0, 0, 0, 1, 7, 7) == 0);   /* buys */
    // the protocol carries the goods tribute and the empire position
    holding_command c;
    memset(&c, 0, sizeof(c));
    c.seq = 5;
    c.cmd = HOLDING_CMD_QUARTER;
    strcpy(c.in, "/tmp/in.svx");
    strcpy(c.out, "/tmp/out.svx");
    c.good = 7;
    c.goods_loads = 30;
    char line[HOLDING_PROTO_MAX_LINE];
    CHECK(holding_proto_write_command(&c, line, sizeof(line)));
    holding_command back;
    CHECK(holding_proto_parse_command(line, &back));
    CHECK(back.good == 7);
    CHECK(back.goods_loads == 8); // never more than a year's most
    holding_report r, rb;
    memset(&r, 0, sizeof(r));
    r.ok = 1;
    r.home_x = 934;
    r.home_y = 585;
    r.best_good = 9;
    r.best_good_loads = 12;
    r.goods_resource = 9;
    r.goods_sent = 4;
    r.good_stock = 8;
    CHECK(holding_proto_write_report(&r, line, sizeof(line)));
    CHECK(holding_proto_parse_report(line, &rb));
    CHECK(rb.home_x == 934 && rb.home_y == 585 && rb.best_good == 9 && rb.best_good_loads == 12);
    CHECK(rb.goods_resource == 9 && rb.goods_sent == 4 && rb.good_stock == 8);
}

void test_holding_v3(void)
{
    test_empire_step1();
    test_command_round_trip();
    test_command_bounds();
    test_report_round_trip();
    test_line_reader();
    test_menu();
    test_rules();
    test_parse();
    test_actions();
    test_letters();
}
