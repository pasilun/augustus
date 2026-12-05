#ifndef FORK_SPEND_METER_H
#define FORK_SPEND_METER_H

/**
 * @file
 * The spend meter: one line in the city view's bottom-left corner with the AI spend of the last
 * real-time hour against the budget, coloured by the budget governor's level. Shown whenever an
 * AI role has a provider; FORK_SPEND_METER=0 hides it.
 */

void fork_spend_meter_draw(void);
/** Once an hour at most: a message when the AI spending limit is reached */
void fork_spend_meter_month_end(void);

#endif // FORK_SPEND_METER_H
