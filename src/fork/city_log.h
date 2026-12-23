#ifndef FORK_CITY_LOG_H
#define FORK_CITY_LOG_H

// With FORK_CITY_LOG=1, appends one line a month to city.jsonl in the run's directory: workers, ages, homes, books, food,
// goods and buildings. The first call also writes model.json (the numbers the save plays with). Reads only, so play is the same.
void city_log_month(const char *dir, int month);

#endif // FORK_CITY_LOG_H
