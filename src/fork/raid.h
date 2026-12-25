#ifndef FORK_RAID_H
#define FORK_RAID_H

#include "building/building.h"
#include "fork/raid_state.h"

#include <stddef.h>

/*
 * Raids on warehouses, by the same rule for both sides (11.6z o), only with "opponent" on in features.json. An army sent to raid is
 * led to one warehouse with goods; when 8 or more men have stood there for 8 days, they take one load for every two men
 * there, the most valuable goods first, and go home. The goods travel with the army and go into the sender's warehouses. In a
 * battle that the player commands himself, any warehouse his men hold like that is robbed, whatever they were sent for.
 *
 * Which warehouse: the one with the highest (worth of what the men can carry) x (tiles to the nearest fort, at most 40).
 */

/** Once a day, from conquest.c: leads the opponent's raiders, counts, loads */
void fork_raid_update(void);

/** Leads the raiders in the open city. During a visit it also says that no human commands them. @return 1 if they are raiders */
int fork_raid_lead(void);

/** @return 1 if the army in the open city was sent to raid: it doesn't count towards taking the city */
int fork_raid_is_raid(void);

/** @return 1 if led raiders are to go home: they have loaded, or there is nothing to take */
int fork_raid_over(void);

/**
 * Where should the city's legions go against raiders? To the ones at a warehouse if they stand at one, else to the
 * raiders nearest to a legion, wherever they are; not to the warehouse they want, which nobody in the city knows.
 * @return 0 if there are none
 */
int fork_raid_seen_at(int *x, int *y);

/** For checks: called just before the goods are taken out of a warehouse (1) and just after (0) */
void fork_raid_watch(void (*callback)(int before_loading));

/** @return 1 if attackers walk through this building instead of breaking it: the warehouse they raid, or in a battle
 * commanded by hand any warehouse */
int fork_raid_spares(building *b);

/** Around a visit (visit.c): before his city is open, when the soldiers have come, before it is written, and back at home */
int fork_raid_leaving_home(void);
void fork_raid_begin_visit(int raiding);
void fork_raid_end_visit(void);
void fork_raid_after_visit(int survivors);

/** The opponent's army has left the player's city with so many men: who fell carries nothing. He hears what they bring */
void fork_raid_his_way_home(int men);

/** Puts goods in the warehouses of the open city. What finds no room is in lost */
void fork_raid_unload(const int *goods, int *lost);

/** In the player's game: this side's army is home, and so much found no room */
void fork_raid_came_home(fork_raid_side side, const int *lost);

/** "3 loads of wine and 1 load of oil", or "nothing" */
void fork_raid_goods_text(const int *goods, char *text, size_t size);

#endif // FORK_RAID_H
