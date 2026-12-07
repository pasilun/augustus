#ifndef FORK_HOLDING_ADVISORS_H
#define FORK_HOLDING_ADVISORS_H

#include <stddef.h>

/**
 * @file
 * Empire mode step 2 experiment: the advisors' reports as the player reads them, in the game's own words: the
 * chief advisor's summary, the labour advisor's table by sector, and the health, education, entertainment and
 * religion advisors' advice. The choice of each sentence follows src/window/advisor/ (copied, so no upstream
 * file changes). Appended to the governor's briefing.
 */
void holding_advisors_report(char *buf, size_t size);

/** One advisor's screen (chief, labour, health, education, entertainment, religion); 0 if not one of these. */
int holding_advisors_screen(const char *name, char *buf, size_t size);

#endif // FORK_HOLDING_ADVISORS_H
