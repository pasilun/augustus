#ifndef FORK_HOLDING_CHILD_H
#define FORK_HOLDING_CHILD_H

/*
 * Holdings v3: the background copy's side. Started by the game (holding_proc.c) with FORK_HOLDING_CHILD=1 and
 * FORK_SIMULATE=holding (so it logs to the background log, loads no pixels and runs no Emperor, citizens or
 * holdings inside). Reads commands on fd 3, writes reports on fd 4 (stdin/stdout when run by hand), one JSON
 * line each; exits on "quit" or when the game's end of the pipe closes.
 */
int fork_holding_child_requested(void);
int fork_holding_child_run(void (*pump_window_events)(void));
/** The game posted a city message (fork_on_city_message): counted for the governor's briefing */
void fork_holding_child_on_message(int type);

#endif // FORK_HOLDING_CHILD_H
