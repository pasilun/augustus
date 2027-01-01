# Handover, 1 January 2027: the battle experience

Written on the Mac for a session on Linux. Paste the prompt below, or say "read tools/play/HANDOVER.md and go on".

## Prompt

We go on with my fork of Caesar III/Augustus, branch `empire-step2`. I play against an opponent led by Claude. Write to me in short, plain English.

**Rules**
- Don't commit or push without my yes. Never commit saves, keys or game files: this repository is public. `pasilun/c3-data` stays private.
- Don't run the self-test or the benches. The unit tests and the scripts below are fine.
- One test game at a time. A check should take about a minute.
- The folder with my Caesar III files is only read. While I play, leave the game and its files alone.
- When I say I'm done playing: ask what I saw, read game.log, battles.log and program.log in the game's folder, tell me in at most 10 lines what is confirmed and what is a guess, then ask whether to commit.

**What I want** (my words): "I want it to feel like opponent really has smth to defend and acts rapidly based on where I advance and with which troops. First this should work on a plain field, then a city, then a fortified city." Also: he must defend outside his city, not stand in it.

**The plan we agreed on**
- A general (Sonnet) makes the plan: what to protect, who stands where, who is held back, what to do if. Officers (code) carry it out at once and look at my troops every day. Big surprises wake the general early: I split up, change direction, send horsemen round.
- Step 1, plain field: he defends a camp with a front line, archers behind and a reserve. Step 2, city: real places, a second line, a last stand at the forum. Step 3, fortified city: walls, gates, towers; first on a prepared city, later his governor must learn to build them.
- How he should answer on the field:

| I do this | He does this |
|---|---|
| Send horsemen at his archers | Foot soldiers step in front of them |
| Go round one side | His reserve blocks me, the rest hold |
| Split my army | He attacks the smaller part with everything |
| Shoot from far away | He closes up, and horsemen go for my archers |
| Pull back | He follows a short way, then returns |

- Each step is judged by: right reactions (free), better than today's captain (free), does Sonnet add anything (about $0.25 a battle), and then I play. Marks for step 1: right answer in 9 of 10, moves within a day, chases at most about 8 tiles, holds the camp more often than today's captain. Keep a few attacks aside that are only used at the end, and test fewer, equal and more soldiers.

**Where it stands: the five attacks are built and today's captain has his score.** Equal armies: right answer 14/20, moved within a day 1/20, camp held 17/20. Half as many defenders: 7/10, 0/10, 1/10. What goes wrong:
- He takes the roomiest ground, which is beside the way to the camp. I can walk past him into it.
- He sends one group at a time at my archers; each is beaten alone while the rest watch.
- He never attacks a small group that stands alone, and he notices men going round him only when they are in the camp.
- Some "right" answers are luck: he passes "pulling back" because he never moves.

**Next:** build the officers for the plain field (FORK.md "11.6z r7"; `src/fork/defence.c`, `react.c`, `battlebench.c`), beat those figures, then let Sonnet be the general. I have not yet said yes to building the officers: ask me first, in one line.

**Waiting for my answer**
- The fort button of the military advisor sends a legion that is already at its fort back to its last position. Change it?
- Later, not now: he can give up when his chances are too low, and offer money or trade rights; if I win there should be other ends than ruin, for example he joins me. Agree the outcomes with me before building.
- From my play: he is hard to find on the empire map; the panel should say to call legions back to their fort before sending them; nobody governs my city while I fight; legions once ran into my city when I clicked around the military advisor (not explained).

## Setting up on Linux

None of this has been run on Linux yet; it was all built and tried on the Mac.

1. `git fetch && git checkout empire-step2 && git pull`
2. `cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DFORK_BUILD_TESTS=ON && cmake --build build -j 3 --target augustus fork_tests && build/fork_tests` (833 checks, 0 failures on the Mac)
3. The Caesar III files: `C3_DATA=/path/to/folder`, or in `~/c3game` or `~/caesar3`. They are in the private `c3-data`: join and unzip `c3data.zip.part-aa` and `part-ab`. Three saves, from that folder or from `play/` in `c3-data`:
   - `Mediolanum 09-12-26 18-22.svx` (the field), or `battlefield.svx` as `~/.local/share/c3-gov/battlefield.svx`
   - `Mediolanum 11-12-26 11-23.svx` and `Valentia 20-12-26 13-34.svx`, or `opponent/mediolanum.svx` and `opponent/valentia.svx`, copied into `~/.local/share/c3-gov/opponent-start/`
4. The `claude` program signed in, for everything led by a model.

**My running game** is in the private `pasilun/c3-data`, as it was on the Mac on 1 January at 20:40: `mac/2027-01-01/`, with a README that says how to go on with it on Linux (not tried). Pictures of the test battles are there too.

## The tests

| What | Command | Time and cost |
|---|---|---|
| The five attacks, ten battles | `tools/play/drill.py OUT --ends 0` | 75 s, free |
| All twenty | `tools/play/drill.py OUT` | 2.5 min, free |
| Half as many defenders | `tools/play/drill.py OUT --ends 0 --men 8` | 75 s, free |
| Two models on a field | `tools/play/field_duel.py sonnet haiku OUT` | 1.5 to 3 min, about $0.25 |
| His city, captain | `tools/play/citytest/build.sh`, then `run.sh OUT` | 75 s, free |
| His city, Sonnet | `REAL=1 tools/play/citytest/run.sh OUT` | 3 min, $0.20 to 0.50 |
| Play | `tools/play/opponent.sh again` | |

Results so far: `tools/play/results/2027-01-01/`. The test levels in plain words: https://claude.ai/artifact/2DzPJLcdkNZFfeGxBKzRFk (doesn't mention the five attacks yet).
