#ifndef FORK_SELFTEST_H
#define FORK_SELFTEST_H

/**
 * @file
 * In-game save round trip self-test. Needs Caesar III assets, so it is not part of ctest.
 *
 * Run with FORK_SELFTEST=1 (optionally FORK_SELFTEST_SCENARIO=<name>, default "Valentia"):
 * starts the scenario, runs a few game months, saves, reloads and checks the META section.
 * If the Emperor AI is on (FORK_AI_PROVIDER=mock needs no key), it also checks that he wrote a
 * letter and that the chronicle and his state survive the round trip.
 */

/** Returns 1 if the FORK_SELFTEST environment variable asks for the self-test */
int fork_selftest_requested(void);

/**
 * Runs the self-test after game_init(). pump_window_events (may be 0) is called regularly so the
 * window keeps answering the desktop while the test runs and waits for the AI.
 * Returns 0 on success, non-zero on failure.
 */
int fork_selftest_run(void (*pump_window_events)(void));

#endif // FORK_SELFTEST_H
