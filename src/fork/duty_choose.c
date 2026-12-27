#include "fork/duty.h"

// The part with no game state, unit-tested

duty_code duty_choose(int is_market, int reaching, int staffed, int with_food, int granary_has_food)
{
    if (!reaching) {
        return DUTY_BUILD;
    }
    if (!staffed) {
        return DUTY_WORKERS;
    }
    if (!is_market || with_food) {
        return DUTY_OK;
    }
    return granary_has_food ? DUTY_STOCK : DUTY_GROW;
}

const char *duty_code_name(duty_code code)
{
    static const char *names[] = { "BUILD", "WORKERS", "STOCK", "GROW", "OK" };
    return names[code];
}
