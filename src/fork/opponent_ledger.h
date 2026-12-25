#ifndef FORK_OPPONENT_LEDGER_H
#define FORK_OPPONENT_LEDGER_H

/*
 * Every write of the opponent's city, one JSON line each in <his file>.ledger beside it (11.6z k6): the clock's month, the cause, his
 * treasury and the file's checksum (CRC-32) before and after. Written under his city's lock, by the game here and by
 * tools/agent/opponent.py for the months it plays; `opponent.py ledger FILE` adds it up. No game code here.
 */

/** Why his city is written next, for the one line that follows */
void fork_opponent_ledger_cause(const char *cause);

/** The checksum of a file, 0 if there is none */
unsigned int fork_opponent_ledger_checksum(const char *path);

/** The treasury as in <his file>.legions, 0 if there is none */
int fork_opponent_ledger_treasury(const char *city_path);

/** One line; from: the checksum before. The one after is read from the file */
void fork_opponent_ledger_add(const char *city_path, int month, int before, int after, unsigned int from);

/** @return 1 if the game's last line about anything but a copy has this cause; *paid is what left his treasury with it */
int fork_opponent_ledger_last(const char *city_path, const char *cause, int *paid);

#endif // FORK_OPPONENT_LEDGER_H
