#include "fork/citizens_rules.h"

#include <stddef.h>

static const char *KIND_NAMES[FORK_CITIZEN_NUM_KINDS] = { "merchant", "priest", "guild leader", "patrician" };

static const char *TRAIT_NAMES[FORK_TRAIT_NUM] = {
    "greedy", "pious", "proud", "generous", "timid", "ambitious", "loyal", "quarrelsome"
};

static const char *DEED_NAMES[FORK_DEED_NUM] = {
    "nothing", "hoard", "sell", "petition", "praise", "decry", "strike", "donate", "leave"
};

static const char *GRIEVANCE_WISH[FORK_GRIEVANCE_NUM] = {
    "", "lower taxes", "more food in the markets", "work for the idle", "games or a festival",
    "a festival for their god"
};

static const char *GRIEVANCE_TEXT[FORK_GRIEVANCE_NUM] = {
    "nothing troubles them", "taxes are too high", "food is running short", "too many are out of work",
    "there have been no games for years", "their god is angry and neglected"
};

const char *fork_citizen_kind_name(fork_citizen_kind kind)
{
    return kind >= 0 && kind < FORK_CITIZEN_NUM_KINDS ? KIND_NAMES[kind] : "citizen";
}

const char *fork_citizen_trait_name(fork_citizen_trait trait)
{
    return trait >= 0 && trait < FORK_TRAIT_NUM ? TRAIT_NAMES[trait] : "plain";
}

const char *fork_citizen_deed_name(fork_citizen_deed deed)
{
    return deed >= 0 && deed < FORK_DEED_NUM ? DEED_NAMES[deed] : "nothing";
}

const char *fork_citizen_grievance_wish(fork_citizen_grievance grievance)
{
    return grievance >= 0 && grievance < FORK_GRIEVANCE_NUM ? GRIEVANCE_WISH[grievance] : "";
}

const char *fork_citizen_grievance_text(fork_citizen_grievance grievance)
{
    return grievance >= 0 && grievance < FORK_GRIEVANCE_NUM ? GRIEVANCE_TEXT[grievance] : GRIEVANCE_TEXT[0];
}

static int has(fork_citizen_grievance g, const fork_citizen_facts *f)
{
    switch (g) {
        case FORK_GRIEVANCE_TAXES: return f->tax_percentage >= 10;
        case FORK_GRIEVANCE_FOOD: return f->has_food_production && f->food_supply_months < 1;
        case FORK_GRIEVANCE_WORK: return f->unemployment_percentage >= 15;
        case FORK_GRIEVANCE_GAMES: return f->months_since_festival >= 24;
        case FORK_GRIEVANCE_GOD: return f->god_happiness < 40;
        default: return 0;
    }
}

fork_citizen_grievance fork_citizen_rules_grievance(fork_citizen_kind kind, const fork_citizen_facts *facts)
{
    // Each kind cares about different things first
    static const fork_citizen_grievance ORDER[FORK_CITIZEN_NUM_KINDS][5] = {
        { FORK_GRIEVANCE_FOOD, FORK_GRIEVANCE_TAXES, FORK_GRIEVANCE_WORK, FORK_GRIEVANCE_GAMES, FORK_GRIEVANCE_NONE },
        { FORK_GRIEVANCE_GOD, FORK_GRIEVANCE_FOOD, FORK_GRIEVANCE_GAMES, FORK_GRIEVANCE_NONE, FORK_GRIEVANCE_NONE },
        { FORK_GRIEVANCE_WORK, FORK_GRIEVANCE_FOOD, FORK_GRIEVANCE_TAXES, FORK_GRIEVANCE_NONE, FORK_GRIEVANCE_NONE },
        { FORK_GRIEVANCE_TAXES, FORK_GRIEVANCE_GAMES, FORK_GRIEVANCE_FOOD, FORK_GRIEVANCE_NONE, FORK_GRIEVANCE_NONE },
    };
    if (kind < 0 || kind >= FORK_CITIZEN_NUM_KINDS) {
        return FORK_GRIEVANCE_NONE;
    }
    for (int i = 0; i < 5 && ORDER[kind][i] != FORK_GRIEVANCE_NONE; i++) {
        if (has(ORDER[kind][i], facts)) {
            return ORDER[kind][i];
        }
    }
    return FORK_GRIEVANCE_NONE;
}

static int clamp(int value, int min, int max)
{
    return value < min ? min : value > max ? max : value;
}

int fork_citizen_rules_mood(int mood, int trait, const fork_citizen_facts *facts, int has_grievance)
{
    int target = clamp(facts->sentiment, 0, 100);
    if (has_grievance) {
        target -= 20;
    }
    if (trait == FORK_TRAIT_LOYAL || trait == FORK_TRAIT_GENEROUS) {
        target += 10;
    } else if (trait == FORK_TRAIT_QUARRELSOME || trait == FORK_TRAIT_PROUD) {
        target -= 10;
    }
    target = clamp(target, 0, 100);
    mood = clamp(mood, 0, 100);
    int step = (target - mood) / 3;
    if (step == 0 && target != mood) {
        step = target > mood ? 1 : -1;
    }
    return clamp(mood + step, 0, 100);
}

int fork_citizen_rules_income(fork_citizen_kind kind)
{
    switch (kind) {
        case FORK_CITIZEN_PATRICIAN: return 20;
        case FORK_CITIZEN_MERCHANT: return 15;
        case FORK_CITIZEN_GUILD: return 10;
        default: return 5;
    }
}

int fork_citizen_rules_deed_legal(fork_citizen_deed deed, const fork_citizen_state *c,
    const fork_citizen_facts *facts)
{
    (void) facts;
    int grievance = c->grievance != FORK_GRIEVANCE_NONE;
    switch (deed) {
        case FORK_DEED_NOTHING:
            return 1;
        case FORK_DEED_HOARD:
            return c->has_good && c->price_steps < FORK_CITIZEN_PRICE_STEPS_MAX;
        case FORK_DEED_SELL:
            return c->has_good && c->price_steps > -FORK_CITIZEN_PRICE_STEPS_MAX;
        case FORK_DEED_PETITION:
            return grievance && c->months_since_petition >= FORK_CITIZEN_PETITION_PACE_MONTHS;
        case FORK_DEED_PRAISE:
            return !grievance && c->mood >= FORK_CITIZEN_PRAISE_MOOD;
        case FORK_DEED_DECRY:
            return grievance && c->mood < FORK_CITIZEN_DECRY_MOOD;
        case FORK_DEED_STRIKE:
            return c->has_workplace && grievance && c->mood < FORK_CITIZEN_STRIKE_MOOD &&
                c->months_since_strike >= FORK_CITIZEN_STRIKE_PACE_MONTHS;
        case FORK_DEED_DONATE:
            return c->purse >= FORK_CITIZEN_DONATION && c->mood >= 50;
        case FORK_DEED_LEAVE:
            return c->mood < FORK_CITIZEN_LEAVE_MOOD && c->months_unhappy >= FORK_CITIZEN_LEAVE_MONTHS;
        default:
            return 0;
    }
}

int fork_citizen_rules_menu(const fork_citizen_state *citizen, const fork_citizen_facts *facts,
    fork_citizen_deed *deeds)
{
    int count = 0;
    for (int d = 0; d < FORK_DEED_NUM; d++) {
        if (fork_citizen_rules_deed_legal((fork_citizen_deed) d, citizen, facts)) {
            deeds[count++] = (fork_citizen_deed) d;
        }
    }
    return count;
}

int fork_citizen_rules_price_step(int base_price)
{
    return clamp(base_price / 20, 1, FORK_CITIZEN_PRICE_STEP_MAX);
}
