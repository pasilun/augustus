#include "fork/holding_supply.h"

int holding_supply_short(int workshops, int producers)
{
    return workshops > (producers > 0 ? producers : 0);
}
