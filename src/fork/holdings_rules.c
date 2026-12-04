#include "fork/holdings_rules.h"

#include <string.h>

static int bound(int v, int lo, int hi)
{
    return v < lo ? lo : v > hi ? hi : v;
}

static const int TAX_LOYALTY[] = { 2, 0, -3 };
static const int TRADE_PAYMENT[] = { 150, 250, 350 };

void fork_holding_rules_init(fork_holding_state *s, int focus_good, int trait)
{
    memset(s, 0, sizeof(*s));
    s->focus_good = focus_good;
    s->tax = FORK_TAX_NORMAL;
    s->trait = bound(trait, 0, FORK_GOV_TRAITS - 1);
    s->loyalty = FORK_HOLDING_START_LOYALTY;
    s->months_to_shipment = FORK_HOLDING_SHIP_MONTHS;
    s->months_since_help = 12;
    s->months_since_deed = 12;
}

int fork_holding_rules_trait_output(int trait)
{
    static const int OUTPUT[] = { 90, 120, 110, 85 };
    return OUTPUT[bound(trait, 0, FORK_GOV_TRAITS - 1)];
}

static int monthly_loyalty_change(const fork_holding_state *s)
{
    int change = TAX_LOYALTY[bound(s->tax, 0, 2)];
    if (s->trait == FORK_GOV_TIMID) {
        change += 1;
    }
    return change;
}

int fork_holding_rules_forecast(const fork_holding_state *s)
{
    int loyalty = s->loyalty + monthly_loyalty_change(s);
    if (s->months_to_shipment == 1 && s->focus_good) {
        loyalty -= 1; // each shipment costs a little goodwill
    }
    return bound(loyalty, 0, 100);
}

static int scale_output(const fork_holding_state *s, int base)
{
    int percent = fork_holding_rules_trait_output(s->trait);
    if (s->crack_down_months > 0) {
        percent /= 2;
    }
    // Rounded to the nearest whole load or denarius
    return (base * percent + 50) / 100;
}

int fork_holding_rules_shipment_size(const fork_holding_state *s)
{
    if (!s->focus_good) {
        return 0;
    }
    int base = s->loyalty >= 50 ? 3 : s->loyalty >= 25 ? 2 : 0;
    int loads = scale_output(s, base);
    if (s->invest_next && loads > 0) {
        loads--;
    }
    return loads;
}

int fork_holding_rules_payment(const fork_holding_state *s)
{
    if (s->focus_good) {
        return 0;
    }
    if (s->loyalty < 25) {
        return 0;
    }
    int pay = scale_output(s, TRADE_PAYMENT[bound(s->tax, 0, 2)]);
    if (s->invest_next) {
        pay -= pay / 3;
    }
    return pay;
}

void fork_holding_rules_month(fork_holding_state *s, fork_holding_month *out)
{
    memset(out, 0, sizeof(*out));
    int before = s->loyalty;
    s->loyalty = bound(s->loyalty + monthly_loyalty_change(s), 0, 100);
    s->months_since_help++;
    s->months_since_deed++;
    if (s->crack_down_months > 0) {
        s->crack_down_months--;
    }
    if (--s->months_to_shipment <= 0) {
        s->months_to_shipment = FORK_HOLDING_SHIP_MONTHS;
        if (s->focus_good) {
            out->ship_loads = fork_holding_rules_shipment_size(s);
            if (out->ship_loads > 0) {
                s->loyalty = bound(s->loyalty - 1, 0, 100);
            }
            if (s->skim_next && out->ship_loads > 0) {
                out->skimmed = 1; // one load: 15% of a quarter's three, rounded up to a whole load
                out->ship_loads--;
            }
        } else {
            out->pay_denarii = fork_holding_rules_payment(s);
            if (s->skim_next) {
                out->skimmed = out->pay_denarii * FORK_HOLDING_SKIM_PERCENT / 100;
                out->pay_denarii -= out->skimmed;
            }
        }
        s->skim_next = 0;
        s->invest_next = 0;
    }
    if (s->loyalty < FORK_HOLDING_LOST_LOYALTY) {
        if (++s->months_disloyal >= FORK_HOLDING_LOST_MONTHS) {
            out->lost = 1;
        }
    } else {
        s->months_disloyal = 0;
    }
    out->loyalty_change = s->loyalty - before;
}

int fork_holding_rules_deed_legal(fork_governor_deed deed, const fork_holding_state *s)
{
    switch (deed) {
        case FORK_GOV_DEED_NOTHING:
            return 1;
        case FORK_GOV_DEED_INVEST:
            return !s->invest_next && s->loyalty < 80 && s->months_since_deed >= 2;
        case FORK_GOV_DEED_SKIM:
            // Only a greedy or ambitious governor even considers it
            return (s->trait == FORK_GOV_GREEDY || s->trait == FORK_GOV_AMBITIOUS) && !s->skim_next &&
                s->months_since_deed >= 2;
        case FORK_GOV_DEED_CRACK_DOWN:
            return s->loyalty < 35 && s->crack_down_months == 0 && s->trait != FORK_GOV_TIMID;
        case FORK_GOV_DEED_FEAST:
            return s->loyalty < 70 && s->months_since_deed >= 3;
        case FORK_GOV_DEED_ASK_HELP:
            return s->trait == FORK_GOV_AMBITIOUS && !s->help_asked && s->months_since_help >= 6;
        default:
            return 0;
    }
}

int fork_holding_rules_menu(const fork_holding_state *s, fork_governor_deed *deeds)
{
    int n = 0;
    for (int d = 0; d < FORK_GOV_DEED_NUM; d++) {
        if (fork_holding_rules_deed_legal((fork_governor_deed) d, s)) {
            deeds[n++] = (fork_governor_deed) d;
        }
    }
    return n;
}

void fork_holding_rules_apply_deed(fork_governor_deed deed, fork_holding_state *s)
{
    if (deed == FORK_GOV_DEED_NOTHING) {
        return;
    }
    s->months_since_deed = 0;
    switch (deed) {
        case FORK_GOV_DEED_INVEST:
            s->invest_next = 1;
            s->loyalty = bound(s->loyalty + 6, 0, 100);
            break;
        case FORK_GOV_DEED_SKIM:
            s->skim_next = 1;
            break;
        case FORK_GOV_DEED_CRACK_DOWN:
            s->loyalty = bound(s->loyalty + 12, 0, 100);
            s->crack_down_months = 3;
            break;
        case FORK_GOV_DEED_FEAST:
            s->loyalty = bound(s->loyalty + 4, 0, 100);
            break;
        case FORK_GOV_DEED_ASK_HELP:
            s->help_asked = 1;
            s->months_since_help = 0;
            break;
        default:
            break;
    }
}

fork_governor_deed fork_holding_rules_default_deed(const fork_holding_state *s, int month)
{
    // Without an AI the trait decides, so the game still plays with no key
    fork_governor_deed wanted = FORK_GOV_DEED_NOTHING;
    if (s->loyalty < 35) {
        wanted = s->trait == FORK_GOV_TIMID ? FORK_GOV_DEED_FEAST : FORK_GOV_DEED_CRACK_DOWN;
    } else if (s->trait == FORK_GOV_GREEDY && month % 4 == 0) {
        wanted = FORK_GOV_DEED_SKIM;
    } else if (s->trait == FORK_GOV_AMBITIOUS && month % 6 == 0) {
        wanted = FORK_GOV_DEED_ASK_HELP;
    } else if (s->trait == FORK_GOV_HONEST && month % 5 == 0) {
        wanted = FORK_GOV_DEED_INVEST;
    }
    return fork_holding_rules_deed_legal(wanted, s) ? wanted : FORK_GOV_DEED_NOTHING;
}

void fork_holding_rules_refuse_help(fork_holding_state *s)
{
    s->help_asked = 0;
    s->loyalty = bound(s->loyalty - FORK_HOLDING_HELP_REFUSED_LOYALTY, 0, 100);
}

int fork_holding_rules_grant_legal(int holdings, int months_into_game, int months_since_grant, int trust,
    int candidates)
{
    if (holdings >= FORK_HOLDINGS_MAX || candidates <= 0) {
        return 0;
    }
    if (holdings == 0) {
        return months_into_game >= FORK_HOLDING_FIRST_GRANT_MONTH && trust >= FORK_HOLDING_FIRST_GRANT_TRUST;
    }
    return trust >= FORK_HOLDING_GRANT_TRUST && months_since_grant >= FORK_HOLDING_GRANT_PACE_MONTHS;
}

const char *fork_governor_trait_name(int trait)
{
    static const char *NAMES[] = { "honest", "greedy", "ambitious", "timid" };
    return NAMES[bound(trait, 0, FORK_GOV_TRAITS - 1)];
}

const char *fork_governor_deed_name(fork_governor_deed deed)
{
    static const char *NAMES[] = { "nothing", "invest", "skim", "crack_down", "feast", "ask_help" };
    return deed >= 0 && deed < FORK_GOV_DEED_NUM ? NAMES[deed] : "nothing";
}

const char *fork_holding_tax_name(int tax)
{
    static const char *NAMES[] = { "low", "normal", "high" };
    return NAMES[bound(tax, 0, 2)];
}
