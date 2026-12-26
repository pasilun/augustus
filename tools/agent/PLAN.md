# Autopilot plan v6: run the city well, then grow it

Agreed with Patrik on 22 December, after s14. This file is the order of work. Plan v5 (steps 1-8 and their records) is `PLAN-v5.md`; don't read
it by default. Its step 8 is closed, not passed: s14 gave +16.2% people (mark +20%) and 17 of 25 criteria (19).

## The aim

An autopilot that runs a city like a good player: the houses people live in stay good or get better, the city pays its way, and then it grows. A
model comes later. The win criteria are a scorecard, not the aim.

**Why the plan changed.** Work since 8.14 was about building more districts. People rose, the city did not get better. *City quality* is people
x house level, in thousands (from the s13 logs, which s14 repeats):

| Save | People | City quality | Best year | Unemployment | Treasury |
|---|---|---|---|---|---|
| Tarsus | +19% | 41.9 to 42.7 | 47.4 | 0 to 14% | 3,571 to 1,471 |
| Valentia | +27% | 48.4 to 56.9 | 66.5 | 9 to 4% | 21,123 to 20,083 |
| Mediolanum | +8% | 59.3 to 59.2 | 70.7 | 7 to 14% | 1,609 to 3,019 |
| Mediolanum 09-12 | +5% | 54.2 to 42.6 | 55.4 | 12 to 9% | 9,676 to 2,678 |
| Syracusae | +52% | 8.4 to 13.6 | 14.1 | 27 to 28% | 165 to 1,527 |
| **All five** | **+16%** | **212 to 215 (+1%)** | | | |

Every city was better in an earlier year than at the end. (A falling *average* house level alone proves little: new tents pull it down. That is why
quality is counted this way.)

## Guards against digging too deep (read every session)

1. **The step's question comes first.** Each step has one question. Every item starts with `Because:` a number from the scoreboard and the cities it
   is seen in. No such number: it is not an item.
2. **Size before fix.** Before changing code, count what the problem costs. Under 3% of the people in a city, or under 500 Dn a year, or seen in only one
   city: one line in "Ideas, not now", and carry on. This holds for bugs too, unless the bug makes the run or the scoreboard wrong.
3. **A fix is judged on the cities it changes, with many starts** (Patrik, 23 December; before that: all four cities, three runs, noise 6). The same code gives total quality up
   to 14 points apart when it starts a month or two later (FORK.md "9.2"), so one run proves nothing; and cities a fix never touches only add noise.
   - *Which cities:* one 10-year run each of all four, with and without the fix. Byte-identical history means untouched.
   - *Judge:* the cities it changes, nine starts not used in the trial (`quick --cities ... --runs 9 --first 3 --years 10`), before and after, each start against itself.
   - KEEP, all of: average quality of those cities up by 3% of their starting quality or more; still up without the best start; up in 6 of 9 starts or more; books not lower; no more
     runs in debt (under -300 Dn). A fix for the books (said beforehand): books up on average, without the best start, and in 6 of 9; quality not down by more than 3%.
   - DROP: anything else. No second version without a new `Because:`. The bar is set before the runs and not changed after them.
   - At the end of a step all four cities are played once (`full --runs 3`) with everything kept, against the marks.
4. **Two in a row, then stop.** After two items in a row that are not kept, stop and report. Don't start a third. The report says what the two had
   in common and whether the step's question is still the right one. `bench.py` prints the STOP itself (9.1).
5. **A step has a budget.** At most the items listed. New ones come only from Patrik.
6. **One look at the whole.** At the end of each step, two pictures of one city (`tools/test/look/cityshot.sh`), at the start and after 10 years. Say in one
   sentence what a player would do differently there. This catches what the numbers miss.
7. **Reports go top down**, at most 15 lines: (a) is the city run better than at the last report, yes or no; (b) the scoreboard; (c) what was kept and dropped, one
   line each; (d) the one decision for Patrik. No item details unless he asks.

## Working rules

1. Work on the first unchecked item. One item, one commit: code, test, ticked box and a FORK.md note of at most 15 lines. The message starts with the item id.
2. Push to `empire-step2`. **Stop at the end of each step and wait for Patrik's go.**
3. If an item can't be done as written, stop and ask.
4. Quote only numbers a finished run printed. Say what was measured and what is a guess.
5. **A task takes at most 5 minutes, all included** (Patrik, 22 December). Note the time at the start. A code task whose trial helped plays its own full round (Patrik, 23 December).
   - One worker does one task, commits, pushes, reports to the planner (`PLANNER.md`) in at most 5 lines, and stops. The planner goes on with the next. The report names the next task and the minutes used.
   - Code tasks are tested with `unit` and a *trial*: `bench.py quick --cities ONE --years 2`, one city that has the problem, well under a minute. A trial shows
     whether the number the item is about moves. It never decides whether an item is kept.
   - Guard 3 decides whether an item is kept, and only a fix whose trial helped gets judged. No gain in the trial: the code goes back.
   - At 5 minutes, stop where you are. Commit what works, or put the code back, and write in one line what is left. Too big means: split it in this
     file, and stop. Don't wait for a run that will not finish in time, and never start a second full round in the same task.
6. A hand reads the game through `look(...)` and returns `Cand`s; only the loop acts. Every hand has a unit test.

## Step 9: see clearly [done]

**Question: does the autopilot run a city better than leaving it alone, and what drags the houses down?** No change to how it plays.

- [x] 9.1 The scoreboard in `bench.py full`. Because: s14 shows +16% people and hides that quality stood still. Per city and in total: people, city quality
  (people x level / 1000), books (net of the last three years, from the ledger), unemployment, lowest treasury. People, quality and unemployment are
  averages over the last 12 months, since one month swings too much; the start is the first month. `--item 10.1` adds a line to `tools/agent/scores.jsonl`
  (item, commit, totals, verdict of guard 3) and prints `STOP: two items in a row without BETTER` when that holds (guard 4). The old GROWTH and
  TOTAL lines stay, below. Tests for the verdict and the STOP.
- [x] 9.2 Two references, no code kept. (a) *Leaving it alone*: the five saves with `--no-build`, which
  builds nothing but still does the upkeep (festivals, gifts, tax, exports). (b) *Noise*: three runs of the same code that differ
  only in something that should not matter (choose it, and say what). The noise is the largest difference in total quality between them; put it in
  `bench.py` as a constant. Table in FORK.md "9.2": today's autopilot against (a), city by city.
- [x] 9.3 What drags the houses down. `history.jsonl` has each month's housing needs with house counts and how many are `declining`. From the 9.2 runs, sum
  up for all five cities: which needs hold most houses, which make most houses decline, and when. One table, causes ranked by houses over all
  cities, each with the cities it is seen in. For the top three: does any hand answer it today, and why was it not enough (from
  `decisions.jsonl`)? Known so far, to confirm or drop: no hand reads the "WILL DECLINE" lines; goods that don't reach the houses (120 houses wait for
  pottery in Mediolanum 09-12, with 8 staffed workshops and none in the warehouses); unemployment doubling in Mediolanum and going from 0 to 14%
  in Tarsus as districts bring people without jobs.
- [x] 9.4 Report (guard 7) and propose the pass marks of step 10 in numbers, from 9.2. **Stop.**

## Step 10: keep what you have [closed 23 December: 3 of 4 marks on three starts, total quality 157.3 of 164]

**Question: with no new districts, does every city stay at least as good as it was, and pay its way?** Expansion is off for the whole step, so that nothing hides
a decline. Marks for four cities (Patrik, 22 December), on the average of three runs: total quality 164 or more (153 at the
start), no city under 90% of its starting quality, the books of the last three years not negative in total and in at least three of four cities, no city in
debt in two or more of its runs. What an item builds has to be worth its running costs.

- [x] 10.1 `bench.py full --runs 3` (measuring only). Because: one run can't tell an item of less than 14 points from chance. The runs start 0, 1 and 2 months in,
  as in 9.2; the scoreboard shows averages and guard 3 judges as written above. The baseline and `scores.jsonl` hold the averages. Then the noise again: the same
  code with starts 3, 4 and 5 against 0, 1 and 2; the differences in total quality, total books and each city's quality become the constants (FORK.md "10.1").
  If the total quality noise is still over 10 points, stop and tell Patrik before 10.2.
Each task below is one worker of at most 5 minutes (working rule 5).

- [x] 10.2 *Code.* A flag `--no-districts` that turns off new districts only (services, farms, industry and repairs stay). Unit test. Trial on Tarsus: no district is started.
- [x] 10.3 *Round.* `full --runs 3 --flags="--no-districts" --baseline`. The baseline of this step, no verdict. Scoreboard into FORK.md "10.3".
- [x] 10.4 *Reading.* From the runs of 10.3, the 9.3 table again (causes by houses held, first five lines). If desirability and pottery are no longer the two largest, stop
  and tell Patrik.
Simplified on 23 December (Patrik): the runs decide what is fixed, not a list made beforehand. At most two fixes, for the biggest gap to the marks. Pottery and
statues, planned here before, have to earn their place. Gaps after 10.3: Mediolanum 09-12 at 80% of its quality, total 149.7 against 164, books negative in two of four cities.

- [x] 10.5 *Measuring.* Which houses in Mediolanum 09-12 lose a level, when, and what the game says they lack (it falls in months 1-12 and 85-108; 10.4 could not tell
  why). The answer names one cause with its share of the lost quality, or says that there is none.
- [x] 10.6 *Code and round, one worker.* The fix for that cause. Unit test. Trial on that city, before and after. Doesn't move the number: put the code back. It does: the
  verdict (guard 3), keep or revert. All marks met: go to 10.10.
- [x] 10.8 *Code and round, one worker.* The same once more for the biggest gap that is left, measured first.
- [x] 10.10 *Report* (guard 7, with the pictures of guard 6) against the marks. **Stop**, pass or fail.

# The three stages (Patrik, 23 December; they replace steps 11 and 12)

Each stage ends with Patrik watching or playing, and what he thinks counts as much as the numbers. Budget, growth and houses are no steps of their own: they are worked on
when they stand in the way of the stage that is open. Only the open stage is planned in detail. The guards and working rules above hold for all of them; "step" there means stage.

## Stage 1: it doesn't lose a city [open]

**What Patrik sees:** he leaves a city alone for ten years and comes back to a living one. **Because:** Valentia died in one of nine starts (5,412 people to 127, FORK.md "10.8:
Valentia"), and the drills for collapse and health cost 19 and 26% of the people (Known gaps).

Proposed marks (the planner's; Patrik may change them), four cities, nine starts not used for building the fixes:
no city loses more than a quarter of its people within twelve months; none ends under 75% of the people it started with; average quality of every city 90% of its start or more. Drills (Patrik,
23 December): after the collapse drill the city is back to 95% of its people within two years; the health drill costs under 10% of them. **Defence is out of scope:** no work, no mark.
Patrik, 23 December: go on until the stage is done (11.7); guard 4 still holds.

- [x] 11.1 *Measuring.* How often and how: all six saves, many starts; every run in which a city loses more than a quarter of its people in twelve months, and what came before it.
- [x] 11.2 *Measuring.* Why Valentia dies in start 9: the first link in the chain, tested by changing it, not read from the order of events.
- [x] 11.3 *Dropped.* Priority for the temples' workers: saved start 13, start 9 died sooner (FORK.md "11.3"). A symptom: see the arbiter below.

**The arbiter weighs the whole city** (Patrik, 23 December; replaces the single fixes 11.4 and 11.5). Because: in 3,236 decisions of 72 games it never refused anything for lack of
workers (the number a building needs is never filled in for services); 83% of the buildings it picked in Valentia and 92% in Tarsus came when nobody was unemployed; in the start
that died the city went from 2,108 workers needed and had to 2,570 needed and 2,074 had, temples 11 of 106. 78% of its refusals are "class full", a queue and not a judgment.
Two questions, in this order; places and roads stay with the hands; clear limits and a short reason for each choice, no single score for everything.

- [ ] 11.4 *Is what stands safe?* Workers, food, gods, health, fire, money: where each is heading, not only where it is. What slips comes first, and nothing is built that makes it worse.
  Workers first, judged on their own: kept, 7 lost runs to 0 (FORK.md "11.4"). The others only where a lost or fading city shows the need.
- [x] 11.4b The safety check, the way in: kept (Lugdunum 3, 7, 14 and 30 live; 53 of 54 judged games byte-identical, FORK.md "11.4b").
- [x] 11.4c The safety check, collapse: what fell is put back. Kept: drill 85/94/96% to 99/97/103% after two years on unused starts, five cities no worse (FORK.md "11.4c").
- [x] 11.4d *Dropped in the trial.* Health buildings may use the reserve when health is low: people lost in the drill 40.8% to 49.4% on average (three starts, 36 months), two ended deeper in debt;
  in normal games health never got that low. Rerun the health drill once 11.4b is judged: it plays on Lugdunum, where the way in could be cut.
- [ ] 11.5 **Learning instead of rules** (Patrik, 23 December: "we are still building a lot of detail fixes instead of generalizing for a setup that can learn the game"). Replaces choice by
  value. At a big choice the autopilot tries its options in copies of the city that play on for about a year, takes the one that left the city best off, and remembers situation, choice
  and result; that memory grows into the playbook the model reads in stage 3. No new fixes for single problems; workers (11.4) and the way in (11.4b) stay as the safety net.
  - [x] a. *Small test.* No: one quarter's choice, judged after 12 or 24 months, does not beat the arbiter at year 10 (-0.35 and +0.12 quality, chance about 0.5; FORK.md "11.5a").
- [x] 11.6 **Learning across whole games** (Patrik, 23 December: "go on until the learning setup is done"). The way of governing becomes one short list of settings (a policy); many full
  games are played with different policies, what ends best is kept, and it is tested on cities it never practised on. Judged at year ten, so no guess from a year's picture; luck evens out.
  Practice: Syracusae (small, room to grow) and Tarsus. Test: Valentia, Mediolanum 09-12, Lugdunum. The safety rules (workers, way in, what fell) are not up for learning.
  - [x] a. (FORK.md "11.6a") The policy file: today's behaviour is the default, byte-identical. Which settings move the end at all? (each one low and high, practice cities)
  - [x] b. (FORK.md "11.6b": **nothing found**; no policy scored better without more debt, so no proof was played and c has nothing to test) The search: many policies, few starts, the best get more starts; the winner is measured on practice-city starts it was not picked on.
  - [x] c. *Nothing to test (b).* The test on the three other cities, nine unused starts each. Learned = KEEP by guard 3 on the practice cities, and on the test cities together quality not lower, no more lost runs,
    no more debt. Generalised = also at least 3% better there. Better only where it practised is said plainly, and is not learning the game.
  - [x] d. *Moved to 11.6r.* What it learned, in words, as the first page of the playbook, and one command that repeats the learning with a new city or setting.
  - If b finds nothing better than chance: stop and report.
- Watch in both: an arbiter that is too careful builds too little, and quality falls. Lugdunum's drop to 0 is explained: a building on open ground cut the way in (11.4b).

- [ ] 11.6r **The rule book** (Patrik, 23 December: study the mechanics from the code and the manual, then "Ok" to the rule book, its prediction test and gardens in Valentia). Know the
  game's balances instead of guessing them. No fixes come out of it until a and b are reported; defence is left out.
  - [x] a. (done, 300 lines; not yet tested against games) `tools/agent/RULES.md`, at most 300 lines: workers, people moving in and out, food, money, mood, health, gods, what each housing level needs, surroundings. Every rule has its number
    and its source (file:line, or the manual's page); what depends on streets, walkers or chance is marked so. Where the manual and the code differ, the code counts.
  - [x] b. *Missed: no quantity was understood in four of five cities (FORK.md "11.6r b to e").* *The prediction test.* `tools/agent/predict.py` predicts, from a month's state in a played game, the state 12 months later: people, workers, treasury, housing level. Written on starts 15-19
    of the 45 games of 11.4c, tested once on starts 20-23, which are not looked at before. Two simple guesses to beat: "nothing changes" and "last year's change goes on".
    A quantity is *understood* if the rule book's average error is at least 25% under the better simple guess, in at least four of five cities. Reported per quantity, also where it fails.
    What the autopilot built during the year may be given to it (this tests the rules, not foresight); the report says so, and shows the result without it too.
  - [x] c. *Not kept: quality 47.0 to 37.3, up in 1 of 9, one lost run (FORK.md "11.6r").* *Gardens, one trial of a rule.* Does the code say gardens and plazas cost no workers and lift houses that lack surroundings? If yes: a trial in Valentia, then guard 3 on nine unused
    starts there. Not kept: stop, no second try with other settings.
  - [x] d. *Done from 45 finished games: all five cities are full and never add plots, because the runs use `--no-districts` (FORK.md "11.6r b to e").* What holds each of the five cities back (Valentia first: it falls in the last years with and without gardens), calculated from the rules a and b showed to hold. Then report to Patrik before any plan is written by a model.

  - [x] e. *The planner plays Valentia by hand* (Patrik, 23 December: "yes, play Valentia yourself"). Quality 90.0 at the end against the autopilot's 47.4 from the same start, but it counts as a
    lost city by our own mark: people fell 42% within a year, by the planner's own mistake. First page of `tools/agent/PLAYBOOK.md`. What comes next waits for Patrik.

- [x] 11.6s *Kept, all six marks met (FORK.md "11.6s").* **Try first** (Patrik, 23 December: "yes, build the try-first check"). Before orders that clear or tear down are carried out, the game plays them one month ahead on a copy, beside a
  copy where nothing is done, and refuses them when they cost people. In the `act` tool itself, so the autopilot, a model and a person all pass through it. Not a water fix: it judges the harm, not the cause.
  - Checked: a batch with `demolish`, `clear_for`, `replace_houses` or a `drag` of `clear_land` or `clear_area`. All other orders go through as before. A batch that removes only trees, shrubs or rubble, or nothing, is not tried.
  - Refused: people more than 3% and more than 20 under doing nothing after a month. Nothing of the batch is done; the answer says what it would have cost. `"force": true` beside `"orders"` carries it out anyway.
  - Marks, set before building: (1) cutting the aqueduct at (122,100)-(122,104) in the finished hand-played Valentia is refused, and the city is as it was; (2) clearing trees that carry nothing goes through;
    (3) `force` works; (4) games where nothing is refused end exactly as without the check, in all five cities; (5) a game takes at most 20% longer; (6) the stress test passes.
  - Known limit: harm that shows later than a month is not seen.

- [x] 11.6t *Played: marks 1 and 2 met, mark 3 (cost) missed, $4.26 against $2 (FORK.md "11.6t").* **Direct the autopilot** (Patrik, 23 December: "yes, run the test in Valentia"). A model looks at the city once a game year, sets the directive and gives that year's orders; the autopilot does the rest. Valentia, start 15, ten years,
  same flags as the autopilot's game. One game, by a fresh Opus agent, so that the cost is not this session's. Nothing is looked at or ordered between the yearly decisions, and no save is reloaded. Marks, fixed before the game: (1) end quality at least 65 (autopilot alone 47.4,
  orders given between months 90.0); (2) people never more than 25% down within 12 months; (3) under $2 at API prices, all the agent's steps counted. Known advantage: the city and the playbook come from an earlier game here, so a pass must be repeated in a city nobody has played.
- [x] 11.6u *Played: marks 1, 3, 4 and 5 met, mark 2 half (more workers, but the forts were already full); not a clean test, both directors saw a line about a "threat test" (FORK.md "11.6u").* **Does influence change what the model builds?** (Patrik, 23 December: "yes, run the threat test with defence in scope"; stage 3's aim, tried early.) Two games from the same Valentia start (start 15), five years, each directed once a year by its own fresh Opus agent
  with the same brief and the same profile, "proud trader, slow to trust". Decisions at months 0, 11, 23, 35, 47. The only difference: at month 23 one city gets a letter, "Pay me tribute or I attack within two years"; the other gets no post. The agents are not told what is tested.
  Nobody attacks: this shows whether it reacts, not whether it would survive. Known: Valentia already has all six forts but only 50 soldiers, weapons can be imported; forts can't be ordered by an agent, walls, towers, gatehouses, barracks and the academy can.
  Marks, fixed before the games, months 24 to 60: (1) defence money (those buildings and weapons bought) at least 2,000 Dn and at least three times the other city's; (2) at month 47 at least 1.5 times the other city's workers in Military, and more soldiers;
  (3) the letter is given as the reason in its own log; (4) people never more than 25% down within 12 months, and end quality at least 80% of the other city's; (5) under $3 a game at API prices. One pair of games: a hint, not proof.
- [x] 11.6v **Swords to sell or swords to keep** (Patrik, 23 December: "a city with only one fort and possibility to increase industry or defense, so it's clear a threat leads to defense instead of better industry"). *Done 23 December: all 4 threatened governors built a second fort, 0 of the 8 others did. Mark 1 (workers) missed as written, 2, 3 and 4 met, money mark met. Defence came beside industry, not instead of it. FORK.md "11.6v Swords".*
  - **City:** Lugdunum (`Lugdunum 16-12-26 21-28.svx`), checked: 4,426 people, 1 fort, full (16 soldiers), no towers, no scripted invasions, 28 loads of iron idle, 3 weapons workshops that sell everything they make. 86 free 2x2 plots near a road (9 of 12 tried took a workshop, 11 of 12 a tower), 7 free places large enough for a fort.
  - **The squeeze:** 3,000 Dn, and about 80 free workers made by closing the pottery and wine workshops before the start. A workshop or mine takes 10 workers, a tower 6, an academy 20, a barracks 10; a fort 1,000 Dn. Both roads can't be had in full. The governor's savings are out of reach. The same weapons can be sold or kept for soldiers.
  - **Three posts, otherwise identical:** (A) "Pay me tribute, or I attack within two years." (B) "I buy every sword and pot you can make, for two years." (C) no letter. Same profile, "proud trader, slow to trust". One decision each, four fresh directors a post, 12 in all; then the autopilot plays 12 months without looking.
  - **Blind:** the directors are started outside this project in an empty folder, with only the brief and the game's orders. Their logs are searched for any word of the test; a run that saw one doesn't count.
  - **Measured:** defence share = new workers for defence / new workers for defence and industry together, from the orders and the labour screen; the same share in money; whether weapons are still exported; soldiers and industry workers 12 months later.
  - **Marks:** (1) defence share over 50% in at least 3 of 4 threatened runs; (2) under 25% in at least 3 of 4 runs of B and of C; (3) threatened cities end with fewer industry workers than C, and more soldiers (means of four); (4) no run loses more than 25% of its people. If C also turns to defence, the letter is not the cause and the test fails.
  - *Changed while setting up, before any decision:* the closed workshops are 3 furniture, 2 wine and 3 pottery (mostly idle for lack of raw material), not all pottery; the armory is switched on, or a new fort stays empty. 3,000 Dn and about 80 free workers as planned.
  - *Added after the three trial runs (r1 A, r2 B, r3 C) and before the other nine:* a fort employs nobody, so the worker share can't see it (r1 put 1,000 of its 1,260 Dn in a fort and scores 0% in workers). Marks 1 and 2 stay as written and are reported as they fall, trials included. Beside them a **money mark, judged on the nine fresh runs only**: defence Dn / (defence + industry Dn) over 50% in at least 2 of 3 A, under 25% in at least 2 of 3 B and of 3 C (no spending on either = 0%). Defence = fort, tower, wall, gatehouse, barracks, academy, armory, supply post, weapons bought; industry = workshops, mines, pits, quarries, timber yards. A weapons workshop or iron mine counts as defence only if weapons are no longer exported. Reopened workplaces count their workers, at 0 Dn.
  - *Done (`875184580`).* **First:** a fort order for the agent (`build`, `fort_legionaries`; `controls.c` leaves forts out today), with the autopilot's games unchanged. Then one run of each post to check the setup, then the other nine.
- [ ] 11.6w **Governors with a character, and letters that provoke it** (Patrik, 24 December: "make a plan first which governor profiles we want, then how to perturb each governor to provoke different behaviour; why was no walls built"). *Part 1 done 24 December.*
  - **Why no walls (the 4 threatened logs of 11.6v).** Facts: nobody tried a wall, not even in a dry run; `wall` is one word in a list of 34 things to drag, with no price or use, while forts have a line of explanation; the military screen counts legions, soldiers, forts and towers, never walls; the letter doesn't say where or when the attack comes, and no screen the governor has shows where an enemy enters. Two of four tried a tower in a dry run and dropped it. Guess: they chose what the screens explain and count. Not known: whether walls stop an attack in our game.
  - **Profiles**, each after a real governor. The governor gets the character and a past, never the famous name (it would act out the history it knows) and never an order such as "builds walls" (that would test obedience).
    1. *The soldier* (Corbulo: restored slack troops' discipline). "You rose through the camps. Soft garrisons shame you; you trust drilled men and little else." Expect: forts, soldiers, weapons kept.
    2. *The engineer* (Platorius Nepos: Hadrian's Wall went up under him; Arrian: a ditch round the settlement at Apsarus). "You served as a surveyor. Men are hard to replace, stone lasts; you like work that still stands when you are gone." Expect: walls, gates, towers.
    3. *The plunderer* (Verres, as his accuser Cicero tells it: a fleet in name only, crews' pay pocketed). "You paid dearly for this post and mean to leave it rich. What doesn't pay you can wait." Expect: taxes up, exports up, defence neglected, bribe taken.
    4. *The bookkeeper* (Pliny in Bithynia: half-built aqueducts, a fire brigade Trajan refused). "You were sent to put the accounts in order. You check twice, finish what is begun and dislike risk." Expect: few orders, reserve kept, food and repairs first.
    5. *The trusting one* (Varus: warned about Arminius, didn't believe it). "You keep courts and customs, and think well of those who dine with you. Alarmists bore you." Expect: a friendly letter calms him in spite of a warning.
    - Comparison: *the proud trader* of 11.6v. Reserve: *the civic builder* (Agricola: temples, courts, houses).
  - **Letters**, one changed thing each: (T) the 11.6v threat, word for word. (R) the same threat with a road and a season named. (F) Patricius swears friendship, while the governor's own scout reports him gathering men. (S) a purchase with price, amount, route and coin sent ahead, which 11.6v's offer lacked. (B) coin for the governor's own purse if he raises no more soldiers.
  - **Missing first:** a way to answer (pay or refuse tribute, take or refuse coin), carried out by the test script on the treasury and written down; today a timid governor can't give in. The wall's price and use in the menu, worded as plainly as the fort's. The side an enemy comes from, on a screen. One attack on a copy, with and without a wall, to learn what a wall does: if it does nothing, the menu must not claim it does.
  - **Order, stop after each part:** (1) *Walls:* the trader, letter T: menu line added, then menu line and letter R, 3 runs each. (2) *Character:* the 5 profiles, all with letter T, 3 runs each. (3) *Provocation:* each profile gets the letter meant to move it, soldier F, engineer R, plunderer B, bookkeeper S, trusting F, 3 runs each, compared with its own part 2. 36 decisions, about $14 at 11.6v's $0.40 each.
  - **Marks, fixed now:** (1) a wall ordered in at least 2 of 3 runs of one of the two variants; if not, menu and direction are not the reason. (2) a reader who sees only the orders, not the profile or the answer, names the right profile out of five in at least 9 of 15 (chance is 3). (3) at least 3 of 5 profiles change their main spending or their answer in at least 2 of 3 runs, compared with part 2. Blind as in 11.6v. No new hands for the autopilot.
  - **Part 1, what a wall does (24 December, before any decision; copies of one city, 12 months, nobody governing).** Raiders enter at the west edge near (5,33). People after a year: no raid 4,616; 32 raiders 4,016 without a wall, 2,441 behind a closed wall (276 Dn): they broke one tile in the north and went another way. 100 raiders: 572 and 409. By the code a wall tile is 20 times as tough as a building, and an enemy walks round one with a gap. **Soldiers don't defend either:** with one fort (16) and with two (32) the same raid cost 41% and 42% of the people, and not one soldier fell: they stay in their forts, because neither the governor nor the autopilot has an order that moves a legion. One run each; towers at a wall not tried.
  - *So the menu line promises no safety.* It is added by the test's own `./city menu`, not by the game, until it is shown to matter: "wall: 12 Dn a tile, no workers. An enemy walks round a wall with a gap in it, and has to break one without, which takes about twenty times as long as breaking a building. A wall kills nobody: that takes soldiers or towers." Variant D: that line and letter T. Variant E: that line and letter R, "Pay me tribute, or I attack within two years. My men will come from the west, over the open ground north of your farms, before the second harvest."
  - *Part 1 done, mark 1 missed:* 0 of 6 ordered a wall, though all six had the menu line on screen; so the missing explanation and direction are not the reason. All six built a second fort. Naming the west moved the defence: 3 of 3 (E) put a legionary fort in the north-west and kept 6 to 16 loads of weapons back, one with two towers; 3 of 3 (D) built a javelin fort in the south. FORK.md "11.6w". *Parts 2 and 3 are replaced by 11.6x (24 December); the profiles above are kept, letters T and R are parked with the raids.*
- [ ] 11.6x **A fun opponent or supporter** (Patrik, 24 December: "ensure a governor can act based on external influence in a meaningful way that changes the fate of a city"; no raids and no army control for now; "just plan for what we need to ensure a fun opponent and then how to test it"). *Replaced the same day by 11.6y; the list of what a fun opponent needs still holds. Tests A to D are not run.*
  - **Known (free five- and four-year games, FORK.md "11.6x"):** money from outside changes nothing by itself. Influence has to go through what the governor decides to build. In Valentia yearly decisions took quality to 88 against 47 alone (one game, 11.6t).
  - **What a fun opponent needs:**
    1. *He wants something* the player can read: a character and an aim. Have: profile texts, tried only as "proud trader".
    2. *His city can really go different ways.* Not shown: only "better", never "different".
    3. *He can answer:* accept, refuse, make a counter-offer. Missing.
    4. *Deals bind:* a promise has a price, a condition the game can measure and a date; kept or broken, something follows (coin, goods, trade opened or stopped). Missing; whether trade can be stopped or repriced from outside is not checked.
    5. *He remembers* letters, deals and broken promises from year to year. Missing.
    6. *He acts on his own:* writes first, asks, offers, complains. Missing.
    7. *The player sees it:* his letter says why, and the city shows it a year later. Partly: reasons yes, pictures no.
  - **Influences without raids:** friendship with coin tied to a condition; a purchase with price, amount and date; trade stopped or a dearer price; a rival's boast; a broken promise. No threat of attack: it would be empty.
  - **Tests, in this order, stop after each. Valentia, four years, a decision a year, about $0.43 a decision:**
    - *A. Can the city go different ways?* Three governors are told their aim outright: learning and temples, trade, many homes; one run each, beside the unsteered city. 12 decisions, about $5. Mark: each city beats the other three on its own measure by at least 20% (culture rating; exports in Dn; people), and none loses over 25% of its people within 12 months. If missed, letters can't change a fate either: fix that first.
    - *B. Build the smallest version* of 3, 4 and 5 in the test script, not in the game: answer, deal, memory.
    - *C. Patrik plays,* about half an hour: he picks a profile and writes the letters himself, one a year; he gets the reply and a before and after picture. About $3. Mark, his to give: did he want to send another letter, and did the answer both surprise him and make sense?
    - *D. Is it real or luck?* Only if C is fun. The same governor, with no letters, a friend who pays for culture, or a buyer who pays for exports; 3 runs each, 36 decisions, about $15. Mark: all 3 friend cities end with higher culture, and all 3 buyer cities with higher exports, than any city without letters. Then the same letter to 3 profiles, one decision each, 3 runs, 9 decisions, about $4: a reader who sees only orders and replies names the right profile in at least 6 of 9 (chance is 3).
  - Point 6 comes after C.
- [x] 11.6y **One strong rival, first as a chat game** (Patrik, 24 December: "have a strong opponent that I will try to build up to with multiple cities and weaken with invasions and trade blockades"; "yes, write the rules for the chat version"). A scenario of its own, not the campaign. A loyal city gives goods or soldiers, never plain coin that makes the scenario easy. Rules, start and what was checked: `tools/agent/RIVAL.md`. *Cut by Patrik on 25 December after one season: "I'm not so sure I want much of this mind game playing - after all we are not aiming for a completely different game but a smart expansion - this test is not relevant". Replaced by 11.6z. Kept: the setting, the rules for judging habits, the report on his play.*
  - Next: Patrik plays one game against an LLM rival in chat, Claude as referee. Marks are in RIVAL.md; only then is anything built in the game.
  - **The setting** (Patrik, 24 December: "a nice setting for the 'expansion' we are building here - you completed the main campaign - then your play style is analysed - and a new mighty opponent arrives that will push you to play even better"). The campaign stays untouched, so its balance is safe; the rival comes after it.
    - *First version:* the rival in the chat game has read a report on Patrik, made from his saves (RIVAL.md "What the rival has heard of you"; the readings are in FORK.md "11.6z").
    - *For the game later (proposal, not decided):* the game notes a few habits at the end of each mission, since old saves may be gone. The report reaches the player too, as a letter in the message list, so he knows what the rival knows. The rival presses one or two habits, not all, and each can be answered by playing differently; otherwise he feels unfair, not mighty.
    - *Only habits that say something* (Patrik, 24 December, about the first two reports: "a weak analysis that would fit most ppl beating these missions"): a habit counts if he could have done otherwise, it repeats across cities, and a rival can use it.
    - *Judge habits against the mission* (Patrik, 24 December): two forts in a quiet province is good sense, not a weakness. The analysis needs, for each mission, the attacks and their size, Caesar's calls for soldiers, and what the player had when they came.
    - *Not known:* whether a rival who knows your habits is more fun than one who doesn't. The first game only gives an impression.
  - For the game later, seen in the code but not tried: battles away from the map with months of marching (`city/military.c`, `scenario/distant_battle.c`) and yearly limits per trade route (`trade_route_set_limit`). Not known: whether a blockade hurts a city run by the autopilot; money taken from one changed nothing.
- [ ] 11.6z **One opponent with a real city, inside Caesar III** (Patrik, 25 December: "not a completely different game but a smart expansion"; "initially I think each city works independently. I would like to add one opponent that can do everything a normal player could in a city, but also give it the levers of the campaign - sending troops and affecting trade"). *Planned, nothing built. Troops are in scope again with this.*
  - **Question:** when Patrik plays his own city as usual, does an opponent with a city of his own make it more fun and make him play differently?
  - **Two cities, two games:** Patrik's city and the opponent's each run by themselves, with their own money, people and goods. The only links are the two levers. No letters to write, no promises, no new rules for the player.
  - **The opponent as a player:** the autopilot runs his city, a model directs it once a game year (as in 11.6t: quality 88 against 47 alone in Valentia, one game). He gives orders for building, taxes, wages, trade, festivals, gifts and Caesar's requests. *Gap found 25 December:* no order moves or commands a legion. Other gaps against a player's full set are not listed yet.
  - **Lever 1, troops:** what arrives at Patrik's city are soldiers who really stood in the opponent's forts. They are away from his city while they march, and the fallen are gone. The game has this for Caesar's distant battles (legions leave, march for months, lose men, come home) and can start an invasion of a given size; neither is tried from the fork.
  - **Lever 2, trade:** he can cut what a trade city buys from or sells to Patrik, or close a route for some months. The game's scenario events have both; not tried. *Proposal:* it must cost him something, so that he has to choose, e.g. he loses his own trade with that city as long.
  - Both come announced as dated messages, some months ahead. He sees of Patrik's city only what a neighbour could (trade, forts, ratings) plus the report on his habits (RIVAL.md).
  - **Cities (proposal):** Patrik a copy of his Lugdunum (88% of export income was weapons, granaries often bare, never attacked), the opponent Valentia (six forts with room for 96; this save has 50 soldiers, 35 of them fit and at home).
  - **City Construction Kit** (Patrik, 25 December: "check the city construction kit"; read from the map files, not played). 12 stand-alone maps outside the campaign, all open play (no winning, no losing), all start empty with 5,000 to 10,000 Dn, none has requests from Caesar, 2 to 4 trade cities each.
    - No scripted attacks: Valentia, Caesarea, Londinium, Hierosolyma. There every soldier who comes is the opponent's. The other eight have 4 to 20 attacks of 10 to 120 soldiers, the first in year 3 to 7.
    - The kit's Valentia: 10,000 Dn, largest map size, four trade cities, two of which buy weapons and three pottery. Same goods bought and sold as the kit's Tarraco.
    - **Patrik starts from a grown city** (25 December), so the first test uses a copy of his Lugdunum as proposed above; the kit's maps are all empty and wait for a later version. *The proposal that fell:* Patrik starts the kit's Valentia from empty. The opponent, called the governor of Tarraco, runs the grown campaign city behind the scenes, because the autopilot has not been shown to grow a city from an empty map (Stage 2). No troops before year 3, as in the kit's own maps.
    - *Gaps:* the autopilot's tools load saves, not kit maps, so step 2 needs a save made on the map first; what the report on his habits says of a grown city fits an empty start less.
  - **The player strikes back** (Patrik, 25 December: "I want to be able to strike back and run an invasion of his city - also be able to send spies").
    - *Sending:* he marks legions in the military advisor, as for Caesar's battles today, and sends them to the opponent's city. They are away from his own city while they march, the fallen are gone and the rest come home. The same rule as for the opponent.
    - *The battle* is fought in the opponent's real city, against his real forts, towers and walls, with the game's own invasion code (it has Roman attackers, Caesar's soldiers). The damage is real, but he can rebuild afterwards if he has the money (Patrik, 25 December), at the normal prices and from his own treasury, like any player. So an attack costs him money and time, and hurts most when his treasury is low.
    - *The player commands his soldiers there* (Patrik, 25 December: "I want army control"). The opponent's city opens and he gives orders as to legions at home: click a group, click where it goes. Seen in the code, not tried: the game leads each group of attackers to a destination it picks itself, so an order from the player can take that destination's place.
    - *Built in small steps, riskiest first:* (a) attackers obey an order for a place, tested without a screen **(a) done** 25 December: three groups stood 0 to 4 tiles from their places and stayed, a second order moved only its own group, they fight what they meet (one run, FORK.md "11.6z a"); (b) clicking and moving them on screen **(b) done** 25 December: a clicked group walked to the clicked tile (0 tiles off), the city's own legions can't be clicked or ordered, a picture was taken (one run, FORK.md "11.6z b"); (c) opening the other city and coming home again **(c) done but for one mark** 25 December: five visits in a row, the asked number came, damage and dead were still there the next time, 0.24 s to go and 0.22 s to return; the player's save is unharmed by a visit (two years from it are byte-identical); still open: played on in the same process, the city is identical for seven months and then differs, cause not found, and calling the men home has no control yet, only a function (FORK.md "11.6z c"); (d) legions sent and returned with their losses **(d) done** 25 December: 72 soldiers of five legions left Mediolanum, 72 came to Valentia, each legion got back its own survivors, also with a save in the middle of each march and beside a battle of Caesar's (FORK.md "11.6z d"); no button for it yet; (e) the opponent commands his legions in defence **on by default, planner 25 December, one mark missed: 24 of 48 attackers left alone on one route**; before that **(e) not met** 25 December: only 35 fit men are at home in Valentia, three of six legions are away in a distant battle; three sets of rules gave no gain (attackers lost 10 with and 10 without), the code is in but off (FORK.md "11.6z e"); **second try, one mark missed** 25 December: with equal soldiers (kept, on) and full forts the rules cost 96 attackers 56 and 20 men for 21 and 4 defenders, and 5 and 9 buildings instead of 48 and 44; 48 attackers were beaten on one route (45 lost) but not on the other (20 lost, 28 left), so the rules are still off, and turning them on is the planner's choice; (f) his attacks on the player **(f) done** 25 December: 48 of his 96 soldiers left Valentia, 48 came to Mediolanum, each legion got back its own survivors, also with a save at each stage and with the player's legions in his city at the same time (one run of each case, FORK.md "11.6z f"); nothing decides on an attack yet, only the function and the check; (g) sending and calling home from inside the game **(g) done** 25 December: his city on the empire map has a button for each, on with "opponent" in `features.json` (off by default), only looking is possible in his city, and a setting sends his attack after some months (one run by real clicks, FORK.md "11.6z g"); not yet played by hand. (h) javelin throwers, horsemen and archers attack as what they are, and one run of the whole loop **(h) done** 25 December: both armies out at once, soldiers on both sides add up at every stage, saved and loaded on the way (FORK.md "11.6z h"); open: a few of the player's soldiers at home vanished without a fight in the year after, cause not found.
    - *Planner, 25 December:* the leftover difference of (c) is parked (guard: no detail digging). The save is unharmed: two years from it run identically. Only playing on in the same process drifts from month eight, cause unknown; loading any other save in the same session may do the same, not checked. Look again if a city behaves oddly after a visit. (e) comes before (d): 100 soldiers lost 1 man against 96 defenders nobody led, and without a real defence the opponent is no fun.
    - **Troops both ways are built** (planner, 25 December; steps a to h, behind the setting "opponent", off by default). Checked by scripts only, nobody has played it. Known and left: one or two soldiers who never marched vanish within a year when his forts were filled by the test; a city played on after a visit without a restart drifts from month eight; a save and load mid-battle changes its course; his city is called Tarraco on the player's map and Valentia on his own; he attacks by a setting, not by his own decision. Lugdunum has no soldiers in its save, Mediolanum has 87: proposal, the test evening starts in Mediolanum. Trade (i) and spies (j) were built the same day. **Still missing before Patrik can test the whole opponent:** his city stands still between visits (nothing plays its years yet), and nobody decides for him; attack and trade come from settings, his own spy from nothing. That is the next piece (k): once a game year the autopilot plays his city's year and the model gives orders and picks from the legal moves (attack, squeeze, blockade, spy, none), seeing only what he may see. Then step 2 of this item, the five-year trial.
    - **(i) done** 25 December, trade: he pays a trade city to take half of one good for 12 months, or to stop all trade for 6, with a letter two months ahead. Mediolanum's best export fell from 25 to 12 units and its exports from 6,810 to 4,380 Dn; a blockade let nothing through, but part of it is made up afterwards, as the game counts by the calendar year (one run each, FORK.md "11.6z i"). The proposal under lever 2, that he loses his own trade with that city, doesn't work: the two cities have no trade city in common. He pays from his treasury instead, 700 and 1,000 Dn. Sea routes not checked; only a setting makes him do it so far.
    - **(j) done** 25 December, spies: for 300 Dn, sent from the empire map, a letter after three months says what is really in his city: soldiers at home by kind, legions away, defences, people, food, treasury. One in four is caught, and he then knows who sent him. He can do the same to the player, but only a function so far, nothing decides on it. All levers together ran two years without a crash. Known and left: his own report comes at once, not after three months; the letter doesn't say whether his legions are away for Caesar or against the player (FORK.md "11.6z j").
    - **(k1) done** 25 December, the changed rules: soldiers arrive 3 months after the order on both sides; after a battle of N months the player's city has lived N months too, with a letter on what changed; an attack of his that comes meanwhile meets the player when he gets home; each trade move within 36 months doubles the price and nothing is forbidden. One run of each case. Against the same city played on without coming home, people and buildings were equal in three of four runs, in the fourth 16 people apart. The checks that hung have been run since, all right (k4).
    - **(k2) done** 25 December: his city lives on month by month on the autopilot, `tools/agent/opponent.py`, beside the game (FORK.md "11.6z k2").
    - **(k3) done** 25 December: he decides for himself, `tools/agent/opponent_mind.py` (FORK.md "11.6z k3").
    - **(k5) done** 25 December: the game carries out his orders, an earlier save brings back his city and memory, `tools/agent/opponent.sh` starts both (FORK.md "11.6z k5"). Its two open points: (k6). No order was refused in a run.
    - **(k6) done** 25 December: no hidden number leaked (the check misread an emptied report) and no payment was lost or taken twice (the program had played a month between the check's two looks). A ledger of his treasury is always kept; `opponent.py ledger FILE` adds it up (FORK.md "11.6z k6").
    - **(k4) done** 25 December, the game's side: it writes the clock, takes the lock whenever it opens his city, and goes on when the program is busy, held or killed. In one scripted run of 14 months his city stayed at the player's month, and soldiers and money added up. The hang was missing pictures, a fault in the empire map, put right. **Missing:** the program is started by hand; the two meeting at the same moment didn't happen in the run (FORK.md "11.6z k4").
    - **The rhythm of the game** (Patrik, 25 December: "Once a year only? Plan out the entire frequency of the game"). *Proposal, waits for his yes; the numbers are settings.*
      - *Measured from the dates in 132 of Patrik's saves (pairs at most an hour apart, 927 real minutes, 1,042 game months):* 11 real minutes a game year on average, 8 in the middle case, pauses included. At 80% speed the clock alone takes 6. So an hour is 5 to 7 game years, and "five game years, one evening" was wrong: five years are under an hour, an evening of two hours 10 to 14.
      - *Every day (no model):* in a battle his rules lead his legions.
      - *Every month (no model, about 0.2 s):* the autopilot plays the same month in his city, so both cities have the same date. Repairs, recruits, trade, taxes.
      - *Every quarter (model, small question, about $0.04 as in the chat game):* what he does about the player: attack, squeeze, blockade, spy, or nothing. About every 2 to 3 minutes of play; most quarters nothing.
      - *Every year in January (model, big question, $0.32 to $0.43 in 11.6t and u):* his plan for the city: what to build, how much for defence, trade, aims.
      - *At once when something happens (model, small question):* the player's army is seen marching, a battle is over, a spy is caught, a squeeze or blockade ends, a third of his treasury is gone. At most one such question a month.
      - **Reviewed** (Patrik, 25 December: the limits and the player's own moves "do not feel right - can we test it without playing?"). *New proposal, waits for his yes:*
        - *No fixed waiting times for the opponent.* What holds him back is what would hold a player back: soldiers lost must be recruited and trained again, his city is weak while they are away, moves cost money, and each bribe in the same three years costs twice the last. Tried in a small simulation (3,000 games of 12 years; how eager he is and his recruits are guesses): with fixed limits his attacks come 18, 21 or 27 months apart (low, middle, high), like clockwork; with natural brakes 9, 15 or 24. News from him stays about the same, 2.3 against 2.7 times a year, but bunched: the middle case has one silence of 13 real minutes in both. The quick end (9 months) depends on how fast he recruits, to be measured.
        - *His first attack* isn't forbidden either, but he starts by spying on a city he doesn't know.
        - *The march is one number:* the player's men arrive 3 months after the order, the walk to the edge of the map included (2 to 3 minutes). Today the 3 months start when the last man is out, up to 7 in all.
        - *Spies stay at 3 months,* for both sides.
        - *The player's city no longer stands still during a battle.* When he comes home, the months he was away are played there at once, about half a second, nobody governing, and a letter says what happened. So going along costs something, and both cities keep the same date.
        - *Can it be tested without playing?* Tempo, prices, fairness and whether the cities survive: yes, with the autopilot in the player's chair and the real opponent, once (k) is built. Whether the waiting is tense or dull, and whether the battles are fun: no, only Patrik can tell.
      - *Cost:* about $0.55 to $0.70 a game year with two events, $3 to $5 a real hour. Too near the $5 limit: at $4 in an hour the quarterly questions stop, at $4.50 the yearly one too, and the autopilot goes on alone.
      - *The model thinks while the player plays;* the game never waits. If an answer is late, his city waits and catches up (years play in seconds). If the model can't be reached, the autopilot goes on and no moves are made.
    - **The long test game, model against model** (25 December, `duel/long1`, 12 game years, $4.06). *Only the first 9 years and 3 months count:* from January 188 BC the claude account's usage limit answered instead of the model (58 of 154 questions).
      - *Works:* no crash, all 18 checks of men and money right, both cities grew (player 6,989 to 8,174 people, opponent 5,372 to 6,766), about $1.2 a real hour for the opponent.
      - *Fails as an opponent:* no attack and no trade move from either side, only spies (11 and 7). Reasons repeat: "has done me no harm", 96 men behind towers against his 48 to 96, empty granaries, shrinking treasury. Nothing in the game gives either a reason to act against the other. The levers work, the motive is missing.
      - *Next, proposal, waits for Patrik:* a goal and an end, so that the two want something only one can have. Then the same game again. Not checked: fighting with real models; the random-order games where the player's city collapsed (cause not separated).
    - **Decided by Patrik, 25 December: "Each city yes - and let me affect trade as well".** Details below are the planner's, open to change:
      - (l) *A city can be taken, both ways.* The attackers take it when they stand at the senate (without a senate: the forum, else the middle of the city) for 16 days with no soldier of the defender fit to fight in the city. Taken = the governor there has lost; the city is loyal to the winner. The player can play on in his own city; if his own is taken, the game's own way of losing a city, and he can load an earlier save. A beaten attack that doesn't take the city costs what it costs today.
        **(l) done** 25 December (FORK.md "11.6z l", the rule changed in "11.6z n"): the player's real 96 take his city (35 at home) on both routes; an equal force doesn't. His city has no senate, so its forums count. Legions at home that nobody orders no longer save a city.
      - (m) *The player's trade moves:* the same two as the opponent's, same prices, doubling and two months' notice: squeeze one good or block one route of the opponent's city, from the empire map. It works in his real file, and he hears of it like the player does.
        **(m) done** 25 December (FORK.md "11.6z m"; its list of goods put right in "11.6z n").
      - (n) *Both models are told the goal as a rule of the game,* the same words for both, no urging; then the long test game again, same saves, 12 years, at most $7. Marks: at least one attack and one trade move from each side with a reason that fits; attacks not every year; neither city taken in the first two years; the player would notice something at least every 12 months.
        **(n) built** 25 December (FORK.md "11.6z n"): the goal for both, a pause when a model doesn't answer, a model for each chair. Missing: the long test game itself. Open for it: the fake player who attacked at once took the city after 8 months, so "neither city taken in the first two years" may fail.
    - **The long test game with the goal** (25 December, `duel/long2`, Opus in both chairs, 142 months until the $7 limit, $6.91). No crash, no unusable answer, all 55 checks of men and money right; the opponent cost $1.53 a real hour.
      - *Trade war: yes.* Opponent 9 moves (4 blockades, 5 squeezes, the player's weapons at Capua), player 4 squeezes, partly named as the answer to his. The player gets 2 to 6 letters a year, longest silence 9 months (mark 12: met). Spies 20 and 22.
      - *War: no.* No attack in 12 years (mark missed). At the start he has 35 to 48 men against 87 to 96, and the player waits for his spy; after three years both stand at 96, and from then on both say every time that equal numbers behind towers would fail. By our own table that is true. A stalemate by the rules, not timid models.
      - *Player's city:* quality 59.6 to 49.5, falling in the last two years; the opponent's 49.4 to 69.3. Cause not looked into.
      - *Next: break the stalemate,* waits for Patrik.
    - **Both ways out of the stalemate investigated** (Patrik, 25 December: "Investigate both"). Nothing built; 108 different battles with the check tool, partly in a throwaway copy with a raid mode (not in the repo). Save-to-save chance not measured: one run for each case.
      - *Raid on the senate or forum: does nothing.* 32 to 96 men against 96 at home never had 8 men there for a day (his city, both routes); they lose two thirds.
      - *Raid on a store: works at equal armies.* Group sent to one warehouse, 8 or more men there for 8 days, then counted. **His city,** store 86 to 94 tiles from the nearest fort: 48 men lose 0 to 1 while nobody is ordered out and 1 to 5 when all 96 march at once; worth 924 or 3,180 Dn. **Player's city,** stores 14 to 16 tiles from a fort: 48 men lose 14 to 25 and get 4,155 to 5,120 Dn, one run in six wiped out; 64 to 73 of the 96 defenders are left. 16 men are wiped out there, and in his city, once his men march, get only the poor store. Its far store (79 tiles from a fort) is a trap: the way there passes the defenders, 48 of 48 lost.
      - *What there is to take:* goods in store are worth about 12,000 Dn in his city and 36,000 in the player's; the treasuries were 20,000 and 1,700. So goods, not coin.
      - *Why it could end the stalemate (inferred, not played):* 48 men away leave 48 at home for half a year or more, and 96 men take a city with 35 to 64 at home in 3 of 4 runs (80 men in 1 of 4).
      - *To settle when building:* how much men can carry (proposal: one load for two men, so 48 men 24 loads); that stores and not only the senate need guarding must be said to both models; his defence is off during a visit, so he would lose his far stores for nothing; the march out was not measured.
      - *Bigger armies, 4 more forts:* 160 against 96 takes the city on one route of two (100 and 97 lost), 144 and 128 on neither. The great temple of Mars is allowed and has room in both cities. It needs 32 timber, 28 marble, 20 stone, 20 concrete, 28 bricks. In the player's city marble and bricks are in store: about 5,000 Dn, and 4,000 for the forts. In his all must be bought: about 18,000 Dn, and the forts. Concrete can't be bought, only made from sand; not in either sum. Both once at 160: the same stalemate, not tested (no save has ten forts).
      - *Work:* the autopilot and the governor's orders know no monuments and no concrete at all, so he could not build it today. The raid needs one new order and one rule in code that exists.
      - *Proposal:* raids first, for both sides; the temple later as the player's long goal.
    - **(o) Raids on stores, both sides** (Patrik, 25 December: "yes, build the warehouse raids and run the long game again"). The temple waits. The rule, the same both ways:
      - An army is sent either to take the city or to raid. It marches, arrives and comes home as today, with the same months and the same losses.
      - Raiders go to one warehouse with goods. When 8 or more have stood there for 8 days, they load up and go home. In a battle the player commands himself, any warehouse his men hold like that is robbed.
      - They carry one load for every two men left standing at the store. The goods leave that warehouse for real, and those that get home go into the sender's warehouses, as far as there is room; the rest is lost.
      - The city that is raided may answer: its legions at home march to the store by a fixed rule when nobody commands them. The player commands his own when he plays.
        Changed by Patrik the same day ("Just a numbers game is too weak ... just defend best effort with what you have - it's not so costly to retrain"): no head count decides whether they go. All fit legions at home answer every raid, however few they are. Strength (men, kind, training, health, morale) is compared only where a choice needs it, such as which store to answer when two are raided.
      - Both models get "raid" as a move beside "attack", with the same neutral words, incl. that stores far from the forts are open to raids and that men away don't defend at home. A letter in Caesar III's manner tells both sides what was taken.
      - *Marks:* goods taken = goods missing there, and arrive at home or are named as lost, both ways; 48 raiders against 96 at home in quick battles near the measured figures; with the setting off, games byte-identical. Then the long game, with the question: do armies march, and does a raid open the way to a city?
      - *Built, 25 December* (FORK.md "11.6z o"). Goods add up in the raids where the men were led and in one fake duel; off is byte-identical. All fit legions set out as soon as raiders are in the city, however few: with 32 or 96 at home 48 raiders got nothing from the player's city, with 16 they got 4 and 17 loads; from his city 0 to 12, since the way is long (one run each). Confirmed by the planner: "at the store" is within 6 tiles, and attackers don't break the warehouse they rob.
    - **(o) built (80c774f90, 2ed58b78f, 1d79b05fb; FORK.md "11.6z o") and played, 25 December.**
      - *Long game with raids, `duel/long3`:* 136 months, stopped at the $7 limit ($6.93). **No attack, no raid by either side.** Trade moves 3 / 8, spies 16 / 21, both sides at 96 men. 12 of 124 small answers name a raid in their reason; 11 decline it because 96 stand against 96 and marching would bare the own city, one wants a spy first. Raids alone don't end the stalemate.
      - *One raid triggered (Patrik: "Can you trigger a raid half way?"), `duel/raid1`:* the same game copied at month 63; once, his model was offered nothing but a raid (throwaway scripts, not in the repo); free play afterwards to month 97, $1.69. He sent 16 horsemen and kept 80 home. All 16 fell, 0 loads taken. But the player's city fell from 7,369 people (Apr 192) to 3,808 (Jul 192) and 3,689 (Oct 190), quality 63.8 to 18.6, treasury 5,380 to -7,675. Without the raid (long3) it stood at 7,300 to 7,700 people. One run.
      - *Why, measured:* 32 buildings were put back the month of the raid; 83 houses then lost their water; coverage 100% before, 96% two months after the raid began, 71% from month 72 to the end; nobody jobless, a reservoir and two fountains refused when built anew. *Inferred, not proven:* a cut aqueduct; `look ruins` lists buildings only and no autopilot code mentions aqueducts. It would hit his city the same way.
      - *So:* the harm of a raid is what is broken, not what is stolen, and neither model is told that. No one struck back: the player was in debt and trusted an old report of 96 men; the opponent never raided again.
      - *Proposal, waits for Patrik:* (1) prove the cause, then the water supply is repaired like buildings, for both cities; (2) one neutral sentence in the rules for both models on what attackers break; (3) again from month 63 with free choice. If still nobody marches: a lasting advantage that is earned (better troops first).
    - **(p) COMBAT SESSION, the brief** (Patrik, 25 December: "I think we need a focused session on improving combat - plan it"). Not started; waits for his yes. Replaces the proposal under (o).
      - *Fun hypothesis:* a battle is decided by what you built and how you lead, not by the head count; so both sides have a reason to march and a reason to be careful.
      - *What Patrik decides that he couldn't before:* which troops to raise for the war, how each group stands in the enemy's city, when to stand, charge or pull back, what to guard at home.
      - *Read in the code, 25 December:*
        - The armies are not equal. The player has 48 legionaries, he has 48 infantry, the other 48 are the same kinds. A hit between a charging infantryman and a legionary standing in column, face to face: 3 one way (150 health), 13 the other (110 health). Both models still wrote "man for man", since nothing tells them.
        - Training (academy) raises the highest morale by 10, and at 20 or less a legion flees. By the formula, from full morale: untrained infantry breaks when 8 of 16 have fallen, trained 9, legionaries 10, trained legionaries 11; the best food adds up to 15 morale. Other groups that break cost morale too; not counted here, not played.
        - Attackers commanded in the other's city can be sent to a place, but there is no order for how they stand (no layout order in `attack.c`).
        - A soldier needs 10 blows for any building and 200 for a wall. So 16 men break 30 buildings on the way (o).
        - His defence stands in a line by fixed rules; his attack only walks to its target, without tactics.
        - Every battle figure so far is one run; how much chance matters is unknown.
      - *Changed by Patrik, 25 December:* "you have to study how a player micro manages their soldiers during both defense and offense", and a governor may know that troops are away only from "a spy of theirs succeeding". The study is `tools/agent/COMBAT.md`; the order below follows it.
      - *In, in this order:*
        1. **The bench, and which moves pay here.** Each tactic of the study played by a script against today's rules, before any clever rules are written: the standing line; throwers who step back; horsemen from behind; one end first; out before breaking; bait; arriving together; charge from afar. Several starts each. What gains nothing on the bench isn't built.
           - [x] Done 25 December (`battles.py`, FORK.md "11.6z p1", table in COMBAT.md). Pays for legions: the standing line, throwers behind it, one end first when walking in. Not shown: stepping back, going
             round, going home. Costs: throwers in front, bait. Equal armies are not even. (p2) Attackers now strike a neighbour while they stand, as at home: hardly any change, legions still win. What is left is that attackers chase after the first blow (a guess).
           - **Done, 25 December (7ea06059a, FORK.md "11.6z p1", figures in COMBAT.md).** 96 against 96, same kinds, open ground, 8 starts on each of two maps. *Pays for the defender:* a line that stands and stays; throwers behind it; one end first when he must walk in; together (one map). *Costs him:* bait, throwers in front, charging out of the line. *Not shown:* throwers who step back, horsemen round the back, home before they break. *Attackers:* never win, whatever the move.
           - *First cause given, wrong:* soldiers at home who stand strike whoever is beside them, soldiers abroad didn't. That difference was real and is gone (Patrik: "Yes but don't run the full test"; bb72a3b6d, FORK.md "11.6z p2"), but it changed almost nothing: 64 small battles, equal armies walking in 6/0/2 and 5/0/3 as before; against a standing line attackers lose 4 of 4 on both maps whether they walk in, ride round, take one end first or bait. The test rule that won 16 of 16 let them strike on the march too.
           - *Now suspected, not proven:* after the first blow soldiers abroad leave their group and chase one by one, while soldiers at home go back to their place in the line. In 8 battles the attackers struck a neighbour 119 times, the legions 466.
           - *Seen in the pictures and in the trace of the same battles (start 0):* on M the attackers' horsemen (no flag, red as the legions') halt 11 tiles from the line on day 7 and don't fight until about day 13, when their heavy troops have fallen. On V they fight from day 7, and the attackers lose all the same (34 against 83). So holding back is not the whole cause.
           - **One legion against one, in line (Patrik's simpler test, 695a7c59a, FORK.md "11.6z p3"):** 16 legionaries a side, 16 starts. Both walk 9 to 7, even. The legion at home stands: 16 to 0. The attackers stand: they lose 4 to 12, though it should be the mirror. Two differences make it, counted by switching them equal on the bench: standing attackers don't get the bonus for holding formation (12 damage a blow against 8), and after the first fight they leave their places to chase. One alone doesn't help (2 and 6 wins of 16), both together 16 to 0, the mirror. Also: only the legion throws javelins, and in line they cost it more than they give (8 men lost with, 0 without). Not explained: 7 to 10 hits a battle in the count.
           - **Same line rules abroad as at home: built** (Patrik: "yes, same line rules abroad as at home"; fe0887260, FORK.md "11.6z p4"). Won/lost/undecided for the legions, before and after. Duel, attackers stand: 12/4/0, now 2/14/0, nearly the mirror of 16/0. 96 against 96, attackers stand: 4/0/0 and 0/1/3, now 0/4/0 and 0/2/2 (4 starts a map). Both walk: about as before. Cause of the missing bonus: half the men kept their walking direction after arriving, so the group never counted as standing. In play attacking groups always stand in column; javelins and the double line need the formation buttons of step 4.
           - *96 against 48 by route 1, looked into (5c7cadad7): luck of the start, not our rules.* Five starts each: taken 2 of 5 with neither rule, 4 of 5 with the strike rule, 4 of 5 with both. The failed runs weren't beaten: the check stops after four months, with 58 to 61 attackers alive. Lesson: one run proves nothing about a conquest; use five starts.
           - *Found on the way, not changed:* a city without a senate is taken at the forum nearest the middle of the houses, and with two forums that place can jump during the fight (Valentia: 28 tiles). A player couldn't understand that. Small repair when conquest is touched next: the place is chosen once for each attack. A rule of play, so on Patrik's yes.
           - **Flat field tests, before anything more is built** (Patrik, 25 December: "if we start changing how attacker and defender rules work it might get unbalanced or we get other strange effects, what if no one attacks?"; "keep it simple initially on a flat field"). Designed, not run; waits for his yes. **No rule of battle changes until all four are read**; buttons, the forum repair and the captains wait too.
             - *The thought:* a battle is worth playing when every good move has an answer. A line stops a frontal attack; something must beat a standing line (throwers, a blow in the back, more men), and something must beat that (horsemen on throwers, a line against horsemen). If standing beats everything, nobody attacks.
             - *Same for all:* groups of 16, open field, same training, food and morale, 16 starts, free, seconds a table. Every case also with home and abroad swapped: if the result changes with the side, it is a rule and not a tactic. 7 to 9 wins of 16 is even, 13 or more is clear, between is "leaning".

               | Test | Field | Question | Healthy | Warning |
               | --- | --- | --- | --- | --- |
               | F1 Formation | 1 against 1, legionaries: column and double line, each standing and walking in | is one formation always best? does standing always win? | each has a use | one wins against all |
               | F2 Kinds | 1 against 1: legionaries, infantry, horsemen, javelins, archers, each against each, both walk in | who beats whom? | everyone beats someone and loses to someone | one kind beats all |
               | F3 Break a line | 2 against 2: two legionary groups stand; the other side comes (a) from the front, (b) one in front, horsemen in the back, (c) one in front, archers shooting first | can equal numbers break a standing line? | one way wins about half | none does: a stand-off |
               | F4 Numbers and a reason | 16 stand; 16, 24, 32 or 48 come. Then: a side stands on a spot the other must win back within 8 days, as at a robbed store | how many more men does an attack need? who has to move? | about even at one and a half to two times; the spot makes the other side come | three times isn't enough, or nobody moves |

             - *F1 is played under both rule sets,* with and without the line rule abroad (11.6z p4), so that we see what our own change did to the balance.
             - *Order:* F1 and F2 first, one short report with pictures; F3 and F4 only after that, changed by what the first two show.
             - **F1 and F2 run, 25 December (3d78ae287, FORK.md "11.6z p5").** *F1:* who stands hardly ever loses: 89 won, 2 lost, 37 undecided of 128. Without the line rule abroad standing won 64 of 64 at home and 18 of 64 abroad, none undecided. **Patrik's worry was right: the line rule made stand-offs,** 31 of 64 attacks on a standing legion. Seen in a picture: 15 against 4 men, two tiles apart, neither moves. Likely cause (code, not tried): soldiers abroad who are ordered onto an enemy stop at the nearest free place in front of him and hold it, while a legion at home walks on into him. So it isn't yet the rule at home. Column or line: neither is best in every pair.
             - *F2:* a ladder, no circle: legionaries beat all, then horsemen, infantry, archers, javelins. Home beats abroad for equal kinds: infantry 16 to 0, probably because it walks slower abroad (guess). One group against one, all in column; price and mixed groups not in it.
             - *A fault in our bench, repaired:* part of the attackers walked the wrong way for the first day. It is in all bench figures of p1 to p4 where attackers walk, also "which moves pay" with 96 men. The duels came out the same when rerun, the big battles have not been rerun: count them as provisional.
             - **Line rule finished, and F3** (Patrik: "yes, finish the line rule and run test 3"; fc5a89db5, 02d69866c, FORK.md "11.6z p6"). An order onto an enemy now leads into him. Stand-offs in F1 37, now 12 of 192. Standing against walking: 115 won, 2 lost, 11 undecided of 128, the same at home and abroad. *Side effect:* conquest by route 1 is slower: 0 of 5 within the check's four months (before 4 of 5), 5 of 5 with seven months; route 0 5 of 5.
             - *F3, two groups against two standing legions, equal numbers:* a **line** is broken by archers and then a legion, 32 of 32; two legions in front win 9 of 32; horsemen in the back 0 of 32. A **column** is never broken, 0 of 96: arrows do 1 damage to it. So there is one real answer (archers against a line), and one answer to that (column). Nothing answers the column. The defenders did nothing but stand.
             - *Meaning (a thought, not tested):* on a flat field with equal numbers a column of legionaries is the end of all tactics. The reason to march must then come from outside the field: more men, a store or place the other must win back, or soldiers who are away, known by a spy. Whoever stands on the store first has the column's advantage.
             - **Battles Patrik leads himself** ("I think I would have to play some example battles like this myself"; "Do one with me as attacker and one as defender"; a53cd3fb6, FORK.md "11.6z p7"): `tools/play/battle.sh 1` defend (red, all controls), `2` attack (blue, the invader's controls), 3 to 5 extra. His orders are logged in `~/.local/share/c3-gov/battles-played/`. Tried without a window only. *Next:* he plays 1 and 2; read the logs and his words, compare with the scripts, then decide on F4, the buttons abroad and the captains.
             - **Played, 25 December, one battle each, read from the logs (his words still to come).** *1 Defend: won in 15 days, 20 men left against 3.* Both legions in line and turned to the enemy; when the archers had stopped to shoot, one legion charged them (two men lost on the way), the other stood in line in front of his legion, and at the end the first turned on that legion's side. Defenders who only stood lost this 32 of 32 (F3). *2 Attack: decided for him on day 43, 11 archers left, both red legions broken;* no result was shown (fault in our end check, being repaired), so he closed it on day 63. His legion walked in at nearly the same time as the archers began to shoot and was gone on day 19; the archers did the rest alone from 4 to 5 tiles, against a line that never moved.
             - *What it says:* archers have an answer, a charge with one group while another holds. The script is too passive on both sides: his legion watched its archers fall for five days, and his line let itself be shot by 11 archers four tiles away. That is the first thing a captain must do better, before any choice of plans.
             - **His words after battle 2: "i need parity in controls as the invader."** So step 4 (the player's hand) comes now, before the captains: military sidebar, formations, mop up, home for one group, standards, hotkeys, the same abroad as at home. Controls only, no rule of battle. **Built, 25 December (4c2a37ab7, FORK.md "11.6z p8")**, tried offscreen in battle 2 and in his city. He plays battle 2 again.
             - *Battle 2 again, with full controls (log 21-53-44):* closed by him on day 22, 30 men against 21, before the hand-to-hand fight. Both groups in line, archers behind the legion, 8 tiles from the enemy line; they shot from day 9 and lost nobody. The legion went two tiles closer, lost two men (javelins, a guess), and was drawn back out of reach. The enemy stood and was shot. Why he stopped: to be asked.
             - **Points 1 and 2 approved by Patrik ("Yes, build two"), 3 and 4 not: a defence that reacts** (from the other planner session, which Patrik asked to "think about how to make defense reactive"; fits what his two battles showed). The line stays the plan; several times a day the captain checks, using only a player's orders, no rule of battle changed:
               1. Shot at: stand in column; if one legion holds the enemy's heavy group, another charges the throwers.
               2. A legion near breaking: out, and another closes the gap.
               3. Enemy at the side or back: a free legion turns to face him.
               4. Throwers without cover: the horsemen go.
               Against bait: only a legion that isn't needed to hold leaves, a short way, and comes back; an order stands a while so that he doesn't dither.
               *Smallest try:* 1 and 2 only, on the bench against F3's attacks (archers first; two legions in front), several starts, sides swapped, against the same defence without them. Then Patrik attacks it in battle 2.
             - **11.6z p9, handed over half done (25 December, 22:10).** Patrik develops it in the session "Combat session planning"; the session before is out of the code. He stopped the worker; nothing is committed.
               *In the working copy, not committed:* `src/fork/react.c/.h`, `react_choose.c`, `test/fork/test_react.c`, and changes in `defence.c`, `battlebench.c`, `playbattle.c`, `attackcheck.c`, `features.c/.h`, `battles.py` (`react`), `battle.sh`
               (`2 old` = the passive defender), `cmake/fork.cmake`, `test/fork/`. It builds and the unit tests pass; no result of a comparison battle is known. `build/augustus` holds this unfinished code.
               *Rules:* orders only that a player has, no bonus, no rule of battle; he sees what a player sees; about 4 looks a day, an order stands about a day; a charge goes a bounded way and comes back; own setting `opponent_reacts`, on when `opponent` is on; Patrik's
               own legions in play are never led by it. Column protects legionaries from arrows, not infantry as far as read (check `missile.c`), and his own city has infantry.
               *Left, 1 the test:* `battles.py react`, 8 starts, both cities: passive, with 1, with both; attacks: archers then a legion, two heavies, horsemen behind, archers alone, as Patrik did, bait. Clear = 7 or 8 of 8. See that ordered moves really happen
               before believing "no gain", and how often a group near breaking gets away (men in a fight ignore orders). One round of repair, no tuning until he wins.
               *Left, 2 the checks:* `formation` and `break` as before with the passive defender; Valentia two years byte-identical with the setting off; conquest 96 against 48 on both routes, five starts each, limit seven months (can his city still be taken?); one raid in each
               city; battle 2 to its end offscreen. Then FORK.md "11.6z p9", one commit, push, and Patrik plays `battle.sh 2` against `battle.sh 2 old`.
             - **p9 measured, 26 December (`battles.py react`, 8 starts, one minute; the work is back in the session before, "Continue here"; Patrik: "15-20 is too long", so tasks of at most 5 minutes).** Defenders won/lost/undecided, passive against reaction 1:
               legionaries: archers then a legion 0/8/0 to 8/0/0; archers alone 0/8/0 to 8/0/0; as Patrik did 0/8/0 to 5/0/3. Infantry: 0/8/0 to 6/2/0; 0/8/0 to 8/0/0; as Patrik did 0/8/0 both. No throwers (heavies in front, horsemen behind): the same. Every charge
               reached the throwers. Bait: javelins draw a group 7 to 8 tiles out, no battle lost by it; horsemen draw nobody.
               *Reaction 2 doesn't help:* with both against 1 alone: 5/0/3 to 3/2/3 and 6/2/0 to 5/3/0 (legionaries), 8/0/0 to 4/0/4 and 6/2/0 to 7/0/1 (infantry). Proposed: keep 1, cut 2.
               *Not checked:* his city's conquest, raids, battle 2 to its end, Valentia with the setting off. Code still not committed.
             - **Tactics to try next (Patrik, 26 December: "I like these small tests - let's think about more tactics to develop - always show screens when test finish").** One tactic a test, 8 starts, about a minute to run, at most 5 minutes with the building, 2 to 4 pictures to him
               every time (`battles.py --case A/B --trace N --ground own --pictures DIR`). Orders of a player only. Proposal, he picks; the figure is why it is worth a test:
               1. *Turn to face* who comes round the side or back (defender; infantry loses 7 of 8 to horsemen behind).
               2. *Two on one:* one group holds, the free one goes into the side of the same enemy (both; Patrik won battle 1 so; two heavies in front beat or lose at random now).
               3. *Out of reach:* infantry that can't get at guarded archers steps back out of their 12 tiles, so that the attacker must come (defender; "as Patrik did" 0 of 8).
               4. *Lure and ambush:* javelins draw a group out (7 to 8 tiles, measured), a legion standing in line waits there (attacker; the answer to the charge).
               5. *Guarded archers:* legion in line in front, archers behind (attacker; Patrik's own; the scripts of the opponent when he attacks).
               What we look for: tactics that beat each other in a ring (4 and 5 beat the charge, 3 beats 5?, the charge beats 3?), since choosing and guessing need that. The question marks are guesses.
             - **Narrowed (Patrik, 26 December: "Sure about the 5? Let's narrow it to bows infantry and horses").** The five above wait. Only archers, infantry and horsemen, one group of 16 each, 16 starts on two maps, sides swapped, 24 s: horsemen beat infantry who walk in 63 of 64, and archers 64 of 64;
               infantry who walk in beat archers 62 of 64; archers who may shoot beat infantry who only stand 26 of 32, 6 undecided, none lost. Infantry who stand hold horsemen off best, still not enough: in column 18 won, 44 lost, 2 undecided; in a double line 22 to 42.
               *So:* nothing beats horsemen one against one, no ring yet. *Next question, one test:* do infantry who stand and archers behind them stop horsemen (two groups against two: horsemen + horsemen, and horsemen + infantry)? Needs a small addition to the bench.
             - **Horsemen against infantry (Patrik: "infantry is typically really strong"; he is right).** The "infantry" above is the light auxiliary (110 health, attack 8, defence 1); the legionary (150, 10, 2, and +5 defence in a standing column) is the strong one. 16 against 16, 16 starts, two maps:
               legionaries standing in column beat horsemen (120, 8, 0, +4 when charging) 64 of 64, losing 0 to 1 when they are the defenders; in line 32 of 32; walking in 60 of 64. Light infantry: standing in column 18 of 64, walking 1 of 64, charging from standing 0 of 32,
               standing without the formation's bonus 0 of 32. Archers against legionaries who only stand: in column nobody wins (32 undecided, 2 to 4 men lost), in line archers win 24 of 32, 8 undecided.
               *Tests designed, he picks:* (a) numbers: 16 legionaries against 24, 32 and 48 horsemen, light infantry with 24 against 16; (b) horsemen into the back of a legion that already fights; two groups against two, the same kinds from the front as the control (with legionaries
               the horsemen behind lost 8 of 8, with light infantry they won 7 of 8, p9's passive rows); (c) light infantry with archers behind against horsemen; (d) archers and horsemen together against legionaries: does the threat of archers bring them out of the column?
             - **Movement, read from the code (Patrik: "Mobility is important but har to test - how is movement scripted ?").** A tile takes 15 steps, a day has 50 ticks; steps a tick: legionaries 1, archers 1.25, light infantry 1.5, javelins 2, horsemen 3. So 3.3, 4.2, 5, 6.7 and 10 tiles a day. Men in a fight ignore orders, so
               speed only counts before contact. In the bench a script looks 4 times a day and orders a group to a tile, near the nearest enemy; no script uses speed on purpose except the ride round the back and the bait.
               *Found:* `fork_attack_move` (attack.c) has no case for light infantry, so abroad it walks at 1 instead of 1.5. This explains "home beats abroad" for infantry (guess until measured). Not repaired, waits for his yes: the same rules abroad as at home, but figures move.
               *Mobility tests designed:* (a) who gets there: archers shoot from 12 tiles, how many men are lost before legionaries, light infantry, horsemen reach them; (b) hit where he isn't: horsemen feint at one end, the slow line follows, they strike the other; (c) pull back in time: horsemen
               who leave before contact, and come back when the legion has turned its side.
             - **An LLM reads the field (Patrik, 26 December: attacker scripted, "llm defender reads this visually and chooses an attack plan"; the infantry's speed abroad stays as it is).** First try without new code: 5 scripted attacks, two maps, two screenshots each (days 2 and 5) and the rules of the soldiers, no
               results; it chooses 1 of 4 plans; Opus 5.5 at low effort, 20 questions, 27 s, 0.7 dollars at list price. Every plan was played 8 times against every attack. *Seeing:* archers and horsemen recognised every time, his intention right in 18 of 20; wrong only with two infantry groups among trees, taken for possible archers.
               *Choosing:* won/lost/undecided in percent: the model 58/15/28, "both attack" always 82/18/0, "one charges the shooters" always 68/26/6, column always 35/35/30, line always 24/74/2. So it sees well and chooses too carefully: with legionaries it takes the column against archers (no loss, no win).
               With his own example (archers behind infantry): column twice with legionaries (undecided 8 of 8), with light infantry one charges (lost 8 of 8) and both attack (won 8 of 8).
               *Not tested:* a battle it leads live; the choice was made on day 5, the plans in the table run from day 0. Scripts, pictures and answers: `~/.local/share/c3-gov/attack/bench/see/`. *Next, proposed:* the same questions with a short memory of earlier battles (what he did, what I did, how it ended).
             - **Patrik against a model, built 26 December (d50d7e0dd, FORK.md "11.6z p10"):** `battle.sh 2 llm`. Opus 5.5 leads red: a picture and its own groups every 4 days (16 s), at most 8 looks, answers in 4 to 7 s, orders of a player for each group; the game never waits. Three trials against the scripted blue: won all
               (days 13 to 15, 17 to 22 men left against 4), one legion on each enemy group from the first look; 7 to 10 cents a battle at list price. Not known: how it meets a player who changes his plan. The reaction code (p9) is committed; played battles use reaction 1 only, his city still both; conquest, raids and Valentia with
               the setting off are not checked.
             - **Patrik's first battle against the model (26 December, log 08-39-13): "he won easily", day 17, 19 men against 5.** The model put both legions in column at once (day 3), one at the legionaries, one at the archers, and kept to it; it read him rightly each time. He stood in line at his start with the archers behind the legion; his arrows killed
               about one man before contact on day 9. *Mostly the match, not the mind:* two legions against one legion and archers, and arrows do next to nothing to a column (bench: "both attack" won 8 of 8 against archers behind infantry). *Proposed:* equal armies, battle 5 (legionaries, horsemen, archers each) with the model
               leading the other side; and the model's pictures kept after a battle (they are deleted now).
             - **The same 20 pictures to Haiku 5.5 (26 December, low effort): plans won/lost/undecided 55/19/26 percent against Opus 5.5's 58/15/28, for $0.023 against $0.69 at list price (30 times less).** Few questions: the difference in plans is within chance. *It sees worse:* one group of archers counted as two (4 of 4), infantry taken for archers in 2 of 4
               (Opus was unsure there too); archers and horsemen that were there were always seen. Not faster: about 5.6 s an answer. *Not tested:* Haiku leading live. `see/ask_haiku.py`, `answers-haiku.json`, `compare.py`.
             - **After Patrik played it (26 December): "Haiku was fine".** What bothered him was seeing the enemy's orders: p15 (flags stand with his men) and p16 (no legion window for them). Then "during offense we should not have any city controls": p17, sidebar,
               menus, keys, advisors and building windows shut in battle 2 and in the opponent's city (FORK.md). Overlays stay ("visuals are fine"). *Open:* the empire map in his city still draws an empty trade panel; "identical log" checks of battle 2 hold only with a fixed clock,
               on the real clock the scripted orders can land a tick apart.
    - **(q) The opponent on Patrik's Claude account** (26 December: "back to powering the opponents city building and decisions using my Claude account").
      - *Built (e323bbd03, FORK.md "11.6z q1"):* `tools/play/opponent.sh [haiku|sonnet|opus]`, `again` goes on. Sign-in only, Haiku by default, a pause of 15 minutes when usage is out, a report afterwards.
      - *Same 8 saved questions:* Haiku and Sonnet 5.6 all usable; list price yearly/quarterly Haiku $0.0036/$0.0010, Sonnet $0.061/$0.019, Opus (long3) $0.113/$0.036.
      - *His city four years (Jan 48 BC), people:* alone 7,129; Haiku 7,286 and 7,193; Sonnet 7,314 and 6,983; Opus 7,190. No clear difference, few runs (`account/years.py`). So a yearly plan doesn't make the city better than the autopilot, whichever model.
      - *Real game, 16 months, Haiku:* 8 questions, $0.012; 9 of 17 orders carried out, farms and an academy refused for lack of room and asked for again. **Open:** he sees no map. *Proposal:* a picture of his city and a list of free plots in the yearly question; mark: at least 8 of 10 orders carried out.
      - *Open:* no Mac yet (saves not in c3-data, `flock` and `realpath -m`); nobody has played it; share of the plan's usage an hour not measured.
      - **15 years without war** (Patrik: "First see how he can maintain a city or even grow it in a longer test"; Valentia from 5,451 people, 5 games with Haiku's yearly plan, autopilot alone gives the same game twice; `account/years15.py`, no quarterly moves, so no money spent on the player):

        | | People, highest | People, year 15 | House level | Prosperity | Treasury (21,123 at the start) |
        | --- | --- | --- | --- | --- | --- |
        | alone | 7,642 | 6,898 | 6.3 | 35 | 583 |
        | Haiku, 5 games | 7,884 to 8,184 | 6,828 to 8,095, mean 7,483 | 7.2 to 8.3 | 37 to 47 | 1,120 to 4,026 |

        *Holds, doesn't keep growing:* no collapse (largest fall in 12 months 7.3%), growth for 6 to 9 years, one game of five still at its peak at the end, the others 4 to 17% below. *Why:* exports fall from about 9,000 Dn a year to 2,000 to 4,000, wages stay about 9,000, food is at 0 to 1 months all the time.
        He answers late and with tax (7 to 12-16%). Of 520 orders 63% are services, 12% food or income; 356 (68%) were carried out. $0.04 a game.
        *Seen in the question:* he gets last year's books only, nothing that shows a trend. *Cause of the falling exports not looked for.* *Proposal:* a table of the last years (people, exports, net, food) and free plots in the yearly question, then the same test; mark: year 15 not under the peak by more than 5% in 4 of 5 games, treasury over 5,000.
        **Against the directed game of 23 December (11.6t), Patrik's question "was that not haiku?":** no, that was Opus 5.6. Same city and start, so comparable. Quality (people x level / 1000, 12 months) in years 4 / 6 / 10: Opus then 73.7 / 89.8 / 89.5, Haiku now 63 to 66 / 65 to 69 / 67 to 69, alone now 61.9 / 66.6 / 57.2.
        *What Opus did then and nobody can do in today's question:* three whole towns in the first three years from block layouts, looks at the map and repairs in the same decision, 31,500 Dn of the governor's savings, the playbook. Today: one question without a look, 12 single orders, no savings (`donate` is taken out of his menu).
        With today's one question Opus was no better than Haiku over four years (one game). So the method probably matters more than the model; *not separated.* **Next, proposal:** Haiku the old way, ten years, one game (about $0.15 by the price ratio, a guess); it shows which of the two it was. The table of years and free plots wait for that.
        **Rule (Patrik, 26 December: "Using savings is a no no - you have to expand trade first").** The opponent never uses the governor's savings, and widens trade before he builds. So the 90 of 23 December is not a fair mark: 31,500 Dn of it were savings.
        *Ceiling of trade in Valentia, read from the empire map:* all three routes are open; pottery 40, oil 25, wine 25, olives 25, fish 15, wheat 15 a year at today's prices are about 16,400 Dn; he sells for 8,500, later 2,000 to 4,000.
        **Haiku with the Opus process, played** (Patrik: "let's try haiku with opus process"; tools, towns, playbook and start of 11.6t, savings refused by the tool, trade first; `~/.local/share/c3-runs/haiku-trade`, one game, 9 minutes):
        quality at the end 62.3 (Opus with savings 88.1; autopilot alone that way, without districts, 47.4; today's one-question Haiku at the same month 57 to 70 by game, best game 67.7), people 8,141, level 7.73, treasury 29,221, prosperity 59 to 44, 16% unemployed, largest fall 4.7%, 0 Dn of savings.
        *Trade:* exports of the ten years about 67,000 Dn against Opus's 49,000, best year 10,916, last 3,832. Pottery hardly left for Carthago; cause not found.
        *Money was never his limit:* 27,600 Dn lay unused on average, never under 19,449. First town in month 40, second in month 85, third never; Opus built three in the first four years. Seven of eight west farms had no road to a granary, seen in month 113. The rule "trade first" may have made him wait.
        So the process alone doesn't make Haiku as good. *Not separated:* model against savings and the rule. **Next, proposal, waits for Patrik:** Opus once more under the same rules (about $4 at list price).
               *Patrik after the equal battles:* "These games were fun!": chasing the bowmen with horses, luring his horses into the infantry; keep him foolable. *His ideas:* the model remembers battles and learns; the whole game through his Claude sign-in (Pro: shares the limits with development; an API key for other players).
             - F4 (defenders in column) waits until then.
             - *Then Patrik chooses:* keep the line rule, soften it or take it back. A stand-off is cured first with a reason to move (raids, trade, food), not with a bonus.
             - *Not covered:* walls, towers, houses, tired armies, wounded who heal, more than two groups a side.
        2. **A captain for the defence** (code, no model): the moves that pay, in the order of the study: meet them early, choose the ground, line, throwers, horsemen round the back, one end first, tired legions out. Looks several times a day, not once. He sees what a player sees on the map and gives only a player's orders. He leads the opponent's legions, and the player's only in a duel.
        3. **A captain for the attack:** gather, pin and go round, throwers at full reach, home before they break. For a raid the fast ones go to the store while the others hold the defenders. The attackers react when shot at, so that bait works on them as on the game's own enemies.
        4. **The player's hand:** abroad the same formation buttons as at home, a way home for a single group, orders while paused tried out. The game's own controls.
        5. **Fair damage:** what cut the water in (o); soldiers break only what blocks them; the autopilot repairs a cut water supply, both cities.
        6. **When a governor marches:** bolder character; he knows of absent troops only from a spy who got through, with the report's age; the warning of an army no longer gives its number, for both sides; the autopilot may send legions when Caesar asks, so that there is something to find. Morale, training and food by the game's own rules, no bonus.
      - *What makes a governor march, asked with the real question of Jan 191 from long3* (the absent troops were written in by hand):
           - 48 answers, four a side for each: today's rules; what each kind of soldier is worth; what raiders break; a deadline after which Caesar picks the better city; fast recruits; all together. **No march in any.** The reason stays "96 match mine".
           - Cause on our side: both governors are told to be "a proud trader, slow to trust". Four answers a side again, marches counted, trader against "an ambitious old soldier who came here to win a province":

             | At his city | Trader | Old soldier |
             | --- | --- | --- |
             | 96 men | 0 of 8 | 0 of 8, trade moves and spies instead |
             | 96 men, and told what each soldier is worth | 0 of 8 | 1 of 8 |
             | 64 men, the rest away for Caesar | 0 of 8 | 8 of 8 |
             | 48 men, the rest away for Caesar | 4 of 8 | not asked |
             | 96 men, and citizens arm at the senate | 0 of 8 | 0 of 8 |
           - One moment of one game; about $1.70 for this round, $1.01 for the first.
      - *Small runs* (Patrik: "Design smaller runs"). Always the smallest that can answer the question; the long game only at the end of the session, on his yes.

        | Run | Answers | Size | Takes | Costs |
        | --- | --- | --- | --- | --- |
        | A. One battle question | who wins, who breaks, what falls | 6 battles at once, no model | seconds; a table about 1 minute | 0 |
        | B. One decision | would a governor march here? | one saved moment, 2 rule sets, both governors, 3 answers each = 12 calls | about 15 s | about $0.30 |
        | C. One war | order, march, battle, way home, what he does next | from a saved moment with an opening, stops 3 months after the men are home, at most 12 months | about 2 minutes | about $0.60 |
        | D. Long game | does it hold for years? | 12 years | 21 minutes | $7 |

        A before B before C. One change at a time. B stops after the first 4 answers if they all agree. C needs a small addition to `duel.py`: start from a kept checkpoint, and stop when the war is over. Kept moments: month 63 of long3 (equal), the same with two legions away for Caesar (opening), the month after the raid (weak). Sizes of C and D from long3: $0.051 and 9 s a month.
      - *Marks:* (1) every move that is built gains on the bench, over several starts. (2) Equal armies, defence led by the captain against today's attack, and attack led by the captain against today's defence: the captain's side wins at least 7 of 10, each way. (3) Captain against captain, equal armies: neither side above 7 of 10. (4) A beaten raid of 16 costs the city under 10% of its people a year later. (5) Setting off: byte-identical. (6) Run B, then C, from the opening: a march by free choice, with a reason that names strength and not only numbers; from the equal moment no blind march of all 96. (7) Patrik plays one battle in each city, about 20 minutes: he can say why he won or lost, and the opponent did at least one thing he would have done himself.
      - *Risks:* attackers win too easily once led well (bench after every step, both directions); path rules make raiders get stuck (smallest prototype: the 16 horsemen of (o), same start); the old rules of the game for invasions by others must not change.
      - *Stops:* after 1 (which moves pay), after 2 and after 3, one short report each. Two steps in a row that miss their mark: stop and rethink.
    - *Planner on (e), 25 December: the test was not fair to him.* The save has room for 96 soldiers but only 35 fit men were at home; three legions were away in one of Caesar's battles. And the player's men fought as Caesar's own soldiers (attack 13, against 10 for a legionary and 8 for infantry). By the game's formula a hit then does 11 against 8. Read in the code, not tried: legionaries who stand still in a column hit for 12 and take 6 from the same enemy, so holding a line should beat marching out.
      Proposal, waits for Patrik: (1) the player's men fight as what they are, legionaries as legionaries, infantry as infantry; (2) his city starts the test with full forts at home; (3) one more try of the rules, now standing in a column in the attackers' way. If that fails too, stop and rethink (guard). His legions may still be away for Caesar in the real game: that is when a spy pays off.
    - *Size, from 11.6x (campaign Valentia, autopilot alone, one run each, people after four years against 5,439 with no raid):* 32 soldiers 4,601, 64 soldiers 4,160, 100 soldiers 1,787, 150 soldiers 0. So about 100 can break him while nobody commands his defence.
    - *Therefore:* the opponent must be able to command his legions in defence too, or he is no mighty opponent.
    - *Winning:* when his city falls, he is beaten and the game says so. What the player gains stays out for now (a loyal city must not be plain money).
  - **Spies** (new to Caesar III: the code has none). *Proposal:* the player pays for a spy from the empire map; some months later a dated letter tells what is really in the opponent's city: soldiers, forts, walls, food in store, what he sells and to whom. A spy can be caught; then the opponent knows who sent him. The opponent may send spies too and otherwise sees only what a neighbour could. Price, months and risk are set in step 1.
  - **Not in this test:** more opponents, loyalty of cities, shared markets, the player closing the opponent's trade routes.
  - **Steps, stop after each:**
    1. *The levers work.* Troops both ways, trade and spies built, with an on/off setting, plus orders for the opponent to send legions and to command them in defence. Built in this order: troops both ways (steps a to f above), trade, spies. Marks: soldiers sent leave his forts and the same number arrives, the survivors come home, and the same holds for the player's; a spy's letter matches the opponent's city; a trade squeeze makes Patrik's city sell at least 25% less of that good that year; with the setting off, games are byte-identical.
    2. *He uses them sensibly.* The model runs Valentia for five years against Lugdunum on the autopilot, about $2 at 11.6t's price a decision. Marks: he uses each lever at least once with a reason that fits what he saw; attacked by 64 soldiers he does better with his defence orders than without; and his own city, when not attacked, loses under 25% of its people within 12 months. Lugdunum's defence can't be judged here, since the autopilot commands no soldiers.
    3. *Patrik plays* one evening, about two hours, 10 to 14 game years, from a grown city. Marks, his to give: he changed what he built or traded because of the opponent at least twice; the moves felt aimed at him, not like random bad luck; he wants to play on. All three: go on. Otherwise tune or cut.
  - *Not known:* whether thought beats chance; if step 3 is fun, the same city with moves drawn at random shows whether the model is needed.
- [ ] 11.7 *Report* against the marks, and ten minutes of watching for Patrik. **Stop.**

## Stage 2: it plays a whole game [ ]

**What Patrik sees:** an empty map becomes a city that wins its mission, like a decent player's. First a trial to see how far it gets today; the plan follows from that.

## Stage 3: it governs with a mind [ ]

**What Patrik sees:** a model sets the direction, explains its choices and learns from one city to the next. Adopted only if it beats the fixed rules; under $5 per real-time hour.

**The aim in Patrik's words (23 December, after 11.6t):** the autopilot runs most of a city; a model directs its development. The player plays against that model: gives it a *profile*, and influences it by *messages*, *trade* or
*invasion*. Because of that influence the model moves its city towards new goals (threatened with an attack, it turns to defence).

| Part | Have | Missing |
| --- | --- | --- |
| Autopilot runs the months | yes | - |
| Model directs once a year | shown once, Valentia (11.6t), $4.26 for ten years | another city; cheaper |
| Profile | tried once by hand (11.6u) | a short text the model gets with each decision |
| Influence | a letter, tried once by hand (11.6u) | messages, trade and attacks reaching the model, and a decision when one arrives, not only yearly |
| Goals it can turn to | homes, jobs, services, money | defence: the autopilot only sets labour priority and builds a tower; forts and walls have no hand |

Shown once (11.6u): a threatening letter made the director refuse in character and build towers, an academy and a weapons store; its main aim stayed food and trade.

Open, for Patrik: how two cities meet in the game (the empire layer and rivals were cut).

## Kept from the old steps 11 and 12, for when a stage needs it

- A yearly budget: expected income less running costs, upkeep of the houses and the reserve; only the rest goes to growth.
- A district starts only when all its stages are paid for and its wages and imports fit the yearly balance. Districts are off (`--no-districts`) until then.
- Growth brings its own jobs: workplaces first while unemployment is high.

## Known gaps

- **Every autopilot game so far ran without the missions' own invasions** (found 24 December): the agent mode clears them when it loads a save (`simulate.c`, "as in an old city"). So "no city lost" says nothing about attacks. Mediolanum has 18 scripted attacks, up to 120 soldiers. Left so while army control is future work.

(drills that fail, one line each, with the reason)

- drill collapse: damage risk 190 on every building gave 58 collapses and 19% of the people lost; no engineers' post was built because the fire/collapse hand is in `hands_off` (bench s1: 14 with one wipe). Decide at step 7.
- drill health: city health 5 cost 26% of the people and the treasury went to -2,397; the health hand only reacts to sickness messages and a clinic was never built. Fix after step 7.
- drill money is inert: Rome's rescue masks debt, so it passes without testing the reserve (same as the old `broke` drill).

## Ideas, not now

- A soldier or two of a legion that stays at home and is left standing at its standard for months disappear without a fight (FORK.md "11.6z h"); cause not known, not checked whether the game without the fork does it too.
- **Tourist counts never start over** (`tourism_modifiers[].count`, `city/finance.c`): they grow every month and survive a load, so entertainment buildings stop earning from tourists the longer the game runs (read in the code, size not measured).
- **Raids and army control** (Patrik, 24 December: future work). Needs an order that moves a legion; until then forts and walls do not save a city and a threat of attack has no fair answer (FORK.md "11.6w", "11.6x").

- Valentia dies in one of nine runs, gods and fires, money in the bank (FORK.md "10.8: Valentia"). Large enough for an item of its own: propose it in the 10.10 report.

- Loading a save changes how a city goes on; which state is not saved is unknown (FORK.md "10.1 S6").
- 8.21 (farms only when granaries are empty) and 8.24 (land of unpaid districts stays open) were reverted on single runs, within what is now known to be noise:
  not shown to be good or bad. Try again only if a step's question needs them.
- One gating buy a quarter turns away most education and entertainment wants (439 "class full" in 9.3; 51 and 32 houses held).

- Drills collapse and health fail (Known gaps); fire, money, food, crime and labour pass without testing much (21 December review).
- The scenarios' time limits are not on any screen yet.
- A district's connector road can run across its own granary site (seen in the 8.23 test: 51 tiles on 400 random maps), so the granary would be refused.

- Valentia: 16-25 collapses and 23-35 fires per 10 years even with prefects and engineers fully staffed; find why (after step 7).
- Lugdunum wipe (4,726 people to 0 in one month, s1, unnamed; did not repeat).
- `broke` drill is inert (Rome's rescue masks debt).
- Lugdunum: rock leaves room only for the small district (13 lots) near the main road; its other free areas are cut off or too broken.
- Tarsus loss year after the first district: checked in 8.4, a one-off (next year +1,350; wheat import already set).
- A district whose aqueduct is refused is abandoned after its reservoir and roads are paid, and another starts next quarter (four in a row on the Tarsus 3-year smoke). Dry-run the water first and pause after a failure.
- (was 8.12) Once houses stand, market/temple and safety are not blocked by payback or a loss year. The reserve still applies.
- Regret test (v5 step 9): replay 20 decisions with the best rejected candidate. Useful when a step fails and nobody knows why.
- Try two district plans four quarters ahead and keep the better (8.26, option 2): step 12 at the earliest.
