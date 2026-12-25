#ifndef FORK_BATTLEBENCH_H
#define FORK_BATTLEBENCH_H

/*
 * A battle on open ground between the city's legions and attackers, for tools/agent/battles.py (11.6z p1).
 * Test code: runs only from attackcheck.c with FORK_ATTACKCHECK_FIELD set. Prints one line and returns.
 *
 * field: "<start number> <script of the legions> <script of the attackers>".
 * A script is a string of letters, "-" for none; see battlebench.c.
 */
void fork_battlebench_run(const char *field);

#endif // FORK_BATTLEBENCH_H
