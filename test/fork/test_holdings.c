#include "test.h"

#include "fork/holdings_rules.h"

#include <string.h>

#define WINE 7 /* any non-zero good: the rules only care whether there is one */

static void test_shipments(void)
{
    fork_holding_state s;
    fork_holding_rules_init(&s, WINE, FORK_GOV_HONEST);
    CHECK(s.loyalty == FORK_HOLDING_START_LOYALTY && s.tax == FORK_TAX_NORMAL);
    CHECK(s.months_to_shipment == FORK_HOLDING_SHIP_MONTHS);

    // Every third month a shipment, sized by loyalty: 3 loads at 50+, 2 at 25-49, none below
    fork_holding_month m;
    fork_holding_rules_month(&s, &m);
    CHECK(m.ship_loads == 0 && m.pay_denarii == 0);
    fork_holding_rules_month(&s, &m);
    CHECK(m.ship_loads == 0);
    fork_holding_rules_month(&s, &m);
    CHECK(m.ship_loads == 3); // honest 90%: 2.7 rounds to 3
    CHECK(s.loyalty == FORK_HOLDING_START_LOYALTY - 1); // a shipment costs a little goodwill
    CHECK(s.months_to_shipment == FORK_HOLDING_SHIP_MONTHS);

    s.loyalty = 40;
    CHECK(fork_holding_rules_shipment_size(&s) == 2);
    s.loyalty = 20;
    CHECK(fork_holding_rules_shipment_size(&s) == 0);

    // Greedy produces more; timid less; a crackdown halves output
    fork_holding_rules_init(&s, WINE, FORK_GOV_GREEDY);
    CHECK(fork_holding_rules_shipment_size(&s) == 4); // 3.6
    fork_holding_rules_init(&s, WINE, FORK_GOV_TIMID);
    CHECK(fork_holding_rules_shipment_size(&s) == 3); // 2.55
    s.crack_down_months = 2;
    CHECK(fork_holding_rules_shipment_size(&s) == 1); // 1.26
    CHECK(fork_holding_rules_payment(&s) == 0);       // a good as focus pays no denarii
}

static void test_trade_focus(void)
{
    fork_holding_state s;
    fork_holding_rules_init(&s, 0, FORK_GOV_AMBITIOUS);
    CHECK(fork_holding_rules_shipment_size(&s) == 0);
    CHECK(fork_holding_rules_payment(&s) == 275); // 250 at normal tax, ambitious 110%
    s.tax = FORK_TAX_LOW;
    CHECK(fork_holding_rules_payment(&s) == 165);
    s.tax = FORK_TAX_HIGH;
    CHECK(fork_holding_rules_payment(&s) == 385);
    s.loyalty = 20;
    CHECK(fork_holding_rules_payment(&s) == 0);

    // Trade costs no loyalty on arrival
    fork_holding_rules_init(&s, 0, FORK_GOV_HONEST);
    fork_holding_month m;
    for (int i = 0; i < 3; i++) {
        fork_holding_rules_month(&s, &m);
    }
    CHECK(m.pay_denarii == 225 && s.loyalty == FORK_HOLDING_START_LOYALTY);
}

static void test_loyalty(void)
{
    fork_holding_state s;
    fork_holding_rules_init(&s, 0, FORK_GOV_HONEST);
    s.tax = FORK_TAX_LOW;
    CHECK(fork_holding_rules_forecast(&s) == 62);
    s.tax = FORK_TAX_HIGH;
    CHECK(fork_holding_rules_forecast(&s) == 57);
    s.trait = FORK_GOV_TIMID;
    CHECK(fork_holding_rules_forecast(&s) == 58);

    // Below 15 for three months the holding is lost; a month above resets the count
    fork_holding_month m;
    fork_holding_rules_init(&s, 0, FORK_GOV_HONEST);
    s.tax = FORK_TAX_HIGH;
    s.loyalty = 10;
    fork_holding_rules_month(&s, &m);
    fork_holding_rules_month(&s, &m);
    CHECK(!m.lost && s.months_disloyal == 2);
    s.loyalty = 30;
    fork_holding_rules_month(&s, &m);
    CHECK(!m.lost && s.months_disloyal == 0);
    s.loyalty = 5;
    for (int i = 0; i < 3; i++) {
        fork_holding_rules_month(&s, &m);
    }
    CHECK(m.lost);

    // Loyalty stays in 0-100
    s.loyalty = 1;
    fork_holding_rules_month(&s, &m);
    CHECK(s.loyalty == 0);
    s.tax = FORK_TAX_LOW;
    s.loyalty = 100;
    fork_holding_rules_month(&s, &m);
    CHECK(s.loyalty == 100);
}

static void test_deeds(void)
{
    fork_holding_state s;
    fork_governor_deed deeds[FORK_GOV_DEED_NUM];

    // Only greedy and ambitious governors may skim; only ambitious ones ask for help
    fork_holding_rules_init(&s, WINE, FORK_GOV_HONEST);
    CHECK(!fork_holding_rules_deed_legal(FORK_GOV_DEED_SKIM, &s));
    CHECK(!fork_holding_rules_deed_legal(FORK_GOV_DEED_ASK_HELP, &s));
    int n = fork_holding_rules_menu(&s, deeds);
    CHECK(n >= 2 && deeds[0] == FORK_GOV_DEED_NOTHING);
    fork_holding_rules_init(&s, WINE, FORK_GOV_GREEDY);
    CHECK(fork_holding_rules_deed_legal(FORK_GOV_DEED_SKIM, &s));
    fork_holding_rules_init(&s, WINE, FORK_GOV_AMBITIOUS);
    CHECK(fork_holding_rules_deed_legal(FORK_GOV_DEED_ASK_HELP, &s));

    // Skimming takes one load from the next shipment, then stops
    fork_holding_rules_init(&s, WINE, FORK_GOV_GREEDY);
    fork_holding_rules_apply_deed(FORK_GOV_DEED_SKIM, &s);
    CHECK(s.skim_next && s.months_since_deed == 0);
    CHECK(!fork_holding_rules_deed_legal(FORK_GOV_DEED_SKIM, &s)); // not twice at once
    fork_holding_month m;
    for (int i = 0; i < 3; i++) {
        fork_holding_rules_month(&s, &m);
    }
    CHECK(m.ship_loads == 3 && m.skimmed == 1 && !s.skim_next);

    // Skimming a payment takes 15%
    fork_holding_rules_init(&s, 0, FORK_GOV_GREEDY);
    fork_holding_rules_apply_deed(FORK_GOV_DEED_SKIM, &s);
    for (int i = 0; i < 3; i++) {
        fork_holding_rules_month(&s, &m);
    }
    CHECK(m.skimmed == 45 && m.pay_denarii == 255);

    // A crackdown only from a low point, never by a timid man, and it slows work
    fork_holding_rules_init(&s, WINE, FORK_GOV_HONEST);
    CHECK(!fork_holding_rules_deed_legal(FORK_GOV_DEED_CRACK_DOWN, &s));
    s.loyalty = 30;
    CHECK(fork_holding_rules_deed_legal(FORK_GOV_DEED_CRACK_DOWN, &s));
    fork_holding_rules_apply_deed(FORK_GOV_DEED_CRACK_DOWN, &s);
    CHECK(s.loyalty == 42 && s.crack_down_months == 3);
    s.trait = FORK_GOV_TIMID;
    s.loyalty = 30;
    s.crack_down_months = 0;
    CHECK(!fork_holding_rules_deed_legal(FORK_GOV_DEED_CRACK_DOWN, &s));

    // Investing: loyalty now, a load less next time
    fork_holding_rules_init(&s, WINE, FORK_GOV_HONEST);
    fork_holding_rules_apply_deed(FORK_GOV_DEED_INVEST, &s);
    CHECK(s.loyalty == 66 && fork_holding_rules_shipment_size(&s) == 2);

    // A refused request for help costs loyalty
    fork_holding_rules_init(&s, WINE, FORK_GOV_AMBITIOUS);
    fork_holding_rules_apply_deed(FORK_GOV_DEED_ASK_HELP, &s);
    CHECK(s.help_asked && !fork_holding_rules_deed_legal(FORK_GOV_DEED_ASK_HELP, &s));
    fork_holding_rules_refuse_help(&s);
    CHECK(!s.help_asked && s.loyalty == FORK_HOLDING_START_LOYALTY - FORK_HOLDING_HELP_REFUSED_LOYALTY);

    // Without an AI the trait decides, and only legal deeds
    fork_holding_rules_init(&s, WINE, FORK_GOV_GREEDY);
    CHECK(fork_holding_rules_default_deed(&s, 8) == FORK_GOV_DEED_SKIM);
    CHECK(fork_holding_rules_default_deed(&s, 9) == FORK_GOV_DEED_NOTHING);
    s.loyalty = 20;
    CHECK(fork_holding_rules_default_deed(&s, 9) == FORK_GOV_DEED_CRACK_DOWN);
    s.trait = FORK_GOV_TIMID;
    CHECK(fork_holding_rules_default_deed(&s, 9) == FORK_GOV_DEED_FEAST);

    CHECK(strcmp(fork_governor_deed_name(FORK_GOV_DEED_CRACK_DOWN), "crack_down") == 0);
    CHECK(strcmp(fork_governor_deed_name((fork_governor_deed) 99), "nothing") == 0);
    CHECK(strcmp(fork_governor_trait_name(9), "timid") == 0);
}

static void test_grants(void)
{
    // The first after six months at trust 50, later ones at 65 a year apart, at most three, and only
    // with a town to grant
    CHECK(!fork_holding_rules_grant_legal(0, 5, 999, 60, 4));
    CHECK(fork_holding_rules_grant_legal(0, 6, 999, 50, 4));
    CHECK(!fork_holding_rules_grant_legal(0, 6, 999, 49, 4));
    CHECK(!fork_holding_rules_grant_legal(0, 6, 999, 60, 0));
    CHECK(!fork_holding_rules_grant_legal(1, 30, 11, 80, 4));
    CHECK(!fork_holding_rules_grant_legal(1, 30, 12, 64, 4));
    CHECK(fork_holding_rules_grant_legal(1, 30, 12, 65, 4));
    CHECK(!fork_holding_rules_grant_legal(FORK_HOLDINGS_MAX, 99, 99, 100, 4));
}

/**
 * Balance: holdings add upside, never carry the city (pillar 4). A mid city of about 5,000 people
 * uses roughly 6 loads of wine a month (assumption, to check in play); a holding should cover 10-25%
 * of that: 0.6 to 1.5 loads a month over five years, for every trait at normal tax, with the governor
 * acting by his trait.
 */
static void test_balance(void)
{
    for (int trait = 0; trait < FORK_GOV_TRAITS; trait++) {
        fork_holding_state s;
        fork_holding_rules_init(&s, WINE, trait);
        int loads = 0, lost = 0;
        for (int month = 1; month <= 60 && !lost; month++) {
            fork_holding_rules_apply_deed(fork_holding_rules_default_deed(&s, month), &s);
            if (s.help_asked) {
                fork_holding_rules_refuse_help(&s); // the stingy player
            }
            fork_holding_month m;
            fork_holding_rules_month(&s, &m);
            loads += m.ship_loads;
            lost = m.lost;
        }
        CHECK(!lost);
        CHECK(loads * 10 >= 6 * 60);   // 0.6 a month
        CHECK(loads * 10 <= 15 * 60);  // 1.5 a month
    }
    // High tax forever on a trade holding: it pays more, then falls into revolt and is lost within a few years
    fork_holding_state s;
    fork_holding_rules_init(&s, 0, FORK_GOV_HONEST);
    s.tax = FORK_TAX_HIGH;
    int lost_month = 0;
    for (int month = 1; month <= 60 && !lost_month; month++) {
        fork_holding_month m;
        fork_holding_rules_month(&s, &m);
        if (m.lost) {
            lost_month = month;
        }
    }
    CHECK(lost_month > 12 && lost_month < 36);
}

void test_holdings(void)
{
    test_shipments();
    test_trade_focus();
    test_loyalty();
    test_deeds();
    test_grants();
    test_balance();
}
