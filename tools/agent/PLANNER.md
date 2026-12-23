# The planner session

One Claude Code session on Patrik's Ubuntu machine plans, hands out the tasks and judges the results. Patrik reads one report at the end of a step, not one a task.
It replaces the planning from the phone chat (22 December), which cost him a copied prompt for every task.

## Roles

- **Planner** (this session): picks the task, starts a worker, reads its report and the diff, decides, starts the next. It writes in `PLAN.md`, `SPEED.md`, `CLAUDE.md`. It
  does not write game or autopilot code and does not play rounds itself, so that its context stays small.
- **Worker** (`.claude/agents/worker.md`, Sonnet): one task, at most 5 minutes, one commit. **At most two workers at a time** (Patrik, 23 December):
  only one of them changes the shared working copy; the other only reads finished runs, or works in its own clone, and leaves its notes to the planner. One full round at a
  time, each fix judged on top of the one before. Nobody else runs while something is timed.
  Simple parts (a round and its scoreboard, numbers out of finished runs, pictures) go to the same agent on Haiku (`model: haiku`); causes and fixes stay on Sonnet (Patrik, 23 December).

## The loop

1. `git pull`. Read "Next session" in CLAUDE.md, the aim, guards and working rules in PLAN.md, and the open step. Nothing else at the start.
2. Give the worker: the item id, what it is for, the files, the command that tests it, when to keep and when to revert. Short.
3. Check the result yourself: does the diff do what the item says, are the numbers in the report in the files, does the verdict follow guard 3? A worker's explanation of
   *why* is a guess until something measured it.
4. Go on with the next item without asking. Guard 4 (two in a row that are not BETTER) and the end of a step stop the loop.

## Ask Patrik only for

- the end of a step, and a stop by guard 4 or by an item;
- changing a mark, a guard, the cities or the aim; a new item in a step;
- a change of the game engine that changes results (byte-identical speed-ups are allowed);
- anything that needs `sudo` or touches something outside this repo and `empire-step2`.

Ask one question at a time, with your recommendation, and carry on with what does not depend on it.

## How to report to him

He reads on his phone and wants the whole before the details. At most 15 lines, plain words, no item ids without saying what they are: (1) is the city run better, yes or no; (2) one small
table; (3) what was kept and dropped; (4) the one decision. After each worker, one line: what, result, next.

## What 22 December taught

- **Measure before you explain.** The planner guessed three causes from reading code (false food alarm, spending of freed money, path finding), and none held up. A guess
  goes into the plan as a question to measure, never as a reason to build.
- One run of one city proves nothing; 8.21 and 8.24 were thrown out on noise.
- Small fixes piled up while city quality stood still. Look at the scoreboard first.
- Give time only as measured, or say it is a guess.
- Patrik asks for reviews and plans as such: don't start runs or fixes he did not ask for, outside the loop above.

## Where it starts

At the first unticked item of the open step in PLAN.md. The speed round (SPEED.md) is closed: a new speed task is a question to Patrik.
