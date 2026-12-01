#ifndef FORK_SELFTEST_H
#define FORK_SELFTEST_H

/**
 * @file
 * In-game save round trip self-test. Needs Caesar III assets, so it is not part of ctest.
 *
 * Run with FORK_SELFTEST=1 (optionally FORK_SELFTEST_SCENARIO=<name>, default "Valentia"):
 * starts the scenario, runs a few game months, saves, reloads and checks the META section.
 */

/** Returns 1 if the FORK_SELFTEST environment variable asks for the self-test */
int fork_selftest_requested(void);

/** Runs the self-test after game_init(). Returns 0 on success, non-zero on failure. */
int fork_selftest_run(void);

#endif // FORK_SELFTEST_H
