#include "fork/emperor_rules.h"

#include <string.h>

static const int TRUST_CHANGES[FORK_TRUST_NUM_EVENTS] = { 4, 1, -3, -6, 2, 4, -3, -FORK_WARN_TRUST };

static const char *ACTION_NAMES[FORK_ACTION_NUM] = { "none", "demand", "praise", "warn", "extend", "forgive" };

int fork_rules_trust_change(fork_trust_event event)
{
    return event >= 0 && event < FORK_TRUST_NUM_EVENTS ? TRUST_CHANGES[event] : 0;
}

static int clamp(int value, int min, int max)
{
    return value < min ? min : value > max ? max : value;
}

int fork_rules_apply_trust(int trust, fork_trust_event event)
{
    return clamp(trust + fork_rules_trust_change(event), 0, 100);
}

int fork_rules_trust_drift(int trust)
{
    return trust < FORK_TRUST_START ? trust + 1 : trust > FORK_TRUST_START ? trust - 1 : trust;
}

const char *fork_rules_stance(int trust)
{
    if (trust >= FORK_TRUST_TRUSTING) {
        return "trusting";
    }
    return trust <= FORK_TRUST_SUSPICIOUS ? "suspicious" : "watchful";
}

int fork_rules_scale_favour(int delta, int trust)
{
    int scaled = delta;
    if (trust >= FORK_TRUST_TRUSTING) {
        scaled = delta > 0 ? delta * 3 / 2 : delta / 2;
    } else if (trust <= FORK_TRUST_SUSPICIOUS) {
        scaled = delta > 0 ? delta / 2 : delta * 3 / 2;
    }
    return clamp(scaled, -FORK_LETTER_FAVOUR_CAP, FORK_LETTER_FAVOUR_CAP);
}

int fork_rules_action_legal(fork_emperor_action action, const fork_rules_context *c)
{
    switch (action) {
        case FORK_ACTION_NONE:
            return 1;
        case FORK_ACTION_DEMAND:
            return c->open_play && c->demand_review && c->has_demand_candidate;
        case FORK_ACTION_PRAISE:
            return c->trust >= 55 && c->months_since_praise >= 12;
        case FORK_ACTION_WARN:
            return c->warn_cause;
        case FORK_ACTION_EXTEND:
            return c->extend_target >= 0 && (c->governor_asked_more_time || c->trust >= 60);
        case FORK_ACTION_FORGIVE:
            return c->forgive_target >= 0 && c->trust >= 70 && c->months_since_forgive >= 12;
        default:
            return 0;
    }
}

const char *fork_rules_action_name(fork_emperor_action action)
{
    return action >= 0 && action < FORK_ACTION_NUM ? ACTION_NAMES[action] : "none";
}

fork_emperor_action fork_rules_action_from_name(const char *name)
{
    if (!name) {
        return FORK_ACTION_NONE;
    }
    for (int i = 0; i < FORK_ACTION_NUM; i++) {
        if (strcmp(name, ACTION_NAMES[i]) == 0) {
            return (fork_emperor_action) i;
        }
    }
    return FORK_ACTION_NONE;
}

int fork_rules_demand_share(int months_in_office, int rank, int trust)
{
    if (months_in_office < FORK_GRACE_MONTHS) {
        return 5;
    }
    int share = 15 + (rank > 0 ? rank / 3 : 0) + (trust <= FORK_TRUST_SUSPICIOUS ? 2 : 0);
    return share > 20 ? 20 : share;
}

int fork_rules_demand_goods(int stock, int monthly_net, int share)
{
    int base = (stock > 0 ? stock : 0) + 6 * (monthly_net > 0 ? monthly_net : 0);
    int amount = base * share / 100;
    amount -= amount % 5;
    return amount >= 5 ? amount : 0;
}

int fork_rules_demand_denarii(int treasury, int share)
{
    if (treasury <= 0) {
        return 0;
    }
    if (share > 15) {
        share = 15;
    }
    int amount = treasury * share / 100;
    amount -= amount % 10;
    return amount >= 100 ? amount : 0;
}
