#include "test.h"

#include "fork/citizen_finder_rules.h"

#include <string.h>

static fork_citizen_state calm_citizen(void)
{
    fork_citizen_state s;
    memset(&s, 0, sizeof(s));
    s.kind = FORK_CITIZEN_MERCHANT;
    s.mood = 50;
    s.months_since_petition = 1000;
    s.months_since_strike = 1000;
    return s;
}

static fork_citizen_facts calm_city(void)
{
    fork_citizen_facts f;
    memset(&f, 0, sizeof(f));
    f.sentiment = 60;
    f.tax_percentage = 8;
    f.unemployment_percentage = 5;
    f.food_supply_months = 4;
    f.has_food_production = 1;
    f.god_happiness = 70;
    return f;
}

static void test_explain(void)
{
    fork_finder_row row;
    fork_citizen_state s = calm_citizen();
    fork_citizen_facts f = calm_city();

    fork_finder_explain(&s, &f, 0, "", &row);
    CHECK(strcmp(row.grievance, "No complaints") == 0);
    CHECK(row.risk[0] == 0); // calm, mood 50
    CHECK(row.petition[0] == 0);
    int calm = row.urgency;

    s.mood = 70;
    fork_finder_explain(&s, &f, 0, "", &row);
    CHECK(strcmp(row.risk, "May speak well of you") == 0);
    CHECK(strcmp(fork_finder_mood_word(70), "Pleased") == 0);
    CHECK(strcmp(fork_finder_mood_word(10), "Bitter") == 0);
    CHECK(strcmp(fork_finder_mood_word(34), "Unhappy") == 0);
    CHECK(row.urgency < calm);

    // A grievance shows the city fact and how to fix it
    s.mood = 45;
    s.grievance = FORK_GRIEVANCE_TAXES;
    f.tax_percentage = 12;
    fork_finder_explain(&s, &f, 0, "", &row);
    CHECK(strcmp(row.grievance, "Resents high taxes; lower them") == 0);
    CHECK(strcmp(row.risk, "Close to speaking against you") == 0);
    CHECK(strstr(row.risk, "4") == 0 && strstr(row.grievance, "1") == 0); // no numbers
    CHECK(row.urgency > calm);
    int grievance = row.urgency;

    // An open petition comes with its deadline and raises urgency
    fork_finder_explain(&s, &f, 7, "", &row);
    CHECK(strcmp(row.petition, "Petition waiting for your answer") == 0);
    CHECK(row.urgency > grievance);
    fork_finder_explain(&s, &f, 1, "", &row);
    CHECK(strcmp(row.petition, "Petition waiting: answer it soon!") == 0);

    // A guild head with a grievance: strikes are the risk
    s.kind = FORK_CITIZEN_GUILD;
    s.has_workplace = 1;
    s.grievance = FORK_GRIEVANCE_WORK;
    f.unemployment_percentage = 18;
    s.mood = 34;
    fork_finder_explain(&s, &f, 0, "", &row);
    CHECK(strcmp(row.risk, "Close to striking") == 0);
    CHECK(strcmp(row.grievance, "Sees idle hands; add workplaces") == 0);
    int near_strike = row.urgency;
    s.mood = 25;
    fork_finder_explain(&s, &f, 0, "", &row);
    CHECK(row.urgency > near_strike); // under the threshold now
    s.months_since_strike = 4;
    fork_finder_explain(&s, &f, 0, "", &row);
    CHECK(strcmp(row.risk, "Struck lately; resting for now") == 0);

    // About to leave beats everything
    s.mood = 10;
    s.months_unhappy = 2;
    fork_finder_explain(&s, &f, 9, "", &row);
    CHECK(strcmp(row.risk, "Packing to leave the city!") == 0);
    CHECK(row.urgency >= 120);

    // Priests name their god
    s = calm_citizen();
    s.kind = FORK_CITIZEN_PRIEST;
    s.grievance = FORK_GRIEVANCE_GOD;
    f = calm_city();
    f.god_happiness = 32;
    fork_finder_explain(&s, &f, 0, "Ceres", &row);
    CHECK(strcmp(row.grievance, "Fears the anger of Ceres; build temples") == 0);
    s.grievance = FORK_GRIEVANCE_GAMES;
    f.months_since_festival = 30;
    fork_finder_explain(&s, &f, 0, "Ceres", &row);
    CHECK(strcmp(row.grievance, "Misses the games; hold a festival") == 0);
    s.grievance = FORK_GRIEVANCE_FOOD;
    fork_finder_explain(&s, &f, 0, "", &row);
    CHECK(strcmp(row.grievance, "Fears hunger; store more food") == 0);
}

static void test_pick_walker(void)
{
    int none[1] = { 0 };
    CHECK(fork_finder_pick_walker(0, none, 0) == 0);  // at home
    int walkers[3] = { 42, 17, 99 };
    CHECK(fork_finder_pick_walker(0, walkers, 3) == 17);   // lowest id first
    CHECK(fork_finder_pick_walker(99, walkers, 3) == 99);  // sticky while alive
    CHECK(fork_finder_pick_walker(55, walkers, 3) == 17);  // gone: take the lowest
    int one[1] = { 23 };
    CHECK(fork_finder_pick_walker(17, one, 1) == 23);
}

static void test_camera(void)
{
    CHECK(fork_finder_camera_unmoved(100, 200, 100, 200));
    CHECK(!fork_finder_camera_unmoved(100, 200, 101, 200)); // edge scroll, keys, dragging, minimap
    CHECK(!fork_finder_camera_unmoved(100, 200, 100, 180));
}

void test_finder(void)
{
    test_explain();
    test_pick_walker();
    test_camera();
}
