#ifndef FORK_SCREENCHECK_H
#define FORK_SCREENCHECK_H

/**
 * @file
 * Rung 3 of the testing ladder (CLAUDE.md): a scripted tour of the fork's screens for screenshots.
 * Set FORK_SCREENCHECK to a saved game's file name. The game loads it, then each frame steps through:
 * the city view, a request from Caesar as the game words it, and the empire map. Each step saves a
 * screenshot (Augustus's own display screenshot) and the game quits when done. Run it headless with
 * tools/test/screencheck.sh, with FORK_AI_PROVIDER=mock.
 */

void fork_screencheck_on_frame(void);

/** FORK_ATTACKCHECK=<save>: clicks a group of attackers and sends it, takes a picture and quits (11.6z b) */
void fork_attackcheck_on_frame(void);

/** A picture of the city around the tile, without a message, in the current folder; takes a second as its name is the time */
void fork_attackcheck_picture(int grid_offset);

#endif // FORK_SCREENCHECK_H
