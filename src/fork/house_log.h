#ifndef FORK_HOUSE_LOG_H
#define FORK_HOUSE_LOG_H

// With FORK_HOUSE_LOG=1, appends the month's changed houses and a city line to houses.jsonl in the run's directory
void house_log_month(const char *dir, int month);

#endif // FORK_HOUSE_LOG_H
