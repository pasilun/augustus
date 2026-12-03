#include "test.h"

#include "fork/citizens.h"
#include "fork/citizens_rules.h"

#include <stdio.h>

#include <string.h>

static fork_citizen_facts calm_city(void)
{
    fork_citizen_facts f;
    memset(&f, 0, sizeof(f));
    f.sentiment = 70;
    f.tax_percentage = 7;
    f.unemployment_percentage = 3;
    f.food_supply_months = 6;
    f.has_food_production = 1;
    f.months_since_festival = 5;
    f.god_happiness = 80;
    return f;
}

static fork_citizen_state guild_leader(void)
{
    fork_citizen_state s;
    memset(&s, 0, sizeof(s));
    s.kind = FORK_CITIZEN_GUILD;
    s.trait = FORK_TRAIT_PROUD;
    s.has_good = 1;
    s.has_workplace = 1;
    s.mood = 50;
    s.purse = 50;
    s.months_since_petition = 1000;
    s.months_since_strike = 1000;
    return s;
}

static int menu_has(const fork_citizen_state *s, const fork_citizen_facts *f, fork_citizen_deed deed)
{
    fork_citizen_deed deeds[FORK_DEED_NUM];
    int n = fork_citizen_rules_menu(s, f, deeds);
    for (int i = 0; i < n; i++) {
        if (deeds[i] == deed) {
            return 1;
        }
    }
    return 0;
}

static void test_grievances(void)
{
    fork_citizen_facts f = calm_city();
    for (int k = 0; k < FORK_CITIZEN_NUM_KINDS; k++) {
        CHECK(fork_citizen_rules_grievance(k, &f) == FORK_GRIEVANCE_NONE);
    }
    f.tax_percentage = 12;
    f.unemployment_percentage = 20;
    CHECK(fork_citizen_rules_grievance(FORK_CITIZEN_PATRICIAN, &f) == FORK_GRIEVANCE_TAXES);
    CHECK(fork_citizen_rules_grievance(FORK_CITIZEN_GUILD, &f) == FORK_GRIEVANCE_WORK);
    CHECK(fork_citizen_rules_grievance(FORK_CITIZEN_PRIEST, &f) == FORK_GRIEVANCE_NONE);
    f.god_happiness = 20;
    CHECK(fork_citizen_rules_grievance(FORK_CITIZEN_PRIEST, &f) == FORK_GRIEVANCE_GOD);
    // Only priests care about the gods
    CHECK(fork_citizen_rules_grievance(FORK_CITIZEN_MERCHANT, &f) == FORK_GRIEVANCE_TAXES);

    // No food grievance in a city that has never stored food
    f = calm_city();
    f.food_supply_months = 0;
    f.has_food_production = 0;
    CHECK(fork_citizen_rules_grievance(FORK_CITIZEN_MERCHANT, &f) == FORK_GRIEVANCE_NONE);
    f.has_food_production = 1;
    CHECK(fork_citizen_rules_grievance(FORK_CITIZEN_MERCHANT, &f) == FORK_GRIEVANCE_FOOD);
    CHECK(strcmp(fork_citizen_grievance_wish(FORK_GRIEVANCE_FOOD), "more food in the markets") == 0);
    CHECK(strcmp(fork_citizen_grievance_text(-3), "nothing troubles them") == 0);
}

static void test_mood(void)
{
    fork_citizen_facts f = calm_city();
    int mood = 50;
    for (int i = 0; i < 24; i++) {
        mood = fork_citizen_rules_mood(mood, FORK_TRAIT_TIMID, &f, 0);
    }
    CHECK(mood == 70);
    mood = fork_citizen_rules_mood(mood, FORK_TRAIT_TIMID, &f, 1);
    CHECK(mood < 70 && mood > 60);
    // Moves toward the target, a third at a time, and stays in range
    CHECK(fork_citizen_rules_mood(10, FORK_TRAIT_LOYAL, &f, 0) == 10 + (80 - 10) / 3);
    f.sentiment = 0;
    CHECK(fork_citizen_rules_mood(1, FORK_TRAIT_QUARRELSOME, &f, 1) == 0);
    f.sentiment = 100;
    CHECK(fork_citizen_rules_mood(100, FORK_TRAIT_LOYAL, &f, 0) == 100);
    CHECK(fork_citizen_rules_mood(250, FORK_TRAIT_LOYAL, &f, 0) == 100);
    CHECK(fork_citizen_rules_income(FORK_CITIZEN_PATRICIAN) > fork_citizen_rules_income(FORK_CITIZEN_PRIEST));
}

static void test_menu(void)
{
    fork_citizen_facts f = calm_city();
    fork_citizen_state s = guild_leader();
    fork_citizen_deed deeds[FORK_DEED_NUM];
    int n = fork_citizen_rules_menu(&s, &f, deeds);
    CHECK(n >= 1 && deeds[0] == FORK_DEED_NOTHING);
    // A content guild leader with no grievance: trade, but no petition, decry or strike
    CHECK(menu_has(&s, &f, FORK_DEED_HOARD) && menu_has(&s, &f, FORK_DEED_SELL));
    CHECK(!menu_has(&s, &f, FORK_DEED_PETITION));
    CHECK(!menu_has(&s, &f, FORK_DEED_DECRY));
    CHECK(!menu_has(&s, &f, FORK_DEED_STRIKE));
    CHECK(!menu_has(&s, &f, FORK_DEED_LEAVE));
    CHECK(!menu_has(&s, &f, FORK_DEED_DONATE)); // purse too small
    CHECK(!menu_has(&s, &f, FORK_DEED_PRAISE)); // mood 50 is not enough

    s.mood = 70;
    s.purse = FORK_CITIZEN_DONATION;
    CHECK(menu_has(&s, &f, FORK_DEED_PRAISE) && menu_has(&s, &f, FORK_DEED_DONATE));

    // Hoarding is capped
    s.price_steps = FORK_CITIZEN_PRICE_STEPS_MAX;
    CHECK(!menu_has(&s, &f, FORK_DEED_HOARD) && menu_has(&s, &f, FORK_DEED_SELL));
    s.price_steps = -FORK_CITIZEN_PRICE_STEPS_MAX;
    CHECK(menu_has(&s, &f, FORK_DEED_HOARD) && !menu_has(&s, &f, FORK_DEED_SELL));

    // An angry guild leader with a cause may strike, once a year
    s = guild_leader();
    s.grievance = FORK_GRIEVANCE_WORK;
    s.mood = FORK_CITIZEN_STRIKE_MOOD - 1;
    CHECK(menu_has(&s, &f, FORK_DEED_STRIKE) && menu_has(&s, &f, FORK_DEED_PETITION) &&
        menu_has(&s, &f, FORK_DEED_DECRY));
    CHECK(!menu_has(&s, &f, FORK_DEED_PRAISE));
    s.months_since_strike = FORK_CITIZEN_STRIKE_PACE_MONTHS - 1;
    CHECK(!menu_has(&s, &f, FORK_DEED_STRIKE));
    s.months_since_strike = 1000;
    s.mood = FORK_CITIZEN_STRIKE_MOOD;
    CHECK(!menu_has(&s, &f, FORK_DEED_STRIKE));
    // No workshop, no strike: a patrician never strikes
    s.mood = 10;
    s.has_workplace = 0;
    CHECK(!menu_has(&s, &f, FORK_DEED_STRIKE));

    // Petitions are paced
    s.months_since_petition = FORK_CITIZEN_PETITION_PACE_MONTHS - 1;
    CHECK(!menu_has(&s, &f, FORK_DEED_PETITION));

    // Leaving needs months of misery
    s.mood = FORK_CITIZEN_LEAVE_MOOD - 1;
    s.months_unhappy = FORK_CITIZEN_LEAVE_MONTHS - 1;
    CHECK(!menu_has(&s, &f, FORK_DEED_LEAVE));
    s.months_unhappy = FORK_CITIZEN_LEAVE_MONTHS;
    CHECK(menu_has(&s, &f, FORK_DEED_LEAVE));

    // Without a good there is nothing to hoard
    s.has_good = 0;
    CHECK(!menu_has(&s, &f, FORK_DEED_HOARD) && !menu_has(&s, &f, FORK_DEED_SELL));
    CHECK(!fork_citizen_rules_deed_legal(FORK_DEED_NUM, &s, &f));
    CHECK(!fork_citizen_rules_deed_legal(-1, &s, &f));
}

static void test_caps(void)
{
    CHECK(fork_citizen_rules_price_step(0) == 1);
    CHECK(fork_citizen_rules_price_step(40) == 2);
    CHECK(fork_citizen_rules_price_step(100) == 5);
    CHECK(fork_citizen_rules_price_step(5000) == FORK_CITIZEN_PRICE_STEP_MAX);
    // Every menu of every state holds only legal deeds and never repeats one
    fork_citizen_facts f = calm_city();
    int bad = 0;
    for (int kind = 0; kind < FORK_CITIZEN_NUM_KINDS; kind++) {
        for (int mood = 0; mood <= 100; mood += 5) {
            for (int g = 0; g < FORK_GRIEVANCE_NUM; g++) {
                fork_citizen_state s = guild_leader();
                s.kind = kind;
                s.mood = mood;
                s.grievance = g;
                s.months_unhappy = mood / 10;
                s.purse = mood * 3;
                fork_citizen_deed deeds[FORK_DEED_NUM];
                int n = fork_citizen_rules_menu(&s, &f, deeds);
                bad += n < 1 || n > FORK_DEED_NUM || deeds[0] != FORK_DEED_NOTHING;
                for (int i = 0; i < n; i++) {
                    bad += !fork_citizen_rules_deed_legal(deeds[i], &s, &f);
                    for (int j = i + 1; j < n; j++) {
                        bad += deeds[i] == deeds[j];
                    }
                }
            }
        }
    }
    CHECK(bad == 0);
    CHECK(strcmp(fork_citizen_deed_name(FORK_DEED_STRIKE), "strike") == 0);
    CHECK(strcmp(fork_citizen_kind_name(FORK_CITIZEN_PRIEST), "priest") == 0);
    CHECK(strcmp(fork_citizen_trait_name(99), "plain") == 0);
}

static void test_record_round_trip(void)
{
    fork_citizen c;
    memset(&c, 0, sizeof(c));
    c.serial = 7;
    c.active = 1;
    c.kind = FORK_CITIZEN_PRIEST;
    c.trait = FORK_TRAIT_PIOUS;
    c.female = 1;
    snprintf(c.name, sizeof(c.name), "Livia Galba");
    c.building_id = 312;
    c.building_type = 65;
    c.god = 4;
    c.mood = 33;
    c.purse = 140;
    c.price_steps = -2;
    c.last_petition_month = 40;
    c.petition_grievance = FORK_GRIEVANCE_GOD;
    c.last_strike_month = -1000;
    c.arrival_month = 12;
    c.last_deed = FORK_DEED_PETITION;
    c.last_deed_month = 40;
    c.grievance = FORK_GRIEVANCE_GOD;
    fork_citizen_deed_entry d = { 41, 1, "Livia Galba petitioned the governor for a festival for their god." };

    uint8_t bytes[FORK_CITIZEN_RECORD_SIZE + FORK_CITIZEN_DEED_RECORD_SIZE];
    buffer buf;
    buffer_init(&buf, bytes, sizeof(bytes));
    fork_citizen_write(&buf, &c);
    fork_citizen_deed_write(&buf, &d);
    CHECK(buf.index == sizeof(bytes) && !buf.overflow);

    buffer_reset(&buf);
    fork_citizen back;
    fork_citizen_deed_entry back_deed;
    CHECK(fork_citizen_read(&buf, &back));
    fork_citizen_deed_read(&buf, &back_deed);
    CHECK(memcmp(&back, &c, sizeof(c)) == 0);
    CHECK(back_deed.month == 41 && back_deed.minor == 1 && strcmp(back_deed.text, d.text) == 0);

    // A corrupt record loads as an inactive citizen
    c.kind = 42;
    buffer_reset(&buf);
    fork_citizen_write(&buf, &c);
    buffer_reset(&buf);
    CHECK(!fork_citizen_read(&buf, &back) && !back.active);
    c.kind = FORK_CITIZEN_PRIEST;
    c.price_steps = 99;
    buffer_reset(&buf);
    fork_citizen_write(&buf, &c);
    buffer_reset(&buf);
    CHECK(!fork_citizen_read(&buf, &back) && !back.active);
}

void test_citizens(void)
{
    test_record_round_trip();
    test_grievances();
    test_mood();
    test_menu();
    test_caps();
}
