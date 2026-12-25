#ifndef FORK_SIMULATE_H
#define FORK_SIMULATE_H

/** Experiment: an old city played at full speed with nobody governing (FORK_SIMULATE); see simulate.c */
int fork_simulate_requested(void);
int fork_simulate_run(void (*pump_window_events)(void));

/** Experiment: frame times of a normal game (FORK_FRAMELOG); called every frame */
void fork_framelog_on_frame(void);

/** A background copy: the player's files untouched, a fixed seed and its own clock. */
void fork_background_setup(void);
/** Plays one game month at full speed. */
void fork_background_tick(void);
void fork_background_run_month(void (*pump_window_events)(void));

#endif // FORK_SIMULATE_H
