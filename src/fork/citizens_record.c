#include "fork/citizens.h"

#include "fork/citizens_rules.h"

void fork_citizen_write(buffer *buf, const fork_citizen *c)
{
    buffer_write_i32(buf, c->serial);
    buffer_write_i32(buf, c->active);
    buffer_write_i32(buf, c->kind);
    buffer_write_i32(buf, c->trait);
    buffer_write_i32(buf, c->female);
    buffer_write_raw(buf, c->name, FORK_CITIZEN_NAME_LENGTH);
    buffer_write_i32(buf, c->building_id);
    buffer_write_i32(buf, c->building_type);
    buffer_write_i32(buf, c->resource);
    buffer_write_i32(buf, c->god);
    buffer_write_i32(buf, c->mood);
    buffer_write_i32(buf, c->months_unhappy);
    buffer_write_i32(buf, c->purse);
    buffer_write_i32(buf, c->price_steps);
    buffer_write_i32(buf, c->last_petition_month);
    buffer_write_i32(buf, c->petition_grievance);
    buffer_write_i32(buf, c->last_strike_month);
    buffer_write_i32(buf, c->arrival_month);
    buffer_write_i32(buf, c->last_deed);
    buffer_write_i32(buf, c->last_deed_month);
    buffer_write_i32(buf, c->grievance);
}

int fork_citizen_read(buffer *buf, fork_citizen *c)
{
    c->serial = buffer_read_i32(buf);
    c->active = buffer_read_i32(buf);
    c->kind = buffer_read_i32(buf);
    c->trait = buffer_read_i32(buf);
    c->female = buffer_read_i32(buf);
    buffer_read_raw(buf, c->name, FORK_CITIZEN_NAME_LENGTH);
    c->name[FORK_CITIZEN_NAME_LENGTH - 1] = 0;
    c->building_id = buffer_read_i32(buf);
    c->building_type = buffer_read_i32(buf);
    c->resource = buffer_read_i32(buf);
    c->god = buffer_read_i32(buf);
    c->mood = buffer_read_i32(buf);
    c->months_unhappy = buffer_read_i32(buf);
    c->purse = buffer_read_i32(buf);
    c->price_steps = buffer_read_i32(buf);
    c->last_petition_month = buffer_read_i32(buf);
    c->petition_grievance = buffer_read_i32(buf);
    c->last_strike_month = buffer_read_i32(buf);
    c->arrival_month = buffer_read_i32(buf);
    c->last_deed = buffer_read_i32(buf);
    c->last_deed_month = buffer_read_i32(buf);
    c->grievance = buffer_read_i32(buf);
    int valid = c->kind >= 0 && c->kind < FORK_CITIZEN_NUM_KINDS && c->trait >= 0 && c->trait < FORK_TRAIT_NUM &&
        c->god >= 0 && c->mood >= 0 && c->mood <= 100 && c->grievance >= 0 && c->grievance < FORK_GRIEVANCE_NUM &&
        c->petition_grievance >= 0 && c->petition_grievance < FORK_GRIEVANCE_NUM &&
        c->price_steps >= -FORK_CITIZEN_PRICE_STEPS_MAX && c->price_steps <= FORK_CITIZEN_PRICE_STEPS_MAX;
    if (!valid) {
        c->active = 0;
    }
    return valid;
}

void fork_citizen_deed_write(buffer *buf, const fork_citizen_deed_entry *d)
{
    buffer_write_i32(buf, d->month);
    buffer_write_i32(buf, d->minor);
    buffer_write_raw(buf, d->text, FORK_CITIZEN_DEED_LENGTH);
}

void fork_citizen_deed_read(buffer *buf, fork_citizen_deed_entry *d)
{
    d->month = buffer_read_i32(buf);
    d->minor = buffer_read_i32(buf);
    buffer_read_raw(buf, d->text, FORK_CITIZEN_DEED_LENGTH);
    d->text[FORK_CITIZEN_DEED_LENGTH - 1] = 0;
}
