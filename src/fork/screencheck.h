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

/** A click where the tile is on the screen, through the city's own input functions; moves the camera. @return 0 if it isn't there */
int fork_attackcheck_click(int grid_offset, int right);

/** A press and release of the real mouse on whatever window is open */
void fork_attackcheck_press(int x, int y);

/** Prints the check, counts it if it failed. @return ok */
int fork_attackcheck_check(const char *what, int ok, int value);

/** controlcheck.c: every control of the player's groups abroad (11.6z p8). In his city, with FORK_ATTACKCHECK_CONQUEST=controls */
void fork_controlcheck_visit(const char *his_save);
/** On the field of a battle to play, with FORK_PLAYBATTLE_TRY=3. The groups are to stand in formation at the tile; a legion then takes their place */
void fork_controlcheck_field(const int *ids, int count, int tile, int legion);

/** foreigncheck.c: every control of the city by mouse and key; abroad nothing may happen (11.6z p17). FORK_PLAYBATTLE_TRY=5 */
void fork_foreigncheck(const char *where);

/** All legions at home with 16 trained men each */
void fork_attackcheck_fill_forts(void);

/** FORK_PLAYBATTLE=<1 to 5>, set by tools/play/battle.sh only: a battle that the player leads himself (11.6z p7) */
void fork_playbattle_on_frame(void);

#endif // FORK_SCREENCHECK_H
