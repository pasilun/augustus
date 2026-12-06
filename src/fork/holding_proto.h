#ifndef FORK_HOLDING_PROTO_H
#define FORK_HOLDING_PROTO_H

/*
 * Holdings v3: the protocol between the game and the background copy that plays an old city. One JSON object
 * per line, each with a sequence number; the parent drops any report whose seq is not the one it waits for.
 * Pure: no game state, so it is unit-tested.
 *
 * The child is stateless between quarters: each command names the save to load and where to write the result.
 * So a crashed child is restarted from the last saved quarter.
 */

#define HOLDING_PROTO_MAX_LINE 8192
#define HOLDING_PROTO_PATH 512
#define HOLDING_PROTO_MAX_ACTIONS 3
#define HOLDING_PROTO_MAX_GROWTH 4

typedef enum {
    HOLDING_ACT_NONE = 0,
    HOLDING_ACT_BUILD,        /**< type, x, y from the menu; the child checks the plot again */
    HOLDING_ACT_PREPARE,      /**< arg: holding_risk; labour priority, plus the answering building at x, y if type */
    HOLDING_ACT_REPAIR,       /**< rebuild ruins: houses first, others while idle hands can staff them */
    HOLDING_ACT_TAX,          /**< arg: change in tax percent + 10 (8 lowers it by two, 12 raises it by two) */
    HOLDING_ACT_FESTIVAL,     /**< a small festival for the least happy god */
    HOLDING_ACT_COMPLY,       /**< arg: Caesar's request id: send what he asks for */
    HOLDING_ACT_FUND,         /**< arg: denarii the capital sends (booked as a donation in the holding) */
    HOLDING_ACT_TRIBUTE,      /**< arg: percent of the quarter's taxes sent home at its end */
    HOLDING_ACT_COUNT
} holding_action_kind;

typedef struct {
    int kind;
    int arg;
    int arg2;
    int type;
    int x;
    int y;
} holding_action;

typedef enum {
    HOLDING_CMD_NONE = 0,
    HOLDING_CMD_QUARTER,      /**< load in, act, run months, save out, report */
    HOLDING_CMD_QUIT
} holding_command_kind;

typedef struct {
    int seq;
    int cmd;
    char in[HOLDING_PROTO_PATH];
    char out[HOLDING_PROTO_PATH];
    int months;
    int invasions;            /**< leave the scenario's invasions in (switch v3_invasions) */
    int good;                 /**< goods tribute: the good asked for (0: the one it holds most of) */
    int goods_loads;          /**< goods tribute: loads to take from its warehouses (at most half its stock) */
    int n_actions;
    holding_action actions[HOLDING_PROTO_MAX_ACTIONS];
} holding_command;

typedef struct {
    int type;
    int cost;
    int workers;
    int x;
    int y;
    int is_food;
} holding_menu_item;

typedef struct {
    int seq;
    int ok;
    char error[128];
    // the city at the end of the quarter
    int population, houses, buildings, ruins, treasury, mood, health, unemployed_pct, idle_workers, food_months;
    int prefects, doctors;
    int people[5];
    int year, month;
    // what happened this quarter
    int tax;                  /**< its tax rate after the quarter */
    int taxes;                /**< taxes collected this quarter */
    int tribute;              /**< denarii it sent home */
    int built_type;           /**< 0: nothing was built; else the last kind built */
    int built;                /**< buildings really placed this quarter (an older report: 0, see oldcity_plan_built) */
    int spent;
    int repaired;
    int festival;             /**< a festival was held */
    int complied;             /**< Caesar's request was met */
    int burned;               /**< buildings lost (new ruins and burning) */
    int peak_ruins;
    // the game's own messages this quarter, as the player would have read them
    int ev_fires, ev_collapses, ev_sickness, ev_riots, ev_god_wrath, ev_gods_unhappy, ev_caesar_request,
        ev_caesar_wrath, ev_prices, ev_debt, ev_food_short, ev_wages;
    // what the advisors and overlays show now
    int fire_risk, collapse_risk, no_doctor, favor, request_id, request_resource, request_amount, request_months,
        request_can_comply, angry_god, god_mood, god_bolts, festival_cost, wages, rome_wages;
    // the menu for next quarter
    int n_growth;
    holding_menu_item growth[HOLDING_PROTO_MAX_GROWTH];
    holding_menu_item prepare_fire;     /**< type 0: none */
    holding_menu_item prepare_health;
    holding_menu_item prepare_collapse;
    int ms;
    // the empire: where it sits on the empire map, and its goods
    int home_x, home_y;       /**< centre of its own city on the empire map (-1: none) */
    int best_good, best_good_loads; /**< the good its warehouses hold most of, in loads */
    int goods_resource, goods_sent; /**< the goods tribute taken this quarter */
    int good_stock;           /**< loads of the asked-for good left in its warehouses */
} holding_report;

int holding_proto_write_command(const holding_command *c, char *out, int size);
int holding_proto_parse_command(const char *line, holding_command *c);
int holding_proto_write_report(const holding_report *r, char *out, int size);
int holding_proto_parse_report(const char *line, holding_report *r);

/** A workshop makes nothing without raw material: true when its workshops outnumber what feeds them (one farm or
 * mine to a workshop), so the governor builds the farm or mine before another workshop. */
int holding_supply_short(int workshops, int producers);

/** Line assembly for a nonblocking pipe: feed bytes, take whole lines. Lines longer than the max are dropped. */
typedef struct {
    char buf[HOLDING_PROTO_MAX_LINE];
    int len;
    int overflow;
} holding_line_reader;

void holding_line_reader_reset(holding_line_reader *r);
void holding_line_reader_feed(holding_line_reader *r, const char *bytes, int n);
/** Copies the next whole line (without '\n') to out and returns 1, or returns 0 if none is complete. */
int holding_line_reader_next(holding_line_reader *r, char *out, int size);

#endif // FORK_HOLDING_PROTO_H
