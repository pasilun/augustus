#include "fork/opponent_state.h"

#include "fork/features.h"
#include "fork/save_ext.h"

#include <string.h>

fork_opponent_state fork_opponent;
fork_opponent_city_state fork_opponent_city;
fork_opponent_trade_state fork_opponent_trade;
fork_player_trade_state fork_player_trade;
fork_trade_mark fork_trade_marked;
fork_opponent_spy_state fork_opponent_spy;
fork_opponent_mind_state fork_opponent_mind;

void fork_opponent_state_reset(void)
{
    memset(&fork_opponent, 0, sizeof(fork_opponent));
}

static size_t size(void)
{
    return 4 * 4 + fork_opponent.count * 8 * 4;
}

static void save(buffer *buf)
{
    buffer_write_i32(buf, fork_opponent.phase);
    buffer_write_i32(buf, fork_opponent.months_left);
    buffer_write_i32(buf, fork_opponent.leaving);
    buffer_write_i32(buf, fork_opponent.count);
    for (int i = 0; i < fork_opponent.count; i++) {
        const fork_opponent_legion *legion = &fork_opponent.legions[i];
        buffer_write_i32(buf, legion->his_formation_id);
        buffer_write_i32(buf, legion->formation_id);
        buffer_write_i32(buf, legion->kind);
        buffer_write_i32(buf, legion->trained);
        buffer_write_i32(buf, legion->morale);
        buffer_write_i32(buf, legion->sent);
        buffer_write_i32(buf, legion->men);
        buffer_write_i32(buf, legion->fled);
    }
}

static void load(buffer *buf, int version)
{
    (void) version; // only version 1 so far
    fork_opponent_state_reset();
    int phase = buffer_read_i32(buf);
    int months_left = buffer_read_i32(buf);
    int leaving = buffer_read_i32(buf);
    int count = buffer_read_i32(buf);
    if (phase < FORK_OPPONENT_NONE || phase > FORK_OPPONENT_RETURNED || count < 0 || count > FORK_OPPONENT_MAX_LEGIONS) {
        return;
    }
    fork_opponent.phase = phase;
    fork_opponent.months_left = months_left;
    fork_opponent.leaving = leaving;
    fork_opponent.count = count;
    for (int i = 0; i < count; i++) {
        fork_opponent_legion *legion = &fork_opponent.legions[i];
        legion->his_formation_id = buffer_read_i32(buf);
        legion->formation_id = buffer_read_i32(buf);
        legion->kind = buffer_read_i32(buf);
        legion->trained = buffer_read_i32(buf);
        legion->morale = buffer_read_i32(buf);
        legion->sent = buffer_read_i32(buf);
        legion->men = buffer_read_i32(buf);
        legion->fled = buffer_read_i32(buf);
    }
}

void fork_opponent_city_state_reset(void)
{
    memset(&fork_opponent_city, 0, sizeof(fork_opponent_city));
}

static size_t city_size(void)
{
    return 5 * 4 + FORK_OPPONENT_CITY_FILE;
}

static void city_save(buffer *buf)
{
    buffer_write_i32(buf, fork_opponent_city.city_id);
    buffer_write_i32(buf, fork_opponent_city.months);
    buffer_write_i32(buf, fork_opponent_city.attacked);
    buffer_write_raw(buf, fork_opponent_city.file, FORK_OPPONENT_CITY_FILE);
    buffer_write_i32(buf, fork_opponent_city.lived);
    buffer_write_i32(buf, fork_opponent_city.kept);
}

static void city_load(buffer *buf, int version)
{
    fork_opponent_city.city_id = buffer_read_i32(buf);
    fork_opponent_city.months = buffer_read_i32(buf);
    fork_opponent_city.attacked = buffer_read_i32(buf);
    buffer_read_raw(buf, fork_opponent_city.file, FORK_OPPONENT_CITY_FILE);
    fork_opponent_city.file[FORK_OPPONENT_CITY_FILE - 1] = 0;
    fork_opponent_city.lived = version >= 2 ? buffer_read_i32(buf) : 0;
    fork_opponent_city.kept = version >= 3 ? buffer_read_i32(buf) : 0;
    if (strchr(fork_opponent_city.file, '/')) { // only a file of the visit folder
        fork_opponent_city_state_reset();
    }
}

static void trade_reset(void)
{
    memset(&fork_opponent_trade, 0, sizeof(fork_opponent_trade));
}

static size_t trade_size(void)
{
    return (7 + 2 * FORK_OPPONENT_TRADE_HITS) * 4;
}

static void write_move(buffer *buf, const fork_opponent_trade_state *move)
{
    buffer_write_i32(buf, move->clock);
    buffer_write_i32(buf, move->tried);
    buffer_write_i32(buf, move->kind);
    buffer_write_i32(buf, move->route_id);
    buffer_write_i32(buf, move->resource);
    buffer_write_i32(buf, move->notice);
    buffer_write_i32(buf, move->months_left);
    for (int i = 0; i < FORK_OPPONENT_TRADE_HITS; i++) {
        buffer_write_i32(buf, move->hits[i].route_id);
        buffer_write_i32(buf, move->hits[i].month);
    }
}

// @return 0 if it can't be one
static int read_move(buffer *buf, fork_opponent_trade_state *move)
{
    move->clock = buffer_read_i32(buf);
    move->tried = buffer_read_i32(buf);
    move->kind = buffer_read_i32(buf);
    move->route_id = buffer_read_i32(buf);
    move->resource = buffer_read_i32(buf);
    move->notice = buffer_read_i32(buf);
    move->months_left = buffer_read_i32(buf);
    for (int i = 0; i < FORK_OPPONENT_TRADE_HITS; i++) {
        move->hits[i].route_id = buffer_read_i32(buf);
        move->hits[i].month = buffer_read_i32(buf);
    }
    return move->kind >= FORK_OPPONENT_TRADE_NONE && move->kind <= FORK_OPPONENT_TRADE_BLOCKADE &&
        move->notice >= 0 && move->months_left >= 0;
}

static void trade_save(buffer *buf)
{
    write_move(buf, &fork_opponent_trade);
}

static void trade_load(buffer *buf, int version)
{
    (void) version; // only version 1 so far
    if (!read_move(buf, &fork_opponent_trade)) {
        trade_reset();
    }
}

static void player_trade_reset(void)
{
    memset(&fork_player_trade, 0, sizeof(fork_player_trade));
}

static size_t player_trade_size(void)
{
    return trade_size() + 4 + 2 * FORK_TRADE_NAME;
}

static void player_trade_save(buffer *buf)
{
    write_move(buf, &fork_player_trade.move);
    buffer_write_i32(buf, fork_player_trade.applied);
    buffer_write_raw(buf, fork_player_trade.city, FORK_TRADE_NAME);
    buffer_write_raw(buf, fork_player_trade.good, FORK_TRADE_NAME);
}

static void player_trade_load(buffer *buf, int version)
{
    (void) version; // only version 1 so far
    int ok = read_move(buf, &fork_player_trade.move);
    fork_player_trade.applied = buffer_read_i32(buf);
    buffer_read_raw(buf, fork_player_trade.city, FORK_TRADE_NAME);
    buffer_read_raw(buf, fork_player_trade.good, FORK_TRADE_NAME);
    fork_player_trade.city[FORK_TRADE_NAME - 1] = fork_player_trade.good[FORK_TRADE_NAME - 1] = 0;
    if (!ok) {
        player_trade_reset();
    }
}

static void mark_reset(void)
{
    memset(&fork_trade_marked, 0, sizeof(fork_trade_marked));
}

static size_t mark_size(void)
{
    return 3 * 4;
}

static void mark_save(buffer *buf)
{
    buffer_write_i32(buf, fork_trade_marked.kind);
    buffer_write_i32(buf, fork_trade_marked.route_id);
    buffer_write_i32(buf, fork_trade_marked.resource);
}

static void mark_load(buffer *buf, int version)
{
    (void) version; // only version 1 so far
    fork_trade_marked.kind = buffer_read_i32(buf);
    fork_trade_marked.route_id = buffer_read_i32(buf);
    fork_trade_marked.resource = buffer_read_i32(buf);
}

void fork_trade_begin(fork_opponent_trade_state *move, int kind, int route_id, int resource)
{
    move->kind = kind;
    move->route_id = route_id;
    move->resource = resource;
    move->notice = FORK_OPPONENT_TRADE_NOTICE_MONTHS;
    move->months_left = kind == FORK_OPPONENT_TRADE_SQUEEZE ? FORK_OPPONENT_TRADE_SQUEEZE_MONTHS :
        FORK_OPPONENT_TRADE_BLOCKADE_MONTHS;
    for (int i = FORK_OPPONENT_TRADE_HITS - 1; i > 0; i--) {
        move->hits[i] = move->hits[i - 1];
    }
    move->hits[0].route_id = route_id;
    move->hits[0].month = move->clock;
}

int fork_trade_month(fork_opponent_trade_state *move)
{
    move->clock++;
    if (!move->kind) {
        return 0;
    }
    if (move->notice > 0) {
        move->notice--;
        return 0;
    }
    return --move->months_left <= 0;
}

int fork_trade_price_factor(const fork_opponent_trade_state *move)
{
    int factor = 1;
    for (int i = 0; i < FORK_OPPONENT_TRADE_HITS; i++) {
        if (move->hits[i].route_id && move->clock - move->hits[i].month < FORK_OPPONENT_TRADE_MEMORY_MONTHS) {
            factor *= 2;
        }
    }
    return factor;
}

void fork_opponent_trade_begin(int kind, int route_id, int resource)
{
    fork_trade_begin(&fork_opponent_trade, kind, route_id, resource);
}

int fork_opponent_trade_month(void)
{
    return fork_trade_month(&fork_opponent_trade);
}

int fork_opponent_trade_price_factor(void)
{
    return fork_trade_price_factor(&fork_opponent_trade);
}

int fork_player_trade_holds(void)
{
    return fork_player_trade.move.kind && !fork_player_trade.move.notice;
}

int fork_player_trade_month(void)
{
    if (fork_player_trade_holds() && fork_player_trade.applied != 1) { // his city could not be opened yet
        fork_player_trade.move.clock++;
        return 0;
    }
    return fork_trade_month(&fork_player_trade.move);
}

static int withheld(int kind, int route, int marked_resource, int route_id, int resource, int limit)
{
    if (!kind || route != route_id || limit <= 0) {
        return limit;
    }
    if (kind == FORK_OPPONENT_TRADE_BLOCKADE) {
        return 0;
    }
    return marked_resource == resource ? limit / 2 : limit;
}

int fork_opponent_trade_limit(int route_id, int resource, int limit)
{
    if (fork_features.opponent && !fork_opponent_trade.notice) {
        limit = withheld(fork_opponent_trade.kind, fork_opponent_trade.route_id, fork_opponent_trade.resource, route_id,
            resource, limit);
    }
    // his own city is also played with the setting off, by tools/agent/opponent.py
    return withheld(fork_trade_marked.kind, fork_trade_marked.route_id, fork_trade_marked.resource, route_id, resource, limit);
}

int fork_opponent_spy_caught(int random)
{
    return (random & 3) == 0;
}

static void spy_reset(void)
{
    memset(&fork_opponent_spy, 0, sizeof(fork_opponent_spy));
}

static size_t spy_size(void)
{
    return 5 * 4;
}

static void spy_save(buffer *buf)
{
    buffer_write_i32(buf, fork_opponent_spy.away);
    buffer_write_i32(buf, fork_opponent_spy.months_left);
    buffer_write_i32(buf, fork_opponent_spy.caught);
    buffer_write_i32(buf, fork_opponent_spy.caught_year);
    buffer_write_i32(buf, fork_opponent_spy.caught_month);
}

static void spy_load(buffer *buf, int version)
{
    (void) version; // only version 1 so far
    fork_opponent_spy.away = buffer_read_i32(buf);
    fork_opponent_spy.months_left = buffer_read_i32(buf);
    fork_opponent_spy.caught = buffer_read_i32(buf);
    fork_opponent_spy.caught_year = buffer_read_i32(buf);
    fork_opponent_spy.caught_month = buffer_read_i32(buf);
    if (fork_opponent_spy.months_left < 0 || fork_opponent_spy.months_left > FORK_OPPONENT_SPY_MONTHS) {
        spy_reset();
    }
}

void fork_opponent_event_add(int kind, int a, int b, int c, int d)
{
    if (!fork_features.opponent || !*fork_opponent_city.file) {
        return;
    }
    int count = fork_opponent_mind.n.event_count;
    if (count == FORK_OPPONENT_EVENTS) {
        count--;
        memmove(fork_opponent_mind.n.events, fork_opponent_mind.n.events + 1, count * sizeof(fork_opponent_event));
    }
    fork_opponent_mind.n.events[count] = (fork_opponent_event) { ++fork_opponent_mind.n.last_event, kind, { a, b, c, d } };
    fork_opponent_mind.n.event_count = count + 1;
}

static void mind_reset(void)
{
    memset(&fork_opponent_mind, 0, sizeof(fork_opponent_mind));
}

static size_t mind_size(void)
{
    return sizeof(fork_opponent_mind.n) / sizeof(int) * 4 + sizeof(fork_opponent_mind.answer) + sizeof(fork_opponent_mind.report);
}

static void mind_save(buffer *buf)
{
    const int *numbers = (const int *) &fork_opponent_mind.n;
    for (size_t i = 0; i < sizeof(fork_opponent_mind.n) / sizeof(int); i++) {
        buffer_write_i32(buf, numbers[i]);
    }
    buffer_write_raw(buf, fork_opponent_mind.answer, sizeof(fork_opponent_mind.answer));
    buffer_write_raw(buf, fork_opponent_mind.report, sizeof(fork_opponent_mind.report));
}

static void mind_load(buffer *buf, int version)
{
    (void) version; // only version 1 so far
    int *numbers = (int *) &fork_opponent_mind.n;
    for (size_t i = 0; i < sizeof(fork_opponent_mind.n) / sizeof(int); i++) {
        numbers[i] = buffer_read_i32(buf);
    }
    buffer_read_raw(buf, fork_opponent_mind.answer, sizeof(fork_opponent_mind.answer));
    buffer_read_raw(buf, fork_opponent_mind.report, sizeof(fork_opponent_mind.report));
    fork_opponent_mind.answer[sizeof(fork_opponent_mind.answer) - 1] = 0;
    fork_opponent_mind.report[sizeof(fork_opponent_mind.report) - 1] = 0;
    if (fork_opponent_mind.n.event_count < 0 || fork_opponent_mind.n.event_count > FORK_OPPONENT_EVENTS ||
        fork_opponent_mind.n.legion_count < 0 || fork_opponent_mind.n.legion_count > FORK_OPPONENT_MAX_LEGIONS) {
        mind_reset();
    }
}

void fork_opponent_state_register(void)
{
    static const fork_save_section section = {
        { 'O', 'P', 'P', 'O' }, 1, size, save, load, fork_opponent_state_reset
    };
    fork_opponent_state_reset();
    fork_save_ext_register(&section);
    static const fork_save_section city_section = {
        { 'O', 'P', 'P', 'C' }, 3, city_size, city_save, city_load, fork_opponent_city_state_reset
    };
    fork_opponent_city_state_reset();
    fork_save_ext_register(&city_section);
    static const fork_save_section trade_section = {
        { 'O', 'P', 'T', 'R' }, 1, trade_size, trade_save, trade_load, trade_reset
    };
    trade_reset();
    fork_save_ext_register(&trade_section);
    static const fork_save_section player_trade_section = {
        { 'P', 'L', 'T', 'R' }, 1, player_trade_size, player_trade_save, player_trade_load, player_trade_reset
    };
    player_trade_reset();
    fork_save_ext_register(&player_trade_section);
    static const fork_save_section mark_section = {
        { 'O', 'P', 'B', 'R' }, 1, mark_size, mark_save, mark_load, mark_reset
    };
    mark_reset();
    fork_save_ext_register(&mark_section);
    static const fork_save_section spy_section = {
        { 'O', 'P', 'S', 'P' }, 1, spy_size, spy_save, spy_load, spy_reset
    };
    spy_reset();
    fork_save_ext_register(&spy_section);
    static const fork_save_section mind_section = {
        { 'O', 'P', 'M', 'D' }, 1, mind_size, mind_save, mind_load, mind_reset
    };
    mind_reset();
    fork_save_ext_register(&mind_section);
}

int fork_opponent_state_month(void)
{
    int phase = fork_opponent.phase;
    if (phase == FORK_OPPONENT_NONE || phase == FORK_OPPONENT_RETURNED || --fork_opponent.months_left > 0) {
        return 0;
    }
    fork_opponent.months_left = 0;
    if (phase == FORK_OPPONENT_HOMEWARD) {
        fork_opponent.phase = FORK_OPPONENT_RETURNED;
    }
    return phase;
}

int fork_opponent_state_beaten(void)
{
    int sent = 0, standing = 0;
    for (int i = 0; i < fork_opponent.count; i++) {
        sent += fork_opponent.legions[i].sent;
        standing += fork_opponent.legions[i].men;
    }
    return standing * 3 <= sent;
}
