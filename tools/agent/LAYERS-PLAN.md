# Plan: building and testing the four parts

27 December 2026, waits for Patrik's yes. Why each part exists, its job and its limits: `LAYERS.md`. This file says in which order we build, how we test, and when we stop.

**The aim:** a mighty opponent with a real city, who arrives after the campaign and pushes Patrik to play better. He governs by understanding the game, not by a long list of rules.

**The plan in four phases**

| Phase | Question it answers | Uses a model | Ends with |
| --- | --- | --- | --- |
| 1. Steward | Can code keep any city working and build what it is asked for? | no | eight stages of Valentia hold, asks are carried out |
| 2. Governor | Can one mind run city and war, and does Patrik change what he does? | Haiku | **Patrik plays** a short war |
| 3. Captain | Is a battle led by a model more fun in the real war? | Haiku | **Patrik plays** the same battle against both |
| 4. Whole game | Does it hold for years, in more than one city? | Haiku | **Patrik plays** a whole evening |

Phase 3 touches other files than phase 1 and 2, so it can move earlier if Patrik wants battles sooner.

## Rules for the work

- One task at most 5 minutes, one question per test, a test about a minute. Pictures when a test ends.
- Every step starts by measuring how it is today, and ends with **keep, tune or cut**.
- **Same games every time:** eight stages of Valentia, each from three starts (now, one month later, two months later). The spread between the starts is the noise. *Clearly worse* or *better* means more than that noise.
- One change at a time. Two changes in a row that don't help: stop, rethink, tell Patrik.
- Mistakes are mended in one of the general ways (finding a place, checking after a month, refusing honestly), never with a rule for one building or one spot.
- No cheating (`LAYERS.md`). No rule of battle changes until Patrik has read the field tests.
- Everything new has its own setting and can be switched off. Old saves load.
- Haiku first. Sonnet, Opus and the twelve-year game only with Patrik's yes. Stop at 80% of the five-hour limit.
- The game's own code changes only where a step says so; then unit tests, self-test `--quick`, and the stress test if the talk between game and program changed.

---

## Phase 1: the steward

### 1.1 The test bench
**Because** the tests lie in loose folders outside the repo, and one run each can't tell a gain from chance.
**Build:** one command that runs all eight stages from three starts and prints one table: people, quality, idle buildings, sold, result of the year, with a picture sheet on request. Stages 1 to 6 are read from `test/fork-saves`; 7 and 8 stay outside the repo.
Two new tests: *placing* (20 asks at each stage, then two months) and *honesty* (asks that can't be done).
**Done when:** the same run twice gives the same table, the noise is known for each stage, and today's steward has a figure in every test.

### 1.2 One way to find a place
**Because** workshops stand 80 tiles from their farms, and 13 to 21 buildings stand idle in the five-year Sonnet cities; most have no houses in reach or no road to the city.
**Build:** one function for all buildings. It asks: what does this building take in, whom does it serve, how long is the walk by road (stairs included)? The shortest total wins. The five hands and the monthly rules all use it; their own searches go.
**Test:** placing; three years alone at eight stages; the four Sonnet courses replayed.
**Marks:** 95% of what is built works; under 5 new idle buildings in five years; no stage clearly worse; more goods sold in total.

### 1.3 The check after a month
**Because** no way of choosing is right every time.
**Build:** each month he looks at what he built a month ago. Idle: mended once (road, workers, supply). Still idle the month after: pulled down and noted, so that he doesn't build it there again.
**Test:** as 1.2, plus ten buildings put in bad places on purpose.
**Marks:** all ten mended or gone within three months; no working building pulled down; under 5 idle in all at stages 1 to 7, stage 7's old ones included.

### 1.4 Rescue
**Because** the collapsed city sinks further in his hands (3,629 to 2,246 people, 67 to 223 idle buildings). That is the worst result we have.
**First:** find the cause. Known: most of the idle lack workers or storage on their roads. *Guess:* too many workplaces share too few people, so nothing gets enough.
**Build:** a general answer, probably: when people are too few, close what matters least, so that food, water and safety are fully staffed; open again as people return.
**Test:** stage 8, and stage 7 with a third of its people gone.
**Marks:** people and quality rise again within three years, no debt. The healthy stages unchanged.

### 1.5 Asks as results
**Because** the governor asks for sums ("2,000 for homes") and can't see what he gets.
**Build:** asks such as "homes for 500", "40 loads of oil a year", "a doctor for every house". The steward works out the chain, the workers, the places and the cost, and answers in one line: done, or what stopped him.
**Test:** placing with whole chains; honesty.
**Marks:** 8 of 10 possible asks reached within a year, or an honest reason given; every impossible ask refused with the right reason and nothing built.

### 1.6 Only keep, don't grow
**Because** he and the governor both decide about farms, workshops, houses and tax today, and undo each other.
**Build:** growing leaves the monthly rules. Then the other rules are switched off one at a time.
**Note on the test:** from here on "three years alone" only has to hold the city. Growth is judged with one fixed list of asks per stage, the same before and after.
**Marks:** alone, no stage loses quality; with the asks, no stage clearly worse than before; a rule nobody misses is removed. We expect clearly fewer than today's 30 or so.

### 1.7 Small cities and any map
**Because** a village stands still (1,240 to 1,269 people in three years; Patrik reached 2,432 in about the same time), and new towns only fit Valentia, where they were drawn by hand.
**Build:** a general town: finds open ground, lays roads and blocks, adds water, food and services by the way of 1.2.
**Test:** stages 1 to 3 with the fixed asks; a new town at stage 6; the same in Tarsus and Lugdunum.
**Marks:** the village reaches 2,000 people in three years; a new town of 1,000 people is full within a year on all three maps, with no idle buildings; no collapse.

**End of phase 1.** Report: eight cities before and after, in one picture and one table. Patrik says keep, tune or cut.

---

## Phase 2: the governor

### 2.1 One mind
**Because** city and war have a mind each today, and the one in the game doesn't know how to run a city.
**Build:** one page, one table, one notebook. In January he sets asks, tax and wages; each quarter, or when something happens, he makes one move or none. He may look at screens and pictures, and try a year on a copy of his own city first.
**Test:** two Haiku games of five years from stage 6, without war.
**Marks:** quality 75, under 10% without work, no loss in the last year, no collapse; at most 100,000 tokens a game.
**If Haiku misses:** first see what he misread and make the page clearer. Then ask Patrik about Sonnet, which reached the marks with trials.

### 2.2 Does he find faults?
**Test:** four games of two years with a planted fault (a dock without workers, a cut road, workshops far away, a tax far too high). He is told only that a figure is worse.
**Mark:** 3 of 4 found and mended.

### 2.3 Does Patrik change him?
**Test:** one saved moment, four answers each: a threat, a trade blockade, a warehouse raid, nothing. The year after each answer is played by code only.
**Marks:** a clear turn in at least 3 of 4 each time (soldiers after a threat, other goods or routes after a blockade, guards after a raid), at most 1 of 4 with nothing. The city's quality stays at 80% or more.

### 2.4 Character
**Build:** two short profiles, for example the soldier and the trader. A character and a past, never orders.
**Test:** the same moment, four answers each.
**Mark:** someone who sees only the decisions can tell them apart in 6 of 8.

### 2.5 In the game
**Build:** he takes over in `opponent.sh`. The old January plan and its code go once Patrik says keep.
**Test:** one war from a saved moment until the men are home, two games.
**Marks:** nothing hangs, neither side sees the other's orders, both cities live, and he never knows of absent troops without a spy.

**End of phase 2: Patrik plays** one to two hours. *Marks:* he changed his plans because of the governor at least twice, and wants to go on.

---

## Phase 3: the captain

### 3.1 Clean up
Keep the reaction "shot at"; cut "about to break", which showed no gain. *Waits for Patrik's word.*
**Test:** the battle bench, before and after. **Mark:** no line changes for the worse.

### 3.2 Can be fooled, but not always
**Test:** a bait for his horsemen, bowmen left alone, a feint at one side, played by script, 8 starts each, first against code and then two battles each against Haiku.
**Mark:** against code each trick works in 2 to 6 of 8. If one always works, he learns to see that danger, as a general lesson and not as a rule for that trick.

### 3.3 A model in the real war
**Build:** the model may lead in both cities, as a choice; code takes over when an answer is late.
**Test:** four battles, two in each city, equal armies.
**Marks:** no order lost, no pause Patrik would notice, neither side above 7 of 10 in the bench. Tokens for each battle are written down.

### 3.4 Memory between battles (only if Patrik still wants it)
He keeps three lines after each battle. **Test:** the same trick in three battles in a row. **Mark:** he falls for it less often the third time.

**End of phase 3: Patrik plays** the same battle twice, once against code and once against the model, without being told which. *Mark:* he prefers the model. Otherwise code stays, and we save the cost.

---

## Phase 4: the whole game

### 4.1 A second city
Lugdunum or Tarsus as the governor's city. **Test:** 2.1 again there. **Mark:** better than the same city without asks, no collapse.

### 4.2 The long game
Twelve years, model against model (`duel.py`). *Costs about 21 minutes and about $7 at list price, so only with Patrik's yes.*
**Marks:** no city collapses by its own fault, both sides change course at least three times because of the other, no pause.

### 4.3 What it costs to play
Measure how much of the five-hour limit an hour of play takes. **Mark:** an evening of three hours fits in one limit on Pro.
Before a release: ask Anthropic whether the game may use the player's own Claude account.

**End: Patrik plays** a whole evening from a grown city.

---

## What it takes

| Phase | Tasks of at most 5 minutes (guess) | Model use (guess, from earlier games) |
| --- | --- | --- |
| 1 | about 25 | none in the tests |
| 2 | about 15 | about 6 long games and 24 single decisions |
| 3 | about 8 | about 12 battles |
| 4 | about 6 | 2 long games, the twelve-year game if chosen |

The tasks themselves are done by Claude and also use the limit. Two can run at once when they touch different files.

## When we stop and ask Patrik

- At the end of every phase, with pictures, one table and one question.
- When two changes in a row don't help.
- When a mark, a test city or the aim should change, or when a paid or large run is needed.
- When a rule of the game or of battle would have to change.

## What could go wrong

| Risk | What we do |
| --- | --- |
| One way to find a place is slower or worse for some buildings | the old search stays behind a setting until all eight stages hold |
| Tuned to Valentia only | step 1.7 tests two other maps before the governor is built |
| One mind gets too much to read | page and table have a fixed length; what is added must replace something |
| Haiku can't govern | known by 2.1, before anything else rests on it |
| We dig into details again | the general ways only, and stop after two misses |

## First three tasks after a yes

1. The bench command with three starts, and today's figures for all eight stages.
2. The placing and honesty tests, with today's figures.
3. The one way to find a place, first for workshops and farms, tried at stages 4 and 6.

---

# Log

**Night to 28 December** (Patrik: "you can run the full plan - skip the 5 min limit - and I'll evaluate on the morning"). Held back for him: Sonnet, Opus and the twelve-year game, rules of battle, the steps where he plays.

- **1.1 Test bench, done** (4ed487101). `tools/agent/stages.py keep | asks | replay | place | honest | picture`; the steward lives in `tools/agent/steward/`, same games as before to the decimal. Baseline outside the repo in `c3-runs/base-1228`.
  *Today's steward: 37% of 552 single asks end as a working building* (granary 96%, homes 42, farm 40, raw material 39, service 39, workshop 19, warehouse 12). Causes: no road to the city 76, supplier too far 74, no plot 72.
  *Honesty:* "food" without workers builds anyway, a new town without money spends what there is. *Noise:* with asks the three starts differ by up to 9 points of quality, so only large gains show there; placing is the sharper test.
- **3.2 Tricks against code, done** (052f1fc64, 58dc4f411). `battles.py tricks`. Of 8 battles the trick wins, legionaries / infantry: bait 7 / 0, bowmen left alone 4 / 3, horsemen at his throwers 0 / 1, feints 0 / 0.
  Two general ways tried: *looks before he charges* only swapped the two cities (removed); *helps a threatened group* makes him stronger in a frontal fight but not easier to fool (stays, off: `opponent_helps`, **Patrik decides**). Two misses, so stopped.
- **3.1** "About to break" shows no gain here either (+0.2 men). Not removed: **Patrik decides.**
- **3.3 A model in the real war, built, off** (e7d7290e5, `opponent_leads`, `LEADS_BATTLES=1 tools/play/opponent.sh`). Every fallback to code works, no visible wait on a software screen. **Haiku lost all four battles, 48 against 48; code won the same two set-ups.**
  About $0.016 and 5 seconds an answer. *Why, read from two battles:* he sends groups in one at a time, horsemen first and alone, and pulls the battered ones back one by one. The idea "fight together" is missing. Not tried yet.
- **3.4 Memory:** not started, since the model has to fight well first.
- **1.2 One way to find a place, done** (4071def7f, f6640d4bd). `ap/search.py` for farms, workshops, stores and services, in the steward and in the monthly rules; the old searches are deleted. The game's tools were mended with it (stores count as 3x3,
  small workplaces need a road, stairs and roads under aqueducts are drawn).
  | 3 starts each | before | after |
  | --- | --- | --- |
  | single asks that end as a working building, workers aside | 49%, or 70% with the mended tools and a fairer wait for homes | 99% |
  | asks built at all | 80% | 91% |
  | impossible asks refused with the true reason | 17 of 69 | 69 of 69 |
  | the four Sonnet courses: new idle, sold a year, quality | 17.4, 7,032, 77.5 | 5.0, 8,901, 80.9 |
  | alone for three years: new idle, quality | 24.7, 31.4 | 16.9, 32.4 (nearly all idle ones in the collapsed city) |
  *Worse:* two other cities under the monthly rules, Mediolanum 59.2 to 54.2 and Syracusae 14.5 to 13.4 in quality after five years; all cities together 215.8 to 212.1, inside the noise of 6. Cause not known; to be looked at again in 1.7.
  *Slip:* two test runs used `~/c3game` itself. Checked: no file new or changed, only the folder's time stamp.
- **3.3 again, Haiku's battle text rewritten once** (1303a5afb). The planner's idea "strike all together" was wrong as worded: on the bench, two equal armies, whoever strikes a line standing in column loses 16 of 16, and the side that stood in column won all 32.
  The text now says: stay together, stand in column if he comes to you, otherwise send everybody at once, horsemen last, never call a group out of a fight. The same four war battles: 1 of 4 won (0 before), open field 1 of 1. *Four battles prove nothing*, and code still does better.
  In the battle he won he gave three orders and left the line to code. *Guess:* a model that gives a few orders on top of code is the way, rather than one that leads everything. `opponent_leads` stays off. **Phase 3 rests here until Patrik has seen it.**
- **1.4 Rescue, done** (23358ca00). *Why the city sank:* 1,906 workers for 2,643 jobs, and the old priorities left temples and tax offices empty; so no faith, houses stuck, no tax; then angry gods, fires, sickness; what fell was forgotten.
  *Answer:* one order in which scarce workers are shared out, and what fell is owed until it stands. **The collapsed city alone for three years: 3,629 people to 7,743 (before: down to 2,862), quality 7.2 to 73.2 (5.5), last year +1,062 Dn (-6,605).** New test `harm` (stage 7 after misrule): quality 86.5 after three years against 33.7.
  Checked by the planner in the pictures and month by month: steady growth, money falls first and then rises.
- **1.3 The check after a month, done** (cddc3ceb6, `ap/care.py`). New idle buildings alone: 1.4 a game (16.9 before); ten bad places on purpose: 6 gone, 4 mended, in all three starts. With asks 0.3 to 3.3 idle at stages 1 to 6 and about 5 at stage 7.
  *Weak:* stage 7 with asks about 3 points of quality lower, near the noise, cause not found; "no working building pulled down" rests on the game's own idle screen.
- **Found by the planner, against Patrik's rule:** the monthly autopilot set the governor's salary to 0 and sent Caesar a lavish gift from his savings, in every test game, the Sonnet games included. Being taken out; new baseline after that.
- **Salary and gifts, removed** (b6439c7ea). `stages.py` now stops with an error if a game gives a salary, gift, savings or forced order. The change alone, 60 games: quality the same, about 600 Dn a year less in stages 1 to 6, Caesar's favour lower (e.g. 76 to 44) but never under 40.
- **1.5 Asks as results, done** (d04763112, `steward/results.py`, `stages.py results`). "make oil 40", "doctor", "homes 500". 128 games, one start each: of 80 possible asks 58 reached, 14 stopped with a stated reason, 8 still under way; all 40 impossible ones refused and nothing built. *The mark of 8 in 10 holds only if a stated reason counts*, and the reasons were not checked one by one. Soldiers are left out.
- **1.6 Only keep, done with one mark missed** (06bc6d834). Monthly rules 20 to 7 (requests, care, labour, ruins, gods, defence, and a new one that puts back what houses are losing). **Missed: the large city left alone falls, quality 85.0 to 80.2 in three years.** Growth had hidden a fault: some markets run out of food and some streets lose their looks. Two tries gave little, so stopped.
  Alone, before / now: stage 1 3.4 / 3.7, 2 6.6 / 8.2, 3 24.6 / 21.0, 4 36.0 / 31.9, 5 44.0 / 36.0, 6 53.5 / 48.1, 7 85.3 / 80.2, 8 73.2 / 65.7. Lower is expected where the old rules grew the city by themselves. With the same asks it is also lower in 6 of 8 stages, mostly inside the spread.
  One rule off at a time (336 games): without labour the collapsed city ends at 6.4 instead of 66.9, without ruins at 34.3; without gods 9 wraths instead of 2. Defence made no difference in peace. *No code is deleted yet:* the old autopilot, still used by the opponent in the game, needs it until 2.5.
- **2.1 One mind, built, marks missed** (e4866e660: `governor.py`, `governor-page.md`). Two Haiku games of five years from stage 6, one run each, against the steward alone:
  | | Haiku 1 | Haiku 2 | steward alone |
  | --- | --- | --- | --- |
  | quality (mark 75) | 66.8 | 71.0 | 48.9 |
  | without work (under 10%) | 3% | 7% | 9% |
  | last year (no loss) | +3,049 | **-8,480** | +3,614 |
  | tokens (100,000) | 104,863 | 124,948 | 0 |
  He understands growth (both games built new quarters) but starts late in game 1, with 20,000 to 28,000 Dn lying still, and builds a second quarter without food in game 2; then theft took 5,829 and 8,952 Dn. He never tried a year on the copy. He was told the quality mark on the page.
  *Part of it is the steward:* "food 3" was answered "done", food can't be imported, "homes 300" stops without saying that 800 gives a quarter, the same ask can be given twice. Two lists of asks written by the worker ended at 68.9 and 72.6, with losses. Next: mend those answers, then two new Haiku games. Sonnet waits for Patrik.
  *Privacy:* our questions hold no name, path or e-mail, but the claude program itself adds the account's e-mail to what the model sees (Anthropic's own program and service). No supported switch found; Patrik should know.
- **2.2 Does he find faults, missed: 1 of 4, twice** (16ca571da, `governor_test.py`). Haiku, stage 6, two years, one game for each fault and run. Clay pits gone: mended both times. Tax at 25%: seen at once, but cut only to 12 and 15% (mark: 10 or less). Dock shut and main granary refusing all food: not found; with the granary the houses fell to huts.
  He treats every fault as "make more" and doesn't look for the step that has stopped. The granary's refusal stood on his screen both times. *In fairness:* no ask reopened a building in the first run, and the game's own list of idle buildings leaves out shut ones; the text added for the second run had a mistake he copied, so that run is not clean. The mend is taken out again.
  *The planner's choice:* what stands but has stopped is upkeep and goes to the steward; the governor is to be judged on policy. The steward alone mended every cut road tried (7), and workshops far away recovered by themselves in a year.
- **2.3 Does the player change him, missed** (e8353b99d). Haiku, one saved moment, four answers each; what counts as a turn was fixed before. After one mend of the page: threat **4 of 4** (asks for soldiers), blockade **0 of 4**, raid **0 of 4**, nothing 1 of 4. Quality after a year 93 to 102% of the years with nothing (mark 80%). Before the mend: 3, 0, 0, 0, but 7 of 16 answers were lost to the wording of the form.
  After a raid he sent spies (2), asked for food (1) or "safety", which builds prefectures (1). *Limit:* the rival isn't in this test, so it shows what he asks for, not whether it helps.
  *Guess:* "food in store: 1 month" in the table draws him away from the news.
- **Stopped here with the governor on Haiku:** three marks missed in a row (2.1, 2.2, 2.3). 2.4 and 2.5 wait for Patrik, who decides about a bigger model. Still to do tonight: two new five-year Haiku games once the steward's answers are mended.
- **1.7 Small cities and any map, done, two marks missed** (6bd7376e8, `steward/blocks.py`). "homes N" lays out blocks of streets with water and market on any map, the next when people live in the last. Means of three starts, before > after:
  village after three years 1,532 > **3,456 people**, quality 4.9 > 20.1; "homes 1000" after a year: stage 6 6,901 > 7,126 people, quality 54.1 > 60.2; Tarsus 4,379 > 5,284, 40.8 > 45.4; Lugdunum 4,525 > 4,585, 34.8 > 35.2.
  *Missed:* Lugdunum has only 1,200 Dn and got 160 new people; about one new idle building a game (3 to 4 at stages 1 and 2). The village ends with **31% without work**. The two towns drawn by hand stay for the old yearly sums, where they are still better (80.7 against 70 to 72).
  Mediolanum's fall after 1.2 was noise: four starts give 63.7 before, 66.3 after, 68.8 now. Syracusae not looked at.
- **1.8 Clearer answers and stopped buildings, done** (7a8634764). Food can be bought abroad; the real reason and what would work are said; the same ask twice is one; a new quarter waits for food. The steward alone now mends the shut dock and the refusing granary in month 3 and the clay pits by month 6 (one game each). A tax that is far too high is left to the governor. No change in quality outside the noise.
  *Not done:* the asks of the other stages were not run again on the last code; no ASan build here.
- **2.1 again, with the mended steward, and 4.1 a second city** (six games side by side, `c3-runs/gov30`; one run each). Quality after five years (mark 75):
  | | Haiku 1 | Haiku 2 | steward alone |
  | --- | --- | --- | --- |
  | Valentia | 68.4, 3% idle, +220 Dn, 97,806 tokens | 66.3, 11% idle, **-6,261 Dn**, 96,978 tokens | 49.8, 9%, +5,319 |
  | Tarsus | 41.4, 0% idle, +348 Dn, 137,759 tokens | 44.9, 12% idle, +950 Dn, 124,393 tokens | **46.5**, 4%, -2,271 |
  Valentia: no better than the first two games (66.8 and 71.0), but inside the token mark now. In game 2 theft took about 10,000 Dn in a year with 14 to 16% without work. **Four games of four miss 75.**
  Tarsus: **missed, the governor makes the city worse than the steward alone.** *Cause found by the planner in the logs:* bought wheat is ordered once, up to 15 loads, and never raised; then "food N" ends with "the game offers no farm here". Haiku saw rightly that food was the limit and had no move for it. Being mended.
- **1.9 Food in Tarsus, the answer mended, the food not** (4eba7a568). The planner's cause was wrong: the wheat order had no limit; the ships and caravans bring no more (24 of 40 loads from Damascus, 6 of 40 from Miletus in nine months, the same with every order size). Mended: the answer names what each city can still bring, and a new quarter waits for food before every block. "food + homes 600" for three years, three starts: quality 45.9 > 49.8, without work 12% > 2%; one of three still ends in debt.
  *Theft, from the game's rules:* one house with a mood under 45 is enough for a robber, who takes 1/40 of the treasury. In the game with 10,000 Dn stolen it was 36 poor houses with 282 people, hidden behind a city mood of 85 to 90. General answer, not built: serve the poorest houses or pull them down, and don't hoard money.
- **4.1 again, Tarsus: met, narrowly.** Haiku 47.6 and 48.7 against 46.5 for the steward alone; last year +1,796 and +647 Dn against -2,271. Tokens 137,139 and 136,165 (over 100,000).
- **4.3 Cost of play, first measure:** two five-year games with Haiku (273,000 tokens, most of it cached) did not move the five-hour limit by a whole percent on Pro; $0.03 a game at list price. War and battles are not in that figure, nor has it been measured while somebody plays.

- **Is the model the limit? One Sonnet game, 28 December** (`c3-runs/gov32`, Patrik's yes). Valentia, five years from stage 6, same page, same steward (4eba7a568), three games side by side, one run each:
  | | Sonnet | Haiku | steward alone |
  | --- | --- | --- | --- |
  | quality (mark 75) | **87.4** | 69.2 | 49.8 |
  | people | 10,124 | 7,940 | 5,506 |
  | without work (under 10%) | 5% | 7% | 9% |
  | last year (no loss) | +1,056 | **-1,460** | +5,319 |
  | tokens (100,000) | **125,171** | **127,262** | 0 |
  | list price | $0.49 | $0.03 | 0 |
  Sonnet is outside the spread of all five Haiku games here (66.3 to 71.0). He tried 8 years on the copy before deciding, Haiku none in any game; he looked 18 times against 8. He built the big quarter in the first January, let jobs catch up in the second and third, then went on.
  *One game, not proof.* Wine stays at 4 to 9 loads of 25, and growth stopped on food; the steward said "no free plot" for vines, olives and farms. **That is wrong, see the next point.** Not tested with him: planted faults (2.2), the player's moves (2.3), Tarsus.
- **"No free plot" is wrong again** (Patrik asked, 28 December). In Sonnet's end city 989 corners of plots take a farm; the steward reaches none, with any length of road, because `search.py` reads the stairs in the cliffs as a wall. With stairs open: room for 122 farms side by side, though only 2 of 5 vine farms asked for within his 40 tiles of new road; both were built and staffed.
  This was found on 27 December (PLAN.md, "Why not more olives?") in the old test tools and *never carried into the rebuilt steward*. The planner repeated the steward's words as fact.
  *Wine itself isn't short of vines:* 53 to 62 loads lay in store all year. The five workshops run at full rate, about 5 loads a year each, and the houses take most of it. `goods_steps` never counts what is in store and puts the farm before the workshop, so a farm he can't place stops the workshop that is needed.
  *Trial, one run, 2 farms and 2 workshops more:* wine made 31 against 24 in the first year, 18 against 18 in the second; sold abroad (all goods) 9,076 against 7,722 and 8,629 against 7,181 Dn. Why the second year gave no more wine is not known (finished workshops stood waiting at 100%).
  *To mend:* stairs as a way for new roads; count the store before asking for farms; the answer names the true limit. Waits for Patrik.
- **1.10 and 1.11, built on Patrik's yes** (511efac54, ce6dffd1e). The game's own road tool says where a road can go and what carts cross; what isn't found is told in figures; for goods he counts the store and builds at the short link. End city: 6 of 6 vine farms built and staffed (0 before); "sell wine 25" 16 loads sold (2 before). One run each.
  *Over three years no better, and dearer* (`wishes`, three starts, old > new): quality village 19.0 > 18.9, town 53.6 > 49.4, grown 76.8 > 79.4, large 82.4 > 82.5; last year grown -2,026 > **-5,735**, large +670 > **-2,034**; new idle buildings 2.1 > 4.3 a game, mostly without workers. `town`: Tarsus and Lugdunum the same to the last figure.
  *Guess:* the fixed lists ask for more than the city can staff, and "no plot" used to hide it (24 wheat farms instead of 7). *Seen in the code:* the store built with a farm isn't counted in workers or money.
  `place` stage 6: an amphitheater landed where it reaches no houses (one start); cause not looked at.
- **2.6 The governor can point** (255dc5bd6, b635e19c8): `build WHAT at X,Y`, `road X,Y to X,Y`, look `map X,Y`; page: the steward can be wrong about what is possible.
- **Does Sonnet spot a steward who is wrong about the land? Four games, two years, the stairs fault put back** (`governor_test.py land`, `c3-runs/land44`; not told of it, 989 of 989 plots out of the steward's reach). **Noticed 4 of 4, tried a road there 4 of 4, got there 0 of 4.** Two noticed in April of the first year, two in January of the second; three wrote of the stairs or ramp in so many words.
  *Why none got there:* all drew the road across the stairs; the road tool can't lay road on stairs, one must stop below and begin again above. The game's answer said only "found no way or no clear land", and all gave up after one to three tries. The scripted solution (road from above the stairs) works.
  So the mind is good enough, and the answer to a refused road isn't: it should say how far the road gets and what stands in the way. Not built.
  *The same four games show the next limit:* **theft of 9,116 to 11,576 Dn in the second year** (717 before), all four end it at -5,128 to -8,286 Dn, with quality 92.7 to 97.1. The general answer to theft (see 2.1 again) isn't built.
- [x] **2.7 A refused road says how far it gets and what stands in the way** (`past` in governor.py, `stretch` in ap/search.py; the game's own overlay, not the steward's blind one). Where only stairs or a highway lie between, both pieces are laid and the answer says so.
  Replayed on the start of `land` (`c3-runs/r46-*`, no model): of Sonnet's asks `road 52,122`, `49,117`, `48,117` and `50,119 to 48,112` now cross the stairs, 16 to 36 Dn; `52,116 to 44,116` starts in rock and is told so. With the first of them a scripted governor gets an olives farm there and the steward follows with two wheat farms, all with workers. Whether a model gets there now: not played.
- **What the logs lack** (Patrik asked): steward orders carry no month and no ask or repair they belong to; a battle led by code doesn't log his orders. Governor and model captain are complete. Mend proposed, waits for Patrik.

- **Theft: where the thieves come from (28 December, afternoon).** One house with mood under 45 is enough, however happy the city is. In the four end cities of `land44` (mood 75 to 80) 12 to 58 houses stood under it: tents without
  water or food, and poor houses pushed down by the gap to the rich ones. One more year, each city four ways: as it was 6,137 to 8,264 Dn stolen; tax 3 points lower 5,351 to 6,696 and a worse result; the unhappiest small houses pulled
  down 0 to 616.
- **1.12 The steward looks after the unhappiest houses** (e0c46d469, `ap/unhappy.py`, rule `unhappy`): he brings what the house lacks, and pulls it down if it is small, poor and still unhappy after three months; at most 2% of the people a month,
  nothing if over 10% are unhappy. One more year, old to new: stolen 7,886/9,114/6,929/7,469 to 612/1,362/0/288; result +3,800 to +4,800 Dn in each; people -5% to 0. `keep`: the same at all eight stages. Mostly he pulls down (18 to 58 houses,
  173 to 714 people) and serves little (1 to 10). *Bug mended on the way:* a well with no free place near the house was built far away and noted as done. *Not checked:* whether the served houses cheer up, the other stage tests.
- **2.7 A road says what stands in the way** (fb71cb39d): it is laid on both sides of what carts cross; a refused one names how far it gets and what is there.
- **The four Sonnet games again** (`c3-runs/land46`, stairs fault still in, both changes in, so the money can't be split between them except for theft): tried 4 of 4, **farms with workers up there 3 of 4** (0 of 4 before). Second year: stolen 0 in all four
  (9,116 to 11,576); result +1,571/+605/+2,155/-476 Dn (-5,128 to -8,286); quality 96.4 to 101.3 (92.7 to 97.1); 58,000 to 75,000 tokens a game. *Game 1 failed:* both his roads ended on a building, so nothing was laid, and he did not go
  on though the answer said how far it could go. Open: a road that ends on a building could stop beside it. Also open: food in store 0 to 1 month in the games.

- **2.5a, the new steward in the opponent's city beside the player's game** (setting `{"governor": "new"}` in the mind settings; without it as before): `opponent_steward.py`, a month there is a month of `governor.Course` in the open background
  game. Asks, settings, answers and January's figures live in memory.pickle and go back with the player's saves; `steward.json` and `failed.json` are put back whole. *Found and mended:* since 1.6 (06bc6d834) no month of the opponent's city could be
  saved at all (the loop's new `rule` can't be pickled), so `opponent.py` ended with an error at his first month. *One start, Valentia 20-12-26, 24 months, no model, live / test way / old autopilot:* people 7,716 / 7,668 / 6,387; quality 71.9 / 69.8 / 58.0;
  treasury 16,515 / 15,457 / 22,811; stolen 0 / 0 / 361. *Open:* 2.5b, his own questions; until then the old yearly plan is asked for but not used.

- **2.5b, the governor's own decisions in the game** (`opponent_governor.py`; `opponent.sh` starts with it, the word `old` gives the yearly plan): `governor.Course`'s question, looks, trials and rounds in a thread; the rival's news, spies, past moves and open moves from the view.
  One move a quarter; none against the rival in January, which would cost a second question. His years follow his own calendar (it is not the player's: Jan 52 BC against Oct 198 BC). Looks and trials run in a second game on a copy, ended with the turn. *Real game, fake model, 20 months and
  6 more after going back to month 10:* all checks passed, a blockade for 1,700 Dn carried out, 5,459 to 6,514 people. A year's turn with two screens, a picture and a trial takes 24 to 32 s without the model's own time; only his city waits.
  *Not tried:* a real model here, play by hand. 
- **2.5c, the rules of war for the live governor:** `opponent_mind.RULES` stands in his system text (not in governor.py's own games), and the rival part says how the armies stand today, from the events he was told of and his military screen. *Why:* two Haiku games of 26 months had no
  move against the rival, though each quarter's question listed 11 to 13, and a notebook that said "army marching" two years after the battle. *Not tried:* whether he now moves (needs a real model).

- **2.5 The new governor and steward in the game Patrik plays** (28 December, evening, on his yes; 9b6ded5cd, f2c151d4b, ab39ed3b0). `tools/play/opponent.sh` starts them; the word `old` the governor of before. `opponent_steward.py`: a round of the
  steward in each of his months; `opponent_governor.py`: the governor's turns beside the player's game, looks and trials in a second game on a copy; both go back with the player's saves. *Mended on the way:* since 1.6 (06bc6d834) his city's
  program crashed in its first month, so `opponent.sh` had no living opponent from last night until now; the planner had told Patrik it worked.
  *Without a model, Valentia, 24 months, one run:* quality 71.9 new, 58.0 old; stolen 0 against 361.
  *Haiku, 26 months against a script that sends 76 men in April* (`live49` two games, `live50` three): no failed check, 5 to 14 s a question, $0.02 a game. In the first two he made **no move against the player**: his page had no word of how the war is won.
  With the rules of the old governor (2.5c) and how the armies stand today: 4 moves in 3 games (3 spies, 1 squeeze of the weapons trade), 0 attacks; he gave as reason once that 92 against his 75 is unwise. People at the end: about 5,100 and 5,500 without the rules (one fell to 3,545 on the way), 5,045 to 5,910 with them. He lost the battle in every game where it is told; soldiers were asked for in 4 of 5.
  *Not checked:* play by hand with a window, `again` in the real game, an attack or raid by the new governor, a usage limit in the real game, Sonnet, more than 26 months. *Small and open:* he sometimes answers with a move's words instead of its number (asked again, then fine).

**Where the night ended:** phase 1 is built, waiting for keep, tune or cut. Phase 2 is built as far as 2.3 and misses its marks with Haiku; 2.4 not started, 2.5 built 28 December. Phase 3 rests at 3.3. 4.1 met narrowly, 4.2 held back.
**Patrik decides:** (1) done 28 December, see above: Sonnet meets every mark but tokens; which model governs is his choice; (2) keep, tune or cut phase 1; (3) "about to break" (the planner says cut), `opponent_helps` (leave off) and `opponent_leads` (leave off).
- **1.12, kept:** the monthly rule "unhappy" (`ap/unhappy.py`): what the unhappiest houses lack is built, and small poor ones that stay under mood 45 are pulled down (at most 2% of the people a month, never in a poor city or where over 10% are unhappy). Four end cities, one more year: stolen 6,929-9,114 before, 0-1,362 after; net 3,800-4,800 better; `keep` the same at all eight stages. A well asked for by a house is no longer put out of its reach (it stood 40 tiles away and was logged as built well).
