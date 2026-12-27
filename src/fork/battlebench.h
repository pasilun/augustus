#ifndef FORK_BATTLEBENCH_H
#define FORK_BATTLEBENCH_H

#include "figure/figure.h"

/*
 * A battle on open ground between the city's legions and attackers, for tools/agent/battles.py (11.6z p1).
 * Test code: runs only from attackcheck.c with FORK_ATTACKCHECK_FIELD set. Prints one line and returns.
 *
 * field: "<start number> <script of the legions> <script of the attackers>".
 * A script is a string of letters, "-" for none; see battlebench.c.
 */
void fork_battlebench_run(const char *field);

// ---- the same field and scripts for playbattle.c, where the player leads one side ----

#define FORK_BATTLES_TO_PLAY 5
#define FORK_BATTLE_GROUPS 16 // the most on a side

typedef struct {
    int id;
    int kind; // figure_type
    int men;
    int fighting;
    int broken; // once, and then for good
    int u, v; // the middle of its men: u from the legions' start towards the attackers' (26 tiles), v to the side
} fork_battlebench_group_info;

/** The side the player leads: 0 the city's legions (red), 1 the attackers (blue) */
int fork_battlebench_your_side(int battle);

/** Groups of 16 of this fork_attack_kind among the attackers in the battle (1 to FORK_BATTLES_TO_PLAY) */
int fork_battlebench_groups_abroad(int battle, int kind);

/** Puts both sides on the field, everyone else off it. The number says which side stands at which end. @return 0 if a group is missing */
int fork_battlebench_line_up(int battle, int number);

/** The enemy's script gives its orders, and the city is kept quiet; every 13 ticks */
void fork_battlebench_lead_enemy(int battle, int tick);

enum { FORK_BATTLE_NO_ORDER, FORK_BATTLE_LINE, FORK_BATTLE_COLUMN, FORK_BATTLE_ATTACK, FORK_BATTLE_BACK, FORK_BATTLE_BEHIND };

/**
 * An order from the mind that leads a side instead of its script (battlemind.h). kind: whom to attack, a figure_type, 0 for any.
 * @return 0 if there is no such group or it is out of the battle
 */
int fork_battlebench_mind_order(int side, int index, int what, int kind);

// ---- the war between the two cities, in which a mind may lead the opponent's soldiers (battlemind.h) ----

/**
 * The legions of the open city and the groups that attack it become the two sides; nobody is moved. side: the mind's own
 */
void fork_battlebench_war_begin(int side);

/** @return 0 if no enemy is near a group of this side; else u and v are the middle of the fight */
int fork_battlebench_war_middle(int side, int *u, int *v);

/** Every 13 ticks: groups with an order from the mind follow it, the others are led by code */
void fork_battlebench_war_lead(int side);

/** The mind's orders are forgotten: code leads all */
void fork_battlebench_war_release(void);

/** @return 1 if this formation follows an order of the mind, so that code leaves it alone */
int fork_battlebench_war_leads(int formation_id);

/** Men in groups that stand, or all who are alive, also those who have left the field */
int fork_battlebench_men(int side, int standing);

/** One of the attackers has left over the edge of the map */
void fork_battlebench_on_fled(const figure *f);

/** @return 0 if the side (0 the legions, 1 the attackers) has no such group */
int fork_battlebench_group(int side, int index, fork_battlebench_group_info *info);

void fork_battlebench_to_field(int x, int y, int *u, int *v);

int fork_battlebench_tile(int u, int v);

#endif // FORK_BATTLEBENCH_H
