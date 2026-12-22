# Autopilot plan v5: the working checklist

The design is in the review doc ("Autopilot plan v5: ledger, arbiter and directive",
https://claude.ai/artifact/W8ZXFL24MXN28psAvjPHt5). This file is the order of work. It wins over any idea you have mid-step.

## Rules (read every session)

1. Work only on the **first unchecked item** of the **first step not marked [done]**. Never reorder, skip or merge items.
2. One item = one commit: the code, its test, and the ticked box (`- [x]`) together. The commit message starts with the item id (`4.3: ...`).
3. Nothing outside the current item. A new idea, bug or hand goes to "Ideas, not now" at the bottom, one line, and you carry on.
4. No bench before step 7 (`apbench.sh` refuses). No default flag changes before step 7 (`tests/test_defaults.py` pins them).
5. A step ends when `python3 tools/agent/gate.py N` prints `STEP N: PASS`. Then: mark the step `[done]`, write a FORK.md note
   (what was verified, what was not), push to `empire-step2`, **stop and report to Patrik with the gate output verbatim**, and
   wait for his "go" before the next step.
6. Never quote a bench number unless `apscore.py` printed a TOTAL line (it refuses while a run is unfinished).
7. If an item can't be done as written, stop and ask; don't redesign it.

Hands read the game through a `look(screen, *args) -> text` callable and return `Cand`s (from `ap/arbiter.py`), so every
hand is unit-tested with fixture text and a fake `look`. A hand never calls `act`; only the loop does, on the arbiter's picks.

## Step 4: every hand is a candidate [done]

Each item: the hand lives in `ap/hands.py`, returns `Cand`s with orders, has a test in `tests/test_hands.py` named
`test_<hand>`, and its old direct code is removed from `autopilot.py`.

- [x] 4.1 `festival`: merge `festival_hand` into `hands.gods` (yearly lowest-mood god plus the mood rule); class survival.
- [x] 4.2 `favour`: gift (sentinel at favour <= 25 and the yearly best gift) as candidates; `send_request` stays a monthly standing order in the loop. Class survival.
- [x] 4.3 `chains`: `repair_chains` as candidates (raw producer, then workshop, on "fits now, road beside it" plots); class growth.
- [x] 4.4 `exports`: export floor replaces `upkeep_trade`'s stop: stop exporting a good houses wait for; resume when stock covers `export_floor_months` of use. Class gating.
- [x] 4.5 `imports`: import a missing raw material only when last year's net > 0 and at most one import set per year; class growth.
- [x] 4.6 `housing`: `population_hands` housing strips as candidates; class growth.
- [x] 4.7 `jobs`: unemployment over 10% gives a workshop/industry candidate on a plot with a road beside it (the jobs part of `population_hands`); class growth.
- [x] 4.8 `services`: the quarterly build wants (housing-group needs via NEEDS, entertainment bundle) as candidates; class gating.
- [x] 4.9 `culture`: the culture-reason builds as candidates; class growth.
- [x] 4.10 `tax`: the finance rule (tax +1 up to `tax_max` after a loss year, only if mood >= `tax_mood_min`; forum near uncovered houses) as candidates; class gating.
- [x] 4.11 `safety`: fire and collapse from `look risk` (prefecture / engineers post beside URGENT or >= 60% buildings, one per 10x10 block per year); class safety. Remove the `--safety` flag.
- [x] 4.12 `water`: a group that needs water or will decline for lack of it gives a well/fountain/reservoir candidate; class survival.
- [x] 4.13 `food`: 0 months of food with farms short of workers gives labour priority food; with farms staffed, an import of a food the routes sell; class survival.
- [x] 4.14 `curse`: after a wrath message (Ceres, Neptune, Mercury, Mars, Venus) a festival for that god at once plus the god's own repair (Ceres: food import; Mercury: none, alert; Neptune: none, alert); class survival.
- [x] 4.15 `defence`: an invasion in `look scenario` within 12 months, or an "enemies closing"/barbarian message, gives labour priority military and a fort/tower candidate; class survival. (No grown save has a scripted invasion: test with fixture text.)
- [x] 4.16 The loop has no direct hand code left: `gate.py 4` checks the old function names and direct `gift`/`tax`/`festival` acts are gone from `autopilot.py`.
- [x] 4.17 Parity run (not a bench; defaults stay frozen): 2 years on each of the five grown saves with the step 4 code against the old code (git worktree at commit a433c6442, run with the same flags). `tools/agent/parity.sh` prints per save: built, refused, people, treasury, favour at the end of year 2, and every difference above 10% is listed here with one line why (an intended change from items 4.1-4.15, or a bug to fix before the gate).

### Parity run result (4.17, 21 December, 2 years, old code a433c6442 against the step 4 code; built = year-2 count)

| Save | Old | New | Differences above 10% and why |
|---|---|---|---|
| Lugdunum | people 4393, treasury 3332, culture 67 | identical | none |
| Mediolanum | treasury 5638, built 0 | treasury 7047, built 1 | export floor (4.4) keeps furniture exports above a floor, where the old code stopped the export; more export income. Intended |
| Tarsus | treasury 2824, favour 93, culture 93, prosperity 64 | treasury 3630, favour 100, culture 100, prosperity 69 | **Not traced.** More built (2 against 1, `try_build` now counts "N of M placed" as built, so no second copy and judged outcomes) and the shared arbiter budgets; the 7-point culture and favour gain has no single cause found |
| Valentia | built 28 refused 7, treasury 23255, culture 59 | built 33 refused 3, treasury 26844, culture 69 | `try_build` fix (reach builds said "placed", counted refused, now counted built) and the arbiter spending failed picks again. Intended; the culture gain follows from more culture builds |
| Syracusae | people 1717, treasury 6136, culture 32 | people 1949, treasury 7312, culture 24 | Chains: the shared growth budget (`max_picks.growth` = 1) picks one chain step per quarter (furniture) where the old code built clay pit and pottery workshop in one tick; the old run also built two crime prefectures that the new run did not (crime messages came on different dates). Culture 24 against 32 **not traced**. People +13%: the jobs hand (weapons workshop) fired in both, so unexplained too |

Two differences are intended side effects of the shared budget and are for step 7 to judge (do not tune before). Tarsus's and Syracusae's culture are open: look at them first in step 7 if the bench total is under 16.

## Step 5: the arbiter drives everything [done]

- [x] 5.1 `ap/loop.py`: monthly (standing orders, survival hands, incidents; a survival-only arbiter call), quarterly (**one** `arbiter.choose` over every hand's candidates, so the budgets are shared; execute picks; `decisions.jsonl` with every pick and rejection), yearly (directive reload). The `--hands` flag is removed (hands are the autopilot: `--no-hands` today also switches off festivals, gifts, chains and tax); the yearly hands (exports, housing, jobs, tax, imports) run in the quarter they fall in. `autopilot.py` becomes a thin entry point under 150 lines with the same flags.
- [x] 5.2 The ledger row gains workers per sector, coverage per service (water, fire, damage, each god, market, health, education, entertainment), gods (mood, months since festival), risk (max fire, max damage, URGENT count) and future (invasions, requests). Test on the five fixtures.
- [x] 5.3 The arbiter reads unemployed and last net from the ledger row, not from history; candidates carry workers from the dry run (`check`) where it reports them.
- [x] 5.4 Decision tests reach 30, at least 10 of them built from real ledger rows (fixtures) with the expected pick written by hand.
- [x] 5.5 `--directive FILE` is loaded and validated every year; a test shows a changed `class_order` changes the picks in the loop (fake look).

## Step 6: drills [done]

- [x] 6.1 Drill kinds added (C, `FORK_DRILLS=1` only): empty granaries, raise fire risk, raise crime, cut water (destroy one reservoir), set unemployment (demolish a workshop), an invasion now.
- [x] 6.2 `drills.sh` has one drill per threat row: favour, each god, food, water, fire, collapse, health, crime, money, labour, defence. Each drill runs 2 years on Lugdunum.
- [x] 6.3 `drillscore.py` prints PASS/FAIL per drill with the expected answer. Every FAIL is listed under "Known gaps" below with one line why.

## Step 7: bench [done]

- [x] 7.1 Bench the step 6 autopilot against today's (`s8`: 16/25, no debt, no collapse) on the five grown saves plus Mediolanum 09-12 18-22, 10 years. Pass: total >= 16, no debt, no collapse, every population fall named. Record the TOTAL lines here.
- [x] 7.2 Only now: defaults may change, one per commit, each with a bench TOTAL line in `tests/test_defaults.py` REASONS.

### Step 7 bench record (21 December, run s9, default flags, 10 years)

TOTAL criteria met 18 over 5 runs; runs that went into debt: 0; collapsed (people under half the start, scored 0): 0
(Lugdunum 2/5, Mediolanum 4/5, Syracusae 4/5, Tarsus 4/5, Valentia 4/5; s8 was 16/25.)
Six saves (s9 plus s9b-med0912): TOTAL criteria met 22 over 6 runs; runs that went into debt: 0; collapsed (people under half the start, scored 0): 0 Sixth save, Mediolanum 09-12 18-22 (separate run s9b, not in the line above): 4/5, no debt, no population fall (old code s8: 4/5, same). The first sixth-save run (s9) was invalid: after a timed-out start its game kept writing into the same directory (270 history months instead of 121), so its debt, 234 collapses and god wraths are not real.

7.2 tried one default: the fire/collapse hand on (hands_off empty), run s10: TOTAL criteria met 15 over 5 runs; runs that went into debt: 0; collapsed (people under half the start, scored 0): 0. Fewer fires and collapses on Valentia (16 and 16 instead of 25 and 22), but prosperity fell on Syracusae, Tarsus and Valentia, so the default stays off. No default changed in step 7.
Repeat of the six-save line (the gate reads the last TOTAL): TOTAL criteria met 22 over 6 runs; runs that went into debt: 0; collapsed (people under half the start, scored 0): 0

## Step 8: build out the city [open]

Why (Patrik, 21 December): the goal is an autopilot that grows a city into free land and keeps it running, like a player
(later the same skill drives a rival city). The win criteria are only the balanced scorecard. Measured on the six bench
saves: 2,000-7,800 free tiles each, 170-450 of them within 2 tiles of a road (Tarsus 320, room for about 6,400 people at
insula density), yet in 10 years people moved -13 to +442 because the strip finder never found a place. Insulae hold about
21 people per tile and villas 10-12 (`c3_model.txt`, ALL HOUSES, max_people), so pushing houses to villas costs people.
Syracusae's migration is -10% with 19-35% unemployed. Housing blocks are one part; the city needs zones that grow together.

Shape: `ap/land.py` (what the map offers), `ap/planner.py` (district layouts as staged plans), `ap/balance.py` (which zone grows
next), new hands that turn those into candidates. All pure functions on text or the scanned grid, tested on fixtures; only
the loop calls the game. Every build plan is checked with the game's dry run (`check`) before it is carried out.

- [x] 8.1 `ap/land.py`: `survey(grid)` on the scanned map (`loop.scan_map`, letters from the `look map` legend) returns free areas
  (connected tiles of `.`, `,`, `m`; trees `t` count as clearable at a cost) with bounding box, tile count, tiles in reservoir
  range (`,`), meadow tiles, tiles within 2 of a road, distance to the nearest house, and nearby rock, trees, water and ruins.
  `capture.sh grid` saves `test/fork-saves/fixtures/<City>.grid.json` for the five bench saves plus Mediolanum 09-12. The ledger
  row gains `land` (free, in reservoir range, near road, the best housing area). Test: `tests/test_land.py` on the six grids
  (Tarsus: 6,726 free, 579 in reservoir range, 604 within 2 of a road. The 21 December figures of 3,802/335/320 were undercounted: `look map` gives at most 40 tiles a side and they were scanned in 54-tile chunks, so scan in steps of 40).
- [x] 8.2 `ap/planner.py`: `district(grid, area, kind)` lays out a housing district as stages of orders: (1) road loop and water
  (fountain where the land is in reservoir range, else a reservoir with an aqueduct to the nearest one, wells only as a stopgap),
  (2) house lots (vacant-lot drags), every lot within 2 tiles of a road and 3 or more from industry and farms, (3) market and
  granary access, a temple, (4) prefecture and engineers' post. Later stages (school, baths, theater, gardens) come from the
  houses' own needs through `hands.services`. Read the house requirements per level from Augustus' model code and
  `c3_model.txt` so water and services match what the lots must reach. Test: `tests/test_planner.py` on the grids (every planned
  tile is free, every lot reaches a road, the fountain range covers the lots, no lot beside industry).
- [x] 8.3 `hands.district`: each quarter the next unbuilt stage of the current district, or a new district in the best housing
  area when `room` is under 10% of people; one candidate per stage, class growth, key ("district", id, stage), cost and workers
  from the dry run. Remove `hands.housing` and `housing_strip`. Test in `tests/test_hands.py` (`test_district`) with a fake look.
  Smoke run (not a bench): 2 years on Tarsus places at least one district and the housing screen shows more houses.
  Added 22 December (Patrik: the arbiter weighs spending against earning it back): the loop no longer keeps half a year's
  spending before building. Gating and growth keep `reserve_dn` for problems (survival may spend it) and must earn back:
  cost within last year's surplus (exports included) plus what the spend brings in a year, less its running cost (wages of
  the workers the dry run reports; for new residents their share of imports). Idle money above half a year's spending may
  still be spent. Decision tests per rule.
- [x] 8.4 Supporting zones: `hands.farms` (food months falling or under 3 with farms staffed: farms on the nearest meadow area
  plus a granary within reach of the district) and `hands.industry` (unemployment over 10% or migration under 0: an industry
  block of raw producer, workshop and warehouse beside its resource, 6 or more tiles from house lots). `hands.jobs` is removed;
  `hands.chains` keeps only repairs of existing chains. Tests `test_farms`, `test_industry`.
  Built: "falling" is against the same quarter a year before; farms also need 20 idle hands unless no month is left.
  A candidate that earns more than its wages is allowed after a loss year.
- [x] 8.5 `ap/balance.py`: `needs(row)` ranks housing, jobs, food, services and money from the ledger row (room, unemployed,
  migration, food months, coverage, net, criteria gaps). Every `Cand` gets a `supplies` tag; the arbiter multiplies `gain` by
  the need it supplies, so the zone the city lacks grows first. This wires `coverage_floor` (a service under the floor is a need)
  and `criterion_weights` (the scorecard weights, not a win target). Tests `tests/test_balance.py` on the six fixtures, written by
  hand: Syracusae jobs first; Tarsus and Valentia housing first; Lugdunum housing and prosperity.
  Built: inside a class the need decides before gain per cost (a plain multiplier is swamped by cost).
- [x] 8.6 House level per district: each district has a role, `insula` or `villa`. `hands.services` does not build what lifts an
  insula district's houses past grand insula; one villa district is allowed when prosperity is the larger gap and
  `allow_villas` is true. Wire `festival_months` (gods hand) and `standing_orders` (orders run every month) or remove them; after
  this item every key of `directive.DEFAULT` is read by the code. Tests.
  Built: villa-only needs are wine and "other gods" (the game's texts); `hands.services` serves them only inside the villa
  district. No district role changes the layout yet.
- [ ] 8.7 Scorecard bench (the only bench in step 8; items 8.1-8.6 use smoke runs of 1-2 years): `apscore.py` prints
  `GROWTH people <start sum> to <year-10 sum> over <n> runs; smallest change <+x>%` (the gate reads this exact form). Bench s11 on the five grown saves plus Mediolanum 09-12, 10 years, default flags.
  Pass: people summed rise 15% or more, every save rises at least 5%, TOTAL criteria met 22 or more over 6 runs, no debt, no
  collapse. Record the TOTAL and GROWTH lines here. If it falls short, stop and report (the next lever is the game's tryout:
  play two district plans forward 4 quarters on a copy and keep the better one; Patrik decides).
  Result s11 (FAILED, 8.7 stays open): `GROWTH people 29187 to 31088 over 6 runs; smallest change -6%` and
  `TOTAL criteria met 20 over 6 runs; runs that went into debt: 1; collapsed (people under half the start, scored 0): 0`
  (s9: 22 over 6, no debt). 26 of 37 planned districts were abandoned at their first stage (Tarsus 10 of 11, Valentia 13 of 20).

Review of 8.1-8.6 and s11 (22 December): four faults the unit tests miss. (a) "not built" replies and aqueducts that stop short
count as success, so a district may go on without water; (b) a houses stage that is refused whole still moves on; (c) after a loss
year the market/temple stage can be blocked by payback, and safety waits behind it; (d) `first_of` (forum) stops at the first "not
built", since that text contains "built". Items 8.8-8.13 come before 8.7 is run again; no bench until they are ticked.

- [x] 8.8 Diagnose s11, no code changes (run r11 = the same code, rerun for its logs): the cause of the debt run and of Mediolanum's
  -6%, with months and ledger figures; what became of the districts that were not abandoned; counted reasons for abandoned and
  rejected ones. A short summary in FORK.md. If the cause is outside 8.9-8.12, stop and report.

Order approved by Patrik (22 December), after 8.8 (FORK.md "8.8: why s11 failed"). Work top to bottom, whatever the numbers; 8.7 is
run again only after 8.13 and Patrik's go. 8.12 is parked under "Ideas, not now" (never seen in the bench).

- [x] 8.14 Aqueducts through the game's own tool: `aqueduct_line` (src/fork/plays.c) uses `BUILDING_DRAGGABLE_RESERVOIR` from every
  reservoir in use, cheapest first, and lays the new reservoir and its aqueduct in one order; the planner sends that one order instead
  of reservoir plus aqueduct. The reply says joined or refused, and what it costs. The cost counts: a cheaper dry site wins, and a site
  whose water costs more than the district is worth is passed over. Test in the game: the new reservoir fills and the fountains give
  water within a year (not verified by the prototype). `fork_tests` still pass.
  Built: `{"do":"aqueduct","from":"reservoir","to":"reservoir","x","y"}` (x,y the new reservoir's corner; the old "to":"target"
  form is unchanged). The hand takes a site already in fountain range first, else prices the pipe in a dry run and passes over a
  site over 40 Dn a lot (a judgement). In the game, Tarsus (312 Dn) and Valentia (720 Dn): reservoir filled, 44 and 25 houses with
  fountain water after 12 months.
- [x] 8.15 A city that meets its targets is still managed: `hold` no longer stops chains, services, farms, industry, tax or forum.
  New districts too, by the same rules as any city (the targets are a scorecard, not the aim). Loop test with a fake game.
  Built: `hold` and `won` are gone. Smoke run, Mediolanum 11-12, 3 years: people 7,098 to 7,187, level 8.85 to 8.51, treasury
  5,697 to 2,701, houses waiting for pottery 16 to 11 (mixed).
- [x] 8.9 One function reads the game's reply per order: ok, refused or no money. Refused includes "not built", "nothing was placed",
  "stops short", "does not touch the reservoir", "did not join", "off the map" and "0 of N" (not "10 of 10"). Used by `district_done`,
  `execute` (chains, farms, industry) and `first_of`. Tests with exact strings from `src/fork/*.c`.
  Built: `ap/replies.py` (ok / refused / no money / no reply), one order per reply; the game now says "already there" for a road
  drag over road; `scan_map` no longer copies the map's last column past its edge (Lugdunum is 100 wide, the scan had 161, so
  districts were planned off the map); actions.jsonl keeps whole replies. `try_build` (build wants) still has its own reading.
- [x] 8.10 Dry-run the whole first stage before paying. If any order is refused, mark the site taken and try the next, at most 5 a
  quarter, sites without an aqueduct first. If a paid stage still fails, wait 4 quarters before a new district.
  Built: all four stages are dry-run together (essentials of the later ones too); after "no way from any reservoir" no more piped
  sites on that piece of clear land (a rule of thumb). Tarsus in the game: 2 refusals, then a site that joins (8 before).
- [x] 8.11 A stage advances only if its essential orders succeeded: water for stage 1, at least half the lots for stage 2, the market
  for stage 3. Only the missing orders are retried, twice; then the district is given up and the reason logged.
  Built: missing essentials are retried twice (money does not count as a try); a stage not done in 4 quarters drops the district
  (a safety stage is just let go). Events in `districts.jsonl`. 3-year smoke, Tarsus and Mediolanum 09-12: Tarsus 3 planned, 1
  finished, 1 dropped unpaid (money), 1 waiting; Mediolanum 1 planned, 2 stages in. No district abandoned after paying.
- [x] 8.16 Why finished districts add few people (Valentia: 176 lots, +585 people, house level 9.32 to 8.44). Measure first: per
  district, people and level of its houses over 3 years, and what the rest of the city lost meanwhile. Report the cause before fixing.
  Result (FORK.md "8.16"): the districts stay tents on ground at -8 to -23; statues took them from 698 to 932 people in 2 years (660
  untouched), gardens hardly. Burnt lots are never cleared and rebuilt. The fix is not planned yet: Patrik decides after 8.13.
- [x] 8.13 Smoke run, Tarsus and Valentia, 3 years: districts planned, finished and abandoned, people before and after. Pass: no
  district abandoned after paying, at least one finished in each. Then stop and report; after his go, 8.7 again as s12 with the same saves and pass marks, and a
  per-run summary (yearly people, treasury, districts, top rejection reasons) committed for review.
  Result: passed (FORK.md "8.13"). Waiting for Patrik: 8.7 again as s12, and whether to build the fix for 8.16 (desirability in the
  district layout; clear and rebuild burnt lots).

  s12 (run s12r, FAILED, 8.7 stays open): `GROWTH people 29187 to 31752 over 6 runs; smallest change +2%` and
  `TOTAL criteria met 21 over 6 runs; runs that went into debt: 2; collapsed (people under half the start, scored 0): 0`.

Approved by Patrik (22 December): fix the tents, then bench again.

- [x] 8.17 A district gets the desirability its houses need: medium statues (60 Dn, +10 over 4 tiles, no workers) in the layout or just outside
  it, services that lower desirability kept away from lots where the layout allows, paid as part of the district. Existing tent districts get
  them too. Measured on Valentia and Tarsus: district people and level per lot against s12 at month 36.
  Built: a fifth stage, "statues" (medium, outside the ring, one to 5 lots at most); prefecture and engineers' post across the ring road
  when free; statues a district could not pay for stay owed. Month 36, district lots, before to after: Valentia 4.65 to 7.18 people a lot,
  desirability -12.8 to -4.2; Tarsus 2.04 to 2.36, -13.8 to -11.8 (mostly small tents still). Not covered: districts already in a loaded save.
- [x] 8.18 Burnt and empty lots in a finished district are cleared and housing is laid again, a few a quarter, after its desirability is in.
  First find why they burn.
  Cause: the lots burn between the houses and the prefecture, two quarters later. Built: both posts go up with the houses; a finished
  district's ruined and empty lots are cleared and housed again, 6 a quarter, and a lost post rebuilt (`hands.rebuild`).
- [x] 8.19 Why Mediolanum ends at -1,873 Dn in s12 (4,881 in r11, before 8.15). Find the cause and report it; no fix without Patrik.
  Looked (FORK.md "8.19"): the city only breaks even at the start; the s12 autopilot spends about 7,300 Dn more in 10 years than building
  nothing, and earns about 3,900 less. Tax stays at 10%. No fix made: Patrik decides.

  s13 (8.17 and 8.18 in, FAILED, 8.7 stays open): `GROWTH people 29187 to 33303 over 6 runs; smallest change +2%` and
  `TOTAL criteria met 20 over 6 runs; runs that went into debt: 1; collapsed (people under half the start, scored 0): 0`.

Proposed after the review of 8.17-8.19 and s13 (22 December); starting the Sonnet session is Patrik's go. Work top to bottom. The review
reran s13 on a second machine and got the same figures. Items marked *seen in code* were reproduced on made-up input, not measured in a city.
**The bench from here on: five saves, without Lugdunum** (Patrik, 22 December: its map has no space, so expansion can't work there now).
Pass marks: people +20%, weakest save +5%, 19 of 25 criteria, no run in debt (under -300 Dn). s13 on these five: people 24,761 to about 28,700
(+16%), weakest +5% (Mediolanum 09-12), 17 of 25, no debt. These replace the marks in 8.7.
Each item is measured against the code just before it: after an item that is kept, store the baseline again (`--baseline`) for the run the next
item uses. An item whose code is reverted is still one commit: the finding in FORK.md and the ticked box.

- [x] 8.20 `bench.py`: `full` plays the five saves, not Lugdunum, and `--cities Mediolanum,Tarsus` (any names from `SAVES`, Lugdunum too) plays a
  subset. A subset has its own baseline file, prints no GROWTH/TOTAL line and writes nothing to `bench-log.txt`; an unknown name stops with
  the list of names. An old six-save baseline is not compared with a five-save run. Then, before 8.21, store the baseline:
  `bench.py full --cities Mediolanum,Tarsus --baseline`. Expected: 7,580 people / 3,019 Dn and 5,197 / 1,471; if not, stop and tell Patrik.
  Done: baseline stored, as expected: Mediolanum 7,580 / 3,019, Tarsus 5,197 / 1,471.
- [x] 8.21 The farm hand builds in a city that can't afford it. `hands.farms` makes "Food: 0 months" a *survival* order, which skips the loss-year,
  payback and idle-hands checks. In s13 all 7 farm orders in Lugdunum (4 after a loss year, 2 with the treasury below zero) and all 4 in
  Mediolanum came this way. First look, from the logs of the 8.20 baseline: on those quarters, what did the granaries hold, and were
  people hungry? (`hands.food` says the line can read 0 with food in the granaries; not checked.) Then: survival only when the city is really
  short of food, else growth. Say in FORK.md which test for "really short" was chosen and why. Test: 0 months with stock is growth, 0 months
  without is survival. Measure with `full --cities Mediolanum,Tarsus` (Tarsus had no farm orders, so it should not change). Keep it if
  Mediolanum's treasury rises and people fall by no more than 1% in either city; else revert the code and report.
  Tried and reverted: Mediolanum -145 people (-1.9%), treasury -4,195 to -1,176; Tarsus unchanged (FORK.md "8.21").
- [x] 8.22 A finished district's safety posts are always replaced (*seen in code*, three holes in 8.18). (a) `rebuild` skips a district that is owed
  statues, also when its prefecture is gone. (b) A lost post alone is class growth with `earns` 0, so a loss year or a break-even city refuses it.
  (c) A houses stage that only lacks its posts for `STUCK` quarters goes to `give_up`: the standing houses are never looked after again.
  Do: lost posts become their own candidate, class safety, offered also while statues are owed; burnt lots stay growth and still wait for
  the statues; in case (c) the district is finished, not given up. Correct the docstrings that still speak of a safety stage. One test for each of
  a, b (through `arbiter.choose` with a loss year) and c. Then `quick`: neither city more than 1% under its baseline in people.
  Done: `quick` Tarsus 4,943, Valentia 6,879, the same as before the change.
- [x] 8.23 A post outside the ring never lands on the district's own new reservoir (*seen in code*: 20 of 389 random maps; the game would refuse the
  post and nothing retries it). `planner._posts_outside` gets the reservoir's 3x3 as used land. Test: over a few hundred seeded random maps with
  water at an edge, no order of a plan shares a tile with another building's. `unit` is enough.
  Done: the test covers buildings (300 maps); road drags are left out, see "Ideas, not now".
- [x] 8.24 A district dropped only for lack of money keeps its land open. `give_up` adds every dropped plan to `taken`, for good. Mediolanum lost
  two sites of 46 lots that way, unpaid after 4 quarters, and Tarsus two sites.
  Do: when nothing was paid and the reason is the `STUCK` wait, the land is not added to `taken`, but the same site waits `PAUSE` quarters. Refused
  sites ("dry run: ...") and paid ones stay barred. Tests for all three. Measure with `full --cities Mediolanum,Tarsus`
  (the same baseline as 8.21, stored again if 8.21 to 8.23 changed the code): report districts planned and finished. Keep it if no city loses more than 1% people or ends in debt when it did not before; else revert and report.
  Tried and reverted: Mediolanum -598 people, ends -841, 0 districts finished instead of 2; Tarsus unchanged (FORK.md "8.24").
- [x] 8.25 The bench once, as s14 (`bench.py full`), after 8.20-8.24. Five saves, the pass marks above. Record it as s13 was: the GROWTH and TOTAL lines here, a table and the figures by save in FORK.md, with end treasuries
  (Valentia fell from 41,961 in s12 to 20,083 in s13, which the s13 note does not say). Compare with s13 on the same five saves only.
  Then 8.26, pass or fail.
  s14 (FAILED): `GROWTH people 24761 to 28777 over 5 runs; smallest change +5%` and
  `TOTAL criteria met 17 over 5 runs; runs that went into debt: 0; collapsed (people under half the start, scored 0): 0`. The same as s13 on these saves.
- [x] 8.26 Look, no fix: from the s14 runs, which of the five criteria each save fails and by how much (`apscore.py` and `targets.json`), and for the
  weakest save its yearly money, house level, biggest housing group's need and top rejection reasons. FORK.md "8.26", at most 25 lines,
  ending with one or two options for Patrik. Then stop and report.
  Done: FORK.md "8.26".

## Step 9: regret [ ]

- [ ] 9.1 `tools/agent/regret.py`: 20 sampled decisions from `decisions.jsonl`; for each, try the best rejected candidate instead (game `try` on a copy, 4 quarters) and report how often the rejected one did better.

## Step 10: LLM directive [ ]

- [ ] 10.1 `ap/directive_llm.py`: yearly and on a trigger (a serious incident, a criterion falling), an LLM reads the ledger and incidents and writes the directive JSON only. Validated by `directive.validate`.
- [ ] 10.2 Judged on the drills, regret and the bench against the default directive; adopted only if it beats the default. Spend under $5 per real-time hour.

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
- `hands.groups` does not read the "WILL DECLINE" lines, so no hand serves houses that are about to fall (found in 8.6).
- (was 8.12) Once houses stand, market/temple and safety are not blocked by payback or a loss year. The reserve still applies.
