#ifndef FORK_HOLDING_PROC_H
#define FORK_HOLDING_PROC_H

#include "fork/holding_proto.h"

/*
 * Holdings v3: the game's side of the background copy. Starts our own binary as a child (posix_spawn; never
 * fork, the AI worker and curl run threads), talks JSON lines on its fds 3 and 4, and is polled each frame,
 * never blocking. A child that dies or misses its deadline is killed and started again with the same command,
 * up to HOLDING_PROC_MAX_RESTARTS times; after that the holding freezes and the player is told.
 */

#define HOLDING_PROC_MAX_RESTARTS 3
#define HOLDING_PROC_DEADLINE_MS 60000

typedef enum {
    HOLDING_PROC_IDLE = 0,
    HOLDING_PROC_BUSY,
    HOLDING_PROC_FAILED
} holding_proc_state;

/** Sends a command (starting the child if needed). Returns 0 if busy, failed, or it could not start. */
int holding_proc_send(const holding_command *c);

/** Nonblocking: 1 and the report when the awaited answer arrived; 0 otherwise. Restarts a dead child. */
int holding_proc_poll(holding_report *r);

holding_proc_state holding_proc_status(void);
int holding_proc_restarts(void);
/** Restarts this session, for tests and the log */
int holding_proc_restarts_total(void);
/** Abandons a quarter in flight (stopping its child) and forgets failures: the next send starts over. */
void holding_proc_reset(void);
/** For tests: kills the child as if it crashed. */
void holding_proc_debug_kill(void);
void holding_proc_shutdown(void);

#endif // FORK_HOLDING_PROC_H
