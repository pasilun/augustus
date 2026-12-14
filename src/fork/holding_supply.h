#ifndef FORK_HOLDING_SUPPLY_H
#define FORK_HOLDING_SUPPLY_H

/** A workshop makes nothing without raw material: true when its workshops outnumber what feeds them (one farm or
 * mine to a workshop), so the builder puts up the farm or mine before another workshop. Pure, unit-tested. */
int holding_supply_short(int workshops, int producers);

#endif // FORK_HOLDING_SUPPLY_H
