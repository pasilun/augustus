#ifndef FORK_SCREENCHECK_H
#define FORK_SCREENCHECK_H

/**
 * @file
 * Rung 3 of the testing ladder (CLAUDE.md): a scripted tour of the fork's screens for screenshots.
 * Set FORK_SCREENCHECK to a saved game's file name. The game loads it, then each frame steps through:
 * the city view, the Citizens panel, following the most urgent citizen, a request from Caesar as
 * the game words it, the empire map, old cities and Empire mode. Each step saves a screenshot (Augustus's
 * own display screenshot) and the game quits when done. Run it headless with
 * tools/test/screencheck.sh, with FORK_AI_PROVIDER=mock.
 */

void fork_screencheck_on_frame(void);

#endif // FORK_SCREENCHECK_H
