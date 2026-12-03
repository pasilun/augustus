#ifndef AI_BUDGET_H
#define AI_BUDGET_H

#include <stddef.h>
#include <stdint.h>

/**
 * @file
 * Budget governor: tracks AI spend over a rolling real-time hour and says how hard to throttle.
 *
 * At 70% of the hourly budget routine calls are spaced out, at 90% routine Emperor reviews move
 * to a cheaper model, and at 100% only default choices are made (no calls). Game thread only.
 */

typedef enum {
    AI_BUDGET_NORMAL = 0,
    AI_BUDGET_STRETCH = 1,
    AI_BUDGET_CHEAP = 2,
    AI_BUDGET_EXHAUSTED = 3
} ai_budget_level;

/** Clears all recorded spend and sets the budget in US dollars per hour */
void ai_budget_init(double usd_per_hour);

double ai_budget_per_hour(void);

/** Records the cost of one call made at now_ms (any monotonic millisecond clock) */
void ai_budget_record(uint64_t now_ms, double cost_usd);

/** Spend in the hour up to now_ms */
double ai_budget_spent(uint64_t now_ms);

ai_budget_level ai_budget_level_at(uint64_t now_ms);

/** How much to multiply routine call intervals by at a level: 1, 2, 2, or 0 for no calls */
int ai_budget_interval_multiplier(ai_budget_level level);

/**
 * The spend meter's line, e.g. "AI $0.42 of $5.00 this hour", with what the governor is doing
 * at that level appended: "slowing down", "cheaper models" or "paused until spend falls".
 */
void ai_budget_describe(double spent, double budget, ai_budget_level level, char *out, size_t size);

#endif // AI_BUDGET_H
