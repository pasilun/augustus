#ifndef FORK_AGENT_H
#define FORK_AGENT_H

/**
 * @file
 * The game as a tool server (FORK.md "M1: the tool server"). FORK_SIM_GOVERNANCE=agent FORK_AGENT_DIR=<dir>: the game
 * waits for <dir>/request.json, runs the tool, writes <dir>/response.txt, and never advances the city by itself.
 * run_month simulates one month (the same step the plays mode uses).
 */
int fork_agent_run(void (*run_month)(void));

#endif // FORK_AGENT_H
