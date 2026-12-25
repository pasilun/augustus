#ifndef FORK_DEFENCE_H
#define FORK_DEFENCE_H

/*
 * The opponent leads his legions while the player attacks his city (11.6z e). A few rules, no model: a battle is too
 * fast for one. He gives only the orders a player could give: move, formation, return to fort.
 */

/** Gives the day's orders; does nothing outside a visit. Called whenever the legions are updated */
void fork_defence_update(void);

/** On by default, only during a visit. Off: his legions have no leader */
void fork_defence_set_active(int on);

#endif // FORK_DEFENCE_H
