#include "fork/opponent_state.h"

#include "fork/features.h"
#include "fork/save_ext.h"

#include <string.h>

fork_opponent_state fork_opponent;
fork_opponent_city_state fork_opponent_city;
fork_opponent_trade_state fork_opponent_trade;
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

static void trade_save(buffer *buf)
{
    buffer_write_i32(buf, fork_opponent_trade.clock);
    buffer_write_i32(buf, fork_opponent_trade.tried);
    buffer_write_i32(buf, fork_opponent_trade.kind);
    buffer_write_i32(buf, fork_opponent_trade.route_id);
    buffer_write_i32(buf, fork_opponent_trade.resource);
    buffer_write_i32(buf, fork_opponent_trade.notice);
    buffer_write_i32(buf, fork_opponent_trade.months_left);
    for (int i = 0; i < FORK_OPPONENT_TRADE_HITS; i++) {
        buffer_write_i32(buf, fork_opponent_trade.hits[i].route_id);
        buffer_write_i32(buf, fork_opponent_trade.hits[i].month);
    }
}

static void trade_load(buffer *buf, int version)
{
    (void) version; // only version 1 so far
    fork_opponent_trade.clock = buffer_read_i32(buf);
    fork_opponent_trade.tried = buffer_read_i32(buf);
    fork_opponent_trade.kind = buffer_read_i32(buf);
    fork_opponent_trade.route_id = buffer_read_i32(buf);
    fork_opponent_trade.resource = buffer_read_i32(buf);
    fork_opponent_trade.notice = buffer_read_i32(buf);
    fork_opponent_trade.months_left = buffer_read_i32(buf);
    for (int i = 0; i < FORK_OPPONENT_TRADE_HITS; i++) {
        fork_opponent_trade.hits[i].route_id = buffer_read_i32(buf);
        fork_opponent_trade.hits[i].month = buffer_read_i32(buf);
    }
    if (fork_opponent_trade.kind < FORK_OPPONENT_TRADE_NONE || fork_opponent_trade.kind > FORK_OPPONENT_TRADE_BLOCKADE ||
        fork_opponent_trade.notice < 0 || fork_opponent_trade.months_left < 0) {
        trade_reset();
    }
}

void fork_opponent_trade_begin(int kind, int route_id, int resource)
{
    fork_opponent_trade.kind = kind;
    fork_opponent_trade.route_id = route_id;
    fork_opponent_trade.resource = resource;
    fork_opponent_trade.notice = FORK_OPPONENT_TRADE_NOTICE_MONTHS;
    fork_opponent_trade.months_left = kind == FORK_OPPONENT_TRADE_SQUEEZE ? FORK_OPPONENT_TRADE_SQUEEZE_MONTHS :
        FORK_OPPONENT_TRADE_BLOCKADE_MONTHS;
    for (int i = FORK_OPPONENT_TRADE_HITS - 1; i > 0; i--) {
        fork_opponent_trade.hits[i] = fork_opponent_trade.hits[i - 1];
    }
    fork_opponent_trade.hits[0].route_id = route_id;
    fork_opponent_trade.hits[0].month = fork_opponent_trade.clock;
}

int fork_opponent_trade_month(void)
{
    fork_opponent_trade.clock++;
    if (!fork_opponent_trade.kind) {
        return 0;
    }
    if (fork_opponent_trade.notice > 0) {
        fork_opponent_trade.notice--;
        return 0;
    }
    return --fork_opponent_trade.months_left <= 0;
}

int fork_opponent_trade_price_factor(void)
{
    int factor = 1;
    for (int i = 0; i < FORK_OPPONENT_TRADE_HITS; i++) {
        if (fork_opponent_trade.hits[i].route_id &&
            fork_opponent_trade.clock - fork_opponent_trade.hits[i].month < FORK_OPPONENT_TRADE_MEMORY_MONTHS) {
            factor *= 2;
        }
    }
    return factor;
}

int fork_opponent_trade_limit(int route_id, int resource, int limit)
{
    if (!fork_opponent_trade.kind || fork_opponent_trade.route_id != route_id || fork_opponent_trade.notice ||
        !fork_features.opponent || limit <= 0) {
        return limit;
    }
    if (fork_opponent_trade.kind == FORK_OPPONENT_TRADE_BLOCKADE) {
        return 0;
    }
    return fork_opponent_trade.resource == resource ? limit / 2 : limit;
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
