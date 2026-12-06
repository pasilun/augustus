#ifndef FORK_OLDCITY_H
#define FORK_OLDCITY_H

#include "fork/holding_proto.h"
#include "fork/oldcity_plan.h"

#include <stdint.h>

/*
 * Holdings v3: "your old cities live on". The player keeps the city he built as a holding and founds a new one;
 * the old city's real save plays on in a background copy of the game, a quarter at a time, run by the governor
 * he chose. The governor knows what the player would have known there (the city's messages, its advisors and
 * overlays) and acts with the player's own tools, picked from a menu the game builds; the game decides every
 * effect. One holding. Switch: "holdings_v3" in features.json, with "v3_growth" and "v3_invasions" inside it.
 * Save section OLDC.
 */

#define OLDCITY_NAME_LENGTH 48
#define OLDCITY_GOVERNOR_LENGTH 40
#define OLDCITY_REPLACE_COST 300
#define OLDCITY_FUND_AMOUNT 500
#define OLDCITY_MAX_SAVE (8 * 1024 * 1024)
#define OLDCITY_MAX 3              /**< Empire mode step 1's stop rule: at most three old cities */
#define OLDCITY_MAX_LETTERS 12

/** What the player asks of a city: denarii (light, normal, heavy tribute), goods once a year, or nothing */
typedef enum { OLDCITY_FORM_DENARII = 0, OLDCITY_FORM_GOODS, OLDCITY_FORM_NONE, OLDCITY_FORMS } oldcity_form;

typedef enum { OLDCITY_TRIBUTE_LIGHT = 0, OLDCITY_TRIBUTE_NORMAL, OLDCITY_TRIBUTE_HEAVY, OLDCITY_TRIBUTES } oldcity_tribute;

typedef struct {
    int active;
    int pending;               /**< kept from a victory: becomes active when the next mission starts */
    char name[OLDCITY_NAME_LENGTH];
    char governor[OLDCITY_GOVERNOR_LENGTH];
    int trait;
    int loyalty;
    int kept_month;            /**< main-game month it began, -1 until the new city's first month */
    int quarters;
    int in_flight;             /**< a quarter is playing in the background copy */
    int planning;              /**< waiting for the governor's answer */
    int frozen;                /**< the background copy failed for good */
    int tribute;
    int prev_population;       /**< before the last quarter, for "since you last looked" */
    int kept_population;       /**< at the first report, for "since you kept it" */
    int total_tribute;         /**< sent home since it was kept */
    int total_skimmed;         /**< kept by a greedy governor since it was kept */
    int total_built;           /**< buildings he has really placed since he took charge (OLDC v2 JSON; old saves: 0) */
    int seen_risks;            /**< what worried him when he planned: 1 fire, 2 health, 4 a god, 8 Caesar */
    int acted_on;              /**< which of those he answered */
    char outcome[OLDCITY_TEXT];/**< the bet's result: what he left or answered, and what came of it */
    // the capital
    int ask_amount, ask_month; /**< his request for money, unanswered */
    int fund_pending;          /**< denarii the capital sent, delivered with the next quarter */
    int danger_quarters;       /**< quarters in revolt, starving or bankrupt: lost after three */
    // what he did
    char why[OLDCITY_WHY];
    char last_did[OLDCITY_TEXT];
    holding_report last;
    // the year so far, for the digest
    int year_people, year_built, year_spent, year_repaired, year_burned, year_tribute;
    char year_why[OLDCITY_WHY];
    // the empire (Empire mode step 1)
    int due;                   /**< its quarter waits for the background copy, which serves one city at a time */
    int home_x, home_y;        /**< its own city on the empire map, from its save (-1 until the first report) */
    int form;                  /**< oldcity_form */
    int good;                  /**< the good asked for; 0: whatever it holds most of */
    int last_tribute;          /**< denarii it sent home last quarter */
    int last_goods, last_goods_resource; /**< the last goods delivery, in loads */
    int good_stock;            /**< loads of the asked-for good in its warehouses at the last report */
    int held_goods, held_resource; /**< goods your warehouses had no room for: he keeps them and tries each quarter */
    struct {
        int ids[OLDCITY_MAX_LETTERS]; /**< his letters in the message list, newest last: each has a Reply */
        int count;
        int last_quarter;      /**< quarter of his last letter */
    } mail;
    // the city itself, as the background copy last saved it
    uint8_t *save;
    int save_len;
} fork_oldcity;

void fork_oldcity_register(void);
/** From fork_new_game(), after the sections' reset: a kept city comes along into the new game */
void fork_oldcity_on_new_game(void);
void fork_oldcity_month_end(void);
void fork_oldcity_on_frame(void);
void fork_oldcity_shutdown(void);

const fork_oldcity *fork_oldcity_get(void);  /**< the first old city, 0 when there is none */
int fork_oldcity_count(void);                /**< old cities playing on (not those waiting for a new mission) */
const fork_oldcity *fork_oldcity_at(int index);
/** Carries the old cities into the next mission without keeping this one (Empire mode, list full) */
void fork_oldcity_carry_list(void);
/** Standing orders from the empire map's province panel */
const char *fork_oldcity_cycle_form(int index);
/** The Report button: his latest quarter as a letter in the message list, only when asked (no timer, no AI) */
const char *fork_oldcity_post_report(int index);
const char *fork_oldcity_cycle_good(int index);
/** Recalls the governor of the index-th old city and appoints candidate 0 or 1 (fork_oldcity_candidates) */
const char *fork_oldcity_recall(int index, int candidate);
/** Index (among active cities) of the city whose letter is being answered, -1 if none */
int fork_oldcity_reply_city_index(void);
/** The Reply answer at index recalls the governor: the choice of successor opens instead */
int fork_oldcity_reply_is_recall(int index);
/** Goods he can really send this year: by loyalty, at most half his stock */
int fork_oldcity_goods_this_year(int index);
/** Months until its next goods delivery (form goods), -1 if none is due */
int fork_oldcity_months_to_goods(int index);
int fork_oldcity_can_keep(const char **why);
/** The two governors offered when keeping a city: names and traits for the window's buttons */
void fork_oldcity_candidates(char names[2][OLDCITY_GOVERNOR_LENGTH], int traits[2]);
/** Keeps the city as a holding with candidate 0 or 1; it comes along into the next new game (the next mission). */
const char *fork_oldcity_keep(int candidate);
const char *fork_oldcity_cycle_tribute(void);
/** His letters carry a Reply: up to four answers (fund, refuse, send money, tribute, replace him) */
int fork_oldcity_owns_letter(int custom_message_id);
int fork_oldcity_reply_count(void);
const char *fork_oldcity_reply_label(int index);
const char *fork_oldcity_reply(int index);
const char *fork_oldcity_governor_name(void);
const char *fork_oldcity_send_money(void);
const char *fork_oldcity_fund_request(void);
const char *fork_oldcity_refuse_request(void);
const char *fork_oldcity_replace_governor(void);
const char *fork_oldcity_tribute_name(int tribute);
int fork_oldcity_needs_attention(void);

// ---- Debug and self-test ----
/** Keeps the current city as a holding and stays in it (to test the background copy without a new city) */
const char *fork_oldcity_debug_keep_here(int trait);
/** Adds a saved game as an old city now (the test start; Empire mode step 1) */
const char *fork_oldcity_debug_add(const char *path, int trait);
/** The index-th old city asks for goods, at this loyalty, and its next quarter carries them */
void fork_oldcity_debug_goods_now(int index, int loyalty);
/** He holds these goods back, as if your warehouses had had no room */
void fork_oldcity_debug_hold(int index, int resource, int loads);
const char *fork_oldcity_debug_quarter(void);
void fork_oldcity_debug_kill_child(void);
void fork_oldcity_debug_status(void);
int fork_oldcity_debug_busy(void);
void fork_oldcity_debug_forget(void);
int fork_oldcity_debug_carried(void);
int fork_oldcity_debug_last_letter(void);

#endif // FORK_OLDCITY_H
