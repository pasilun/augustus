# Caesar III Empire Fork

A fork of Augustus (Caesar III, C/SDL2) where an LLM learns to govern a city (tools, plays, a playbook). The empire layer and AI characters
(Emperor, rivals, old cities, Empire mode) are cut. Fun for Patrik first, then open source. Default branch
`empire`.

- Design Pitch: https://claude.ai/artifact/NkKcrHETXMZMCUgsvhn5KR
- Implementation Plan (milestones, specs, Status): https://claude.ai/artifact/Kyoz83SFHw6Wn98UQwL6t8
- Playtest Log: https://claude.ai/artifact/E7KbFXPHp1RFQ5VZ98S7v2
- Developer notes (modules, hooks, save format, verified): FORK.md

## Studio rules

We work as a small studio. Patrik is the creative director, the only real playtester and has the
final say. Five roles live in `.claude/agents/`: game-designer, producer, tech-lead, writer and qa.
They are consulted at the gates below, not on every task, because each consult costs tokens.

### Pace: big slices, cheap to cut (Patrik, 4 December)

Patrik has few evenings to play, so each session should test something big. He accepts that some work
will be cut. So:

- **Build a whole playable slice between sessions** (a milestone or two), not one feature at a time.
  No small polish rounds between sessions.
- **Every big feature has an on/off setting** (`features.json` in the config directory), so a disliked feature is
  switched off and play goes on. Old saves always load, so a cut never breaks a city.
- **Cut fast:** after a session Patrik says keep, tune or cut, and cut code goes the same week.

| When | Consult |
| --- | --- |
| Slice kickoff (the brief) | game-designer, producer, tech-lead, once |
| The slice is built | qa runs the tests; tech-lead reviews anything touching upstream, saves, the AI worker or providers; writer reviews the slice's prompts and menus once |
| After Patrik plays | qa writes the Playtest Log entry from the play log; game-designer and producer propose keep, tune or cut; Patrik decides |

### Slice brief

One page, written before building, added to the plan:

1. **Fun hypothesis:** the one thing this slice tests, e.g. "rivals feel like players".
2. **What the player decides** that they couldn't before.
3. **In and out:** what is built, and what is explicitly not.
4. **How we'll know:** what Patrik should see in play, and the tests that must pass.
5. **Risks** and the smallest prototype that would retire them.

### Keep / tune / cut

Every play note gets a decision. Cuts are recorded in the plan and the Playtest Log, and their code is
removed. Nobody overrules Patrik; roles flag disagreement and let him decide.

## Testing ladder

Test at the cheapest rung that can catch the problem, and climb only when the change needs it. Every
report says which rungs ran and which did not.

| Rung | What | Catches | Cost | When |
| --- | --- | --- | --- | --- |
| 1. Unit tests | `fork_tests` in `build/` and `build-asan/` (ASan, UBSan) | Rules, parsing, save sections, caps | Seconds | Every change |
| 2. Self-test | `tools/test/selftest.sh [save]`: the real game, headless, mock AI, on a grown save | Hooks into the game, game state, save round trips, citizens and walkers | About 2 minutes | Any change to hooks, save sections, AI flow or code that reads game state; before every push to `empire`. Use `--quick` (seconds). Almost never run the full test (Patrik, 14 December): only when Patrik asks or before a push to `empire` |
| 3. Screen check | `tools/test/screencheck.sh [save] [WxH]`: a scripted tour (city, Citizens panel, Follow, a request pop-up, the empire map), screenshots read by Claude | Layout, overlaps, text that doesn't fit, windows that don't open | Minutes | Any change to something drawn: windows, buttons, panels, messages |
| 4. Live AI check | A handful of real calls through the OpenRouter tools in chat (not the game, which can't reach OpenRouter from the cloud) | Prompt quality, legal-menu wording, model picks and costs | Cents | Any prompt, persona, menu or model change; then the writer agent reviews the outputs |
| 5. Play | Patrik plays on his Mac with his key | Fun, feel, pacing, real letters in context | An evening | End of each milestone, and when rungs 1-4 can't answer "is it better?" |

Rung 2 and 3 need the Caesar III files. On Patrik's Mac they are installed. In a cloud session they come
from the private repo `pasilun/c3-data` (two zip parts with the game data and grown saves): attach it,
join and unzip into `/home/claude/c3game` (see `tools/test/selftest.sh`). They are Patrik's own copy:
never commit them to this repo, never copy them anywhere public, never make that repo public.

Not worth the full game: pure rule changes covered by unit tests, docs, prompts (use rung 4), and
anything the self-test can't observe. The full game can't judge fun or real AI output; only rungs 4
and 5 can.

## Working rules

- **Fit as if the original team built it** (Patrik, 5 December; the pitch's fifth pillar): everything new looks,
  reads and behaves like Caesar III. News comes as dated letters in the message list; things are looked up on the
  advisor screens and the empire map; answers use the game's own controls. No modern cards, panels or widgets
  drawn over the city, nothing reporting on a timer. AI characters see what a player in their place would see
  and act with the player's tools; the game invents no events for them. The game designer and writer check
  every slice against this.

- New code in `src/fork/` and `src/ai/`; one-line hooks into upstream files, listed in FORK.md.
- Fork save data in versioned trailer sections; keep loaders for old versions.
- The AI picks from a legal menu the game builds; the game decides every effect.
- macOS and Linux only. Never commit keys. AI spend under $5 per real-time hour.
- Unit tests in `test/fork/` under ASan and UBSan; `FORK_SELFTEST` for anything needing the game.
- Keep answers to Patrik concise. Update the plan and FORK.md with findings, and say plainly what is
  verified and what is not.

## Working efficiently (Patrik, 5 December)

Most tokens go to context re-read on every step, not to writing code: each tool call re-reads the instructions
and the whole conversation so far. So cost grows with the number of steps and the length of the session.

- **One session per slice.** Start a new session at a slice boundary instead of compacting; FORK.md, the plan
  and the "Next session" note below carry what matters. Update them before ending a session.
- **Fewer, bigger steps.** Batch related edits in one script and related checks in one command. Don't re-read
  a file you just edited, and read only the lines you need (grep first, then a narrow range).
- **Short tool output.** Pipe builds and tests through `tail`/`grep` for errors and the summary line; tools
  print one line per result (like `FORK_SIMULATE`'s monthly JSON), never whole logs.
- **Measure in code, not in chat.** Experiments become an env switch plus a short JSON summary, not many
  manual runs.
- **Consult the team only at the gates** in the table above, with a pointer to the files rather than pasted
  context, and ask for answers under ~400 words.
- **Docs:** edit the plan by inserting a section after a known block id; don't read the whole doc.
- **Replies to Patrik:** short; results and the one decision he needs to make.

## Next session

The work: an autopilot without a model (`tools/agent/autopilot.py`) that grows and runs a city like a player. The win criteria are only a
scorecard. No other game development until this works (Patrik). Older notes: `tools/agent/HISTORY.md` (don't read it by default).

**Now (23 December, evening):** stage 1 of `tools/agent/PLAN.md`. Kept: buildings only if the city can staff them, the way in stays open, what fell is put back (FORK.md "11.4" to "11.4c"); no
city was lost in the last 45 judged games. The health drill still costs 10 to 17% of the people (mark: under 10%). Learning (Patrik's direction, instead of
detail fixes) was tried twice and found nothing: single choices looked at a year ahead ("11.5a"), and a search over governing settings in whole games ("11.6b": more quality only with
more debt). The planner then played Valentia by hand: quality 90 against 47, with one self-made
collapse on the way (`tools/agent/PLAYBOOK.md`, FORK.md "11.6r b to e"). What comes next waits for Patrik; no new detail fixes.

**Now (25 December, evening): the combat session is running**, for the opponent with a real city. Plan: `tools/agent/PLAN.md` 11.6z "(p) COMBAT SESSION"; how players fight and what pays: `tools/agent/COMBAT.md`;
what was built: FORK.md "11.6z p1" to "p8".

- *Built (4c2a37ab7):* the invader has the same controls as at home, in battle 2 and in the opponent's city; what still differs: the table in FORK.md "11.6z p8". Not yet tried by Patrik.
- *Built (d50d7e0dd):* the defence that reacts (p9) and a model that leads red against the player (p10), `tools/play/battle.sh 2 llm`. Figures and what isn't checked (conquest, raids, Valentia with the setting off): PLAN.md, the notes of 26 December.
- *Now:* Patrik plays `battle.sh 2 llm`; his orders and the model's thoughts are logged in `~/.local/share/c3-gov/battles-played/`. How he wants to work: tasks of at most 5 minutes, tests of about a minute, always pictures when a test ends.
- *In force:* no rule of battle changes until the flat field tests are read and Patrik has chosen; small tests, never the full table without his word; a governor knows of absent troops only from a spy who got through. An LLM may lead a battle (Patrik, 26 December).

**Now (28 December, morning): the layers.** Steward (code), governor (model), captain. Read `tools/agent/LAYERS.md`, then only the end of the Log in `tools/agent/LAYERS-PLAN.md` ("Where the night ended"): the steward is rebuilt, the governor on Haiku misses his marks, and Patrik decides what comes next.

**Now (1 January, evening): the battle experience.** Read `tools/play/HANDOVER.md` first, then only FORK.md "11.6z r". It overrules the older notes above where they differ.

**The plan from here is three stages** (Patrik, 23 December): it doesn't lose a city, it plays a whole game from an empty map, it governs with a model. Stage 1 is open: PLAN.md "Stage 1",
first unticked item.

**A planner session runs this work** (Patrik, 22 December): read `tools/agent/PLANNER.md`. It hands out tasks to the `worker` agent (Opus, Haiku for simple parts), at most two at a time, and goes on by itself
until the end of a step. If you are the worker, read `.claude/agents/worker.md` instead.

**Before each item, read "Guards against digging too deep" in PLAN.md.** In short: no item without a scoreboard number behind it, count the size before
fixing, all five cities decide, two items in a row that don't help means stop, report the whole before the details.

**How to work here, to keep it fast and cheap (Patrik, 22 December):**

- **One task a worker, at most 5 minutes in all, then it reports to the planner** (PLAN.md, working rule 5). Code tasks use short trials; a fix whose trial helped is judged on the cities it changes (guard 3).
- At most two workers at a time, one of them in the shared working copy (PLANNER.md); they start no agents of their own. No team consults for this step.
- Start with PLAN.md down to the open step (short). Read only the FORK.md section an item names. Never read FORK.md or PLAN-v5.md whole.
- One test command, `tools/agent/bench.py`: `unit` after every edit, `quick --cities ONE --years 2` as a trial, guard 3 in PLAN.md to decide
  whether an item is kept, `full --runs 3` (four saves, 12 games, 33 s) at the end of a step. Don't read run logs whole; `benchsum.py DIR` sums a run up.
- First time on a machine: `tools/agent/setup.sh`, then `bench.py quick --baseline`. After a change to C code, build with
  `cmake --build build -j --target augustus 2>&1 | grep -E 'error|Built'`.
- One item, one commit, pushed to `empire-step2` only.
- A change to how the autopilot and the game talk (`agent.c`, `loop.c3`) also needs a stress test: six games at once, 20,000 calls each.
