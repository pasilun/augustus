#ifndef FORK_ATTACK_H
#define FORK_ATTACK_H

#include "figure/figure.h"
#include "figure/formation.h"
#include "figure/properties.h"

/*
 * Orders for soldiers who attack a city (11.6z a): a formation of attackers is told where to stand, instead of the
 * game picking its target. Orders are not saved with the game.
 */

/**
 * Orders a formation of attackers to a place. The formation stands on the nearest tile with room for it.
 * @return 1 if ordered, 0 if refused: no such attackers, no room near the tile, or no way there over land
 */
int fork_attack_order(int formation_id, int x, int y);

/** @return 1 if the formation has an order; x and y are then the tile where it is to stand */
int fork_attack_get_order(int formation_id, int *x, int *y);

void fork_attack_clear_order(int formation_id);
void fork_attack_clear_all(void);

/*
 * The player commands the attackers (11.6z b): their groups are clicked and sent like legions at home, and the city's
 * own legions, which are then the opponent's, can't be. Off by default, and cleared with the orders.
 */
void fork_attack_set_player_commands(int on);
int fork_attack_player_commands(void);

/** The opponent gives orders to his own legions (11.6z e): on only while defence.c does it */
void fork_attack_set_his_orders(int on);

/** @return 1 if an order to the city's legions is to be refused, as the player gives it and they aren't his */
int fork_attack_blocks_legions(void);

/** @return 1 if the player may select the formation: a Roman attacker when he commands them, else any */
int fork_attack_may_select(int formation_id);

/** @return the group of attackers on the tile, or 0 */
int fork_attack_group_at(int grid_offset);

/**
 * A click on the map with a group selected. A refused order shows a warning and keeps the group selected.
 * @return 0 if the player doesn't command attackers, so that the click is for a legion
 */
int fork_attack_map_click(int formation_id, int x, int y);

/*
 * Equal soldiers (11.6z e): the groups the player sends are of a kind and fight with the figures and formation bonuses
 * of that fort type, instead of as Caesar's own soldiers. Not saved; cleared with the orders.
 */
typedef enum {
    FORK_ATTACK_NONE = 0,
    FORK_ATTACK_LEGIONARY = 1,
    FORK_ATTACK_INFANTRY = 2, // the numbers are in saves
    FORK_ATTACK_JAVELIN = 3,
    FORK_ATTACK_MOUNTED = 4,
    FORK_ATTACK_ARCHER = 5,
    FORK_ATTACK_KINDS
} fork_attack_kind;

void fork_attack_set_kind(int formation_id, fork_attack_kind kind);
/** After a load: the kind only, morale and training are in the save */
void fork_attack_restore_kind(int formation_id, fork_attack_kind kind);
fork_attack_kind fork_attack_get_kind(int formation_id);

/** @return the kind that soldiers of this fort type attack as */
fork_attack_kind fork_attack_kind_of_fort(figure_type type);

/** @return the type whose rules the formation fights by: the fort type of its kind, else its own type */
figure_type fork_attack_fights_as(const formation *m);

/** @return the figures the soldier fights with: those of his kind, else those of his own type */
const figure_properties *fork_attack_properties(const figure *f);

/** @return the missile the soldier throws or shoots when he stands, with its delay and range, or FIGURE_NONE */
figure_type fork_attack_missile(const figure *f, int *delay, int *range);

/** @return the strength of a missile: that of the fort type's own if a soldier with a kind sent it */
int fork_attack_missile_strength(const figure *missile);

/** The soldier moves as fast as his fort type; infantry goes at the legionary's pace. All others move as before */
void fork_attack_move(figure *f, int factor);

/*
 * A group with a kind that has come to the place it was ordered to holds it, by the rules of a legion at its standard
 * (11.6z p4): nobody chases, each man goes back to his place when the fight is over. Until then it fights as before, and so
 * does a group without an order. A new order moves it on. Only with "opponent" on.
 */

/** For the battle bench only (F1 of the flat field tests): this process plays without the rule. Nothing in play calls it */
void fork_attack_bench_without_line_rule(void);

/** @return 1 if the group holds the place it was ordered to */
int fork_attack_holds(const formation *m);

/** Where the group goes: in x and y the place of its order; it stops on the way to shoot */
void fork_attack_place(formation *m, int *x, int *y);

/** @return 1 if the man belongs to a group that holds its place; he then stays, or goes back to his own place in it */
int fork_attack_stand(figure *f, const formation *m);

/** A man with a kind is on his last tile but still between two: he ends the step first. Stopped there he would count as arrived
 * at every later order, and go one fifteenth of a tile a day */
int fork_attack_in_a_step(const figure *f);

/** A man with a kind is in his place: he is idle, as a soldier who comes to his standard */
void fork_attack_arrive(figure *f);

/** @return 1 if the soldier was drawn as one of his fort type; dir is the one on the screen */
int fork_attack_draw(figure *f, int dir);

/** Sets whether a group with a kind stands or charges, by the legions' rules; nothing for others */
void fork_attack_update_movement(formation *m);

/** The formation is gone: its order and kind are forgotten */
void fork_attack_forget(int formation_id);

/**
 * A soldier with a kind who stands strikes whoever is beside him, as a legionary, infantryman or horseman does at his
 * standard (11.6z p2). He stands when he is in his place in the group and not on the way or in a chase; a group needs no order for it.
 * In a group that holds its place he strikes from where he is, and legionaries in a double line throw javelins (p4)
 */
void fork_attack_strike_neighbours(figure *f, const formation *m);

/*
 * The player leads his groups abroad with what he has for legions at home (11.6z p8): the same sidebar, right-click window, advisor,
 * hotkey and formations. All of it only while fork_attack_blocks_legions().
 */

/** @return 1 if the player leads this group of attackers: it takes the orders of the legions' windows */
int fork_attack_commanded(const formation *m);

int fork_attack_commanded_man(const figure *f);

/** @return the player's group on this tile, 0 if there is none or he leads his legions */
int fork_attack_group_to_show(int grid_offset);

/** The player's own order: on open ground it is that tile, as a legion's, whoever stands around it */
int fork_attack_order_by_hand(formation *m, int x, int y);

/** @return 1 if it belongs in the player's lists: the legions, or his groups abroad */
int fork_attack_listed(const formation *m);

/** @return how many formations its kind of soldier has: 3 to 5, as in building_info.c */
int fork_attack_formations_of(const formation *m);

/** "Back to fort": it leaves over the edge where it came in; the visit counts who gets there. An order turns it back until then */
void fork_attack_send_home(formation *m);
int fork_attack_leaves(const formation *m);
int fork_attack_can_turn_back(const formation *m);

int fork_attack_mops_up(const formation *m);

/** Mopping up or on the way home: @return 1 if neither the order nor the enemy AI leads it now */
int fork_attack_leads_itself(formation *m);

/**
 * While the player leads the attackers, a legion's standard must not show him where it was ordered to (11.6z p15): it is drawn with its
 * men instead. Only what is drawn: the figure itself stays at the order, because attackers looking for room go round it.
 * @return 1 if this figure is such a standard, not to be drawn
 */
int fork_attack_hides_standard(const figure *f);

/** The index-th standard of such a legion that is drawn on this tile, 0 for none */
const figure *fork_attack_enemy_standard(int grid_offset, int index);

/** For a picture of the field without the player's own standards and highlights */
void fork_attack_hide_own(int hide);

/** The index-th standard on this tile, only to be drawn or clicked: it isn't among the city's figures. 0 for none */
const figure *fork_attack_standard(int grid_offset, int index);

/** A man who stands in his place looks where the group does */
int fork_attack_standing_direction(const figure *f, const formation *m, int dir);

#endif // FORK_ATTACK_H
