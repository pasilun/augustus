#include "test.h"

#include "fork/town_plan.h"

#include <string.h>

typedef struct {
    int people;
    int people_at_2y;
    int people_at_5y;
    int insulae_and_up;
    int loads;
    int tribute;
    int lost_month;
} town_run;

/** Ten years with the trait's own plan each quarter; grants paid by the player if `grants` */
static void run(int tribute, int shipping, int order, int trait, int grants, int years, town_run *out)
{
    town_tables t;
    town_tables_default(&t);
    town_state s;
    town_seed(&s, &t, 1200, 0, 7);
    s.tribute = tribute;
    s.shipping = shipping;
    s.order = order;
    memset(out, 0, sizeof(*out));
    for (int m = 1; m <= years * 12 && !out->lost_month; m++) {
        if (m % 3 == 1) {
            town_menu menu;
            town_plan_menu(&s, &t, &menu);
            const town_option *o = &menu.options[town_plan_rule_pick(&s, &menu, trait)];
            if (o->building >= 0 && (!o->needs_grant || grants)) {
                town_start_project(&s, &t, o->building, o->needs_grant);
            }
        }
        town_month month;
        town_month_tick(&s, &t, &month);
        out->loads += month.ship_loads;
        out->tribute += month.tribute;
        if (month.lost) {
            out->lost_month = m;
        }
        if (m == 24) {
            out->people_at_2y = town_population(&s);
        }
        if (m == 60) {
            out->people_at_5y = town_population(&s);
        }
    }
    out->people = town_population(&s);
    out->insulae_and_up = s.people[2] + s.people[3];
}

static void test_seed(void)
{
    town_tables t;
    town_tables_default(&t);
    town_state s;
    town_seed(&s, &t, 1200, 3, 1);
    CHECK(town_population(&s) == 1200);
    CHECK(town_capacity(&s, &t) >= 1200);
    CHECK(s.export_good == 3 && s.buildings[TOWN_WORKSHOP] > 0);
    town_report r;
    town_report_now(&s, &t, &r);
    CHECK(r.satisfied[1] >= 80);                  // the casae it starts with can stand
    CHECK(r.satisfied[2] < 100);                  // but insulae need more: work for the governor
    CHECK(r.food_months >= 2 && r.staffed >= 90);
    town_seed(&s, &t, 50, -1, 1);
    CHECK(town_population(&s) == 200);            // clamped
    CHECK(s.export_good == -1 && s.buildings[TOWN_WORKSHOP] == 0);
}

static void test_projects(void)
{
    town_tables t;
    town_tables_default(&t);
    town_state s;
    town_seed(&s, &t, 1200, -1, 1);
    s.treasury = 100;
    CHECK(!town_start_project(&s, &t, TOWN_TEMPLE, 0));       // can't afford it
    CHECK(town_start_project(&s, &t, TOWN_TEMPLE, 1));        // the capital pays
    CHECK(s.treasury == 100);
    CHECK(!town_start_project(&s, &t, TOWN_FOUNTAIN, 1));     // one at a time
    CHECK(!town_start_project(&s, &t, TOWN_WORKSHOP, 1) || s.project >= 0);
    int temples = s.buildings[TOWN_TEMPLE];
    town_month m;
    town_month_tick(&s, &t, &m);
    town_month_tick(&s, &t, &m);
    CHECK(m.built == TOWN_TEMPLE && s.buildings[TOWN_TEMPLE] == temples + 1 && s.project == -1);
    s.export_good = -1;
    s.project = -1;
    CHECK(!town_start_project(&s, &t, TOWN_WORKSHOP, 1));     // no workshops without a good to make
    s.land = 0;
    CHECK(!town_start_project(&s, &t, TOWN_FARM, 1));         // no land
}

static void test_shipping(void)
{
    town_tables t;
    town_tables_default(&t);
    town_state s;
    town_seed(&s, &t, 1200, 0, 1);
    s.people[2] = 300;                // insulae want pottery: 30 units a month
    s.goods[0] = 500;
    s.shipping = TOWN_SHIP_SURPLUS;
    CHECK(town_next_shipment(&s, &t) == 4);   // 500 less two months' 60
    s.shipping = TOWN_SHIP_EVERYTHING;
    CHECK(town_next_shipment(&s, &t) == 5);
    s.loyalty = 20;                           // a disloyal governor refuses, openly: surplus only
    CHECK(town_next_shipment(&s, &t) == 4);
    s.shipping = TOWN_SHIP_NOTHING;
    CHECK(town_next_shipment(&s, &t) == 0);
}

static void test_menu_and_parse(void)
{
    town_tables t;
    town_tables_default(&t);
    town_state s;
    town_seed(&s, &t, 1200, 0, 1);
    s.food[0] = 0;                            // a famine, with farms lost
    s.buildings[TOWN_FARM] = 1;
    town_menu menu;
    town_plan_menu(&s, &t, &menu);
    CHECK(menu.count >= 2 && menu.count <= TOWN_MENU_MAX);
    CHECK(menu.options[0].building == TOWN_FARM);             // food first
    CHECK(menu.options[menu.count - 1].building == -1);       // always "save the money"
    CHECK(strstr(menu.options[0].forecast, "farms feed") != 0);

    char why[TOWN_WHY_LENGTH];
    CHECK(town_plan_parse("{\"pick\": 1, \"why\": \"The granaries are empty.\"}", &menu, why, sizeof(why)) == 0);
    CHECK(strcmp(why, "The granaries are empty.") == 0);
    CHECK(town_plan_parse("Here you go:\n```json\n{\"pick\":2,\"why\":\"x\"}\n```", &menu, why, sizeof(why)) == 1);
    CHECK(town_plan_parse("{\"pick\": 0, \"why\": \"x\"}", &menu, why, sizeof(why)) == -1);
    CHECK(town_plan_parse("{\"pick\": 99, \"why\": \"x\"}", &menu, why, sizeof(why)) == -1);
    CHECK(town_plan_parse("{\"pick\": 1.5, \"why\": \"x\"}", &menu, why, sizeof(why)) == -1);
    CHECK(town_plan_parse("{\"pick\": 1, \"why\": \"\"}", &menu, why, sizeof(why)) == -1);
    CHECK(town_plan_parse("{\"pick\": 1, \"why\": \"x\", \"tribute\": 0}", &menu, why, sizeof(why)) == -1);
    CHECK(town_plan_parse("{\"pick\": \"1\", \"why\": \"x\"}", &menu, why, sizeof(why)) == -1);
    CHECK(town_plan_parse("not json", &menu, why, sizeof(why)) == -1 && why[0] == 0);
    CHECK(town_plan_parse(0, &menu, why, sizeof(why)) == -1);
    CHECK(town_plan_parse("{\"pick\": 1, \"why\": \"a\\u0001b\\nc\"}", &menu, why, sizeof(why)) == 0);
    CHECK(strcmp(why, "a?b c") == 0);

    // A miser saves unless a project is cheap; ordered to save, everyone saves unless the town is unhappy
    s.treasury = 100;
    town_plan_menu(&s, &t, &menu);
    CHECK(town_plan_rule_pick(&s, &menu, TOWN_TRAIT_MISER) == menu.count - 1);
    s.order = TOWN_ORDER_SAVE;
    s.mood = 60;
    CHECK(town_plan_rule_pick(&s, &menu, TOWN_TRAIT_HONEST) == menu.count - 1);
}

/**
 * Balance (holdings v2, 5 December): ten years for each tribute and trait. A town under normal tribute
 * grows 20-60% in five years; light tribute grows it most and pays least; heavy pays most early, then
 * shrinks it visibly within two years; funded projects bring insulae; nobody's tribute rivals a capital's
 * income (under 2,000 denarii a year).
 */
static void test_balance(void)
{
    town_run normal, light, heavy, funded;
    for (int trait = 0; trait < TOWN_TRAITS; trait++) {
        if (trait == TOWN_TRAIT_MISER) {
            continue; // he saves instead of growing, by design
        }
        run(TOWN_TRIBUTE_NORMAL, TOWN_SHIP_SURPLUS, TOWN_ORDER_GROW, trait, 0, 10, &normal);
        CHECK(!normal.lost_month);
        CHECK(normal.people_at_5y * 100 >= 1200 * 120 && normal.people_at_5y * 100 <= 1200 * 170);
        CHECK(normal.tribute < 2000 * 10);
        CHECK(normal.loads > 0);
    }
    run(TOWN_TRIBUTE_NORMAL, TOWN_SHIP_SURPLUS, TOWN_ORDER_GROW, TOWN_TRAIT_HONEST, 0, 10, &normal);
    run(TOWN_TRIBUTE_LIGHT, TOWN_SHIP_SURPLUS, TOWN_ORDER_GROW, TOWN_TRAIT_HONEST, 0, 10, &light);
    run(TOWN_TRIBUTE_HEAVY, TOWN_SHIP_SURPLUS, TOWN_ORDER_GROW, TOWN_TRAIT_HONEST, 0, 10, &heavy);
    run(TOWN_TRIBUTE_LIGHT, TOWN_SHIP_SURPLUS, TOWN_ORDER_GROW, TOWN_TRAIT_BUILDER, 1, 10, &funded);
    CHECK(light.people >= normal.people && light.insulae_and_up >= normal.insulae_and_up &&
        light.tribute < normal.tribute);                       // lighter tribute: a richer town, less for you
    CHECK(heavy.people_at_2y * 100 <= 1200 * 85);              // visibly shrinking within two years
    CHECK(heavy.tribute < normal.tribute);                     // and over ten years it pays less
    CHECK(funded.insulae_and_up > 100 && funded.people > normal.people); // money from the capital grows it

    town_run miser;
    run(TOWN_TRIBUTE_NORMAL, TOWN_SHIP_SURPLUS, TOWN_ORDER_SAVE, TOWN_TRAIT_MISER, 0, 10, &miser);
    CHECK(!miser.lost_month);
}

void test_town(void)
{
    test_seed();
    test_projects();
    test_shipping();
    test_menu_and_parse();
    test_balance();
}
