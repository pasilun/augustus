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
3. **All five cities decide, never one.** Small changes swing a single city by thousands of Dn. An item is kept only on the verdict of
   `bench.py full` (about 4 minutes), against the code before it:
   - BETTER: total city quality up by more than the noise (9.2), no city down more than 5%, no new debt. Kept.
   - SAME: within the noise. Reverted, unless the item said beforehand that it only repairs the run or the measuring.
   - WORSE: anything else. Reverted. No second version without a new `Because:`.
4. **Two in a row, then stop.** After two items in a row that are not BETTER, stop and report. Don't start a third. The report says what the two had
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
5. A hand reads the game through `look(...)` and returns `Cand`s; only the loop acts. Every hand has a unit test.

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

## Step 10: keep what you have [ ]

**Question: with no new districts, does every city stay at least as good as it was, and pay its way?** Expansion is off for the whole step, so that nothing hides
a decline. At most four items; the causes come from the 9.3 table, biggest first.

- [ ] 10.1 A switch that turns off new districts only (services, farms, industry and repairs stay). Its run is the baseline of this step, so it gets no verdict.
- [ ] 10.2 Houses about to decline are served first: the hand reads the "WILL DECLINE" lines and answers the biggest cause of 9.3, ahead of anything that adds.
- [ ] 10.3 The second cause of 9.3.
- [ ] 10.4 The third cause of 9.3.
- [ ] 10.5 Report. Proposed pass (Patrik sets it after 9.4): no city ends below its starting quality, total quality +5%, the last three years' books not
  negative in at least four of five, no debt. **Stop.**

## Step 11: live within a budget [ ]

**Question: does the city spend by a plan, or on whatever comes next?** Because: in 8.21 and 8.24 money freed in Mediolanum went into things it could not carry, and the
city ended in debt both times. At most three items.

- [ ] 11.1 A yearly budget: expected income, less running costs and what keeping the houses takes (step 10), less the reserve. Only what is left may go to
  growth. The arbiter spends from these pots instead of judging one purchase at a time.
- [ ] 11.2 A district starts only when all its stages are paid for within the growth pot and its wages and imports fit the yearly balance. Today the first
  stage's price is enough (`hands.site_verdict`). Unit tests here, no verdict; it plays from step 12.
- [ ] 11.3 Report. Proposed pass: quality no lower than after step 10, books not negative in all five, no debt. **Stop.**

## Step 12: grow [ ]

**Question: does the city grow without the older houses paying for it?** Expansion on again. At most three items.

- [ ] 12.1 Districts on, with the budget of step 11. Measure first, before any change; this run is the baseline of the step.
- [ ] 12.2 Growth brings its own jobs: no new district while unemployment is over the level 9.3 shows to be harmful; workplaces come first.
- [ ] 12.3 Report. Proposed pass: people +20%, total quality +15%, no city below its starting quality, books not negative in at least four of five, no debt.
  Then plan step 13 with Patrik: a young city from the start, or a model that writes the directive (v5 step 10). **Stop.**

## Known gaps

(drills that fail, one line each, with the reason)

- drill collapse: damage risk 190 on every building gave 58 collapses and 19% of the people lost; no engineers' post was built because the fire/collapse hand is in `hands_off` (bench s1: 14 with one wipe). Decide at step 7.
- drill health: city health 5 cost 26% of the people and the treasury went to -2,397; the health hand only reacts to sickness messages and a clinic was never built. Fix after step 7.
- drill defence: an enemy army of 30 cost 31% of the people and the treasury went to -2,982; the hand set military priority and built one tower, no soldiers. Fix after step 7.
- drill money is inert: Rome's rescue masks debt, so it passes without testing the reserve (same as the old `broke` drill).

## Ideas, not now

- Drills collapse, health and defence fail (Known gaps); fire, money, food, crime and labour pass without testing much (21 December review).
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
