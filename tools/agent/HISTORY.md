# Older "Next session" notes

Moved out of CLAUDE.md on 22 December, unchanged: CLAUDE.md is re-read at every step, so it stays short. Newest first. Read only
when a question is about how something came to be; the current work is in PLAN.md.

**Start here (22 December):** step 8 failed its first bench (s11). The causes and fixes are in FORK.md "8.8" to "8.13"; PLAN.md 8.14, 8.15, 8.9-8.11, 8.16
and 8.13 are done. Waiting for Patrik's go on the bench (8.7 as s12) and on the fix for 8.16. Compare benches only on one machine and build.

**Start here (21 December, evening):** steps 4-7 of `tools/agent/PLAN.md` are done (bench s9: 22 of 30 criteria on six saves, no debt). Next is step 8, "build out the city" (land survey, district planner, supporting zones, city balance, house level per district, a growth bench); Patrik's aim is an autopilot that grows and runs a city like a player, with the win criteria only as a balanced scorecard. Same rules as below.

**Start here (21 December, handover to Sonnet):** the work is the checklist `tools/agent/PLAN.md` (autopilot plan v5, steps 4-10).
Read its Rules first and follow them exactly: only the first unchecked item; one item per commit with its test and ticked box;
new ideas go to "Ideas, not now"; no bench and no default changes before step 7 (`apbench.sh` and `tests/test_defaults.py`
enforce it); a step ends only when `python3 tools/agent/gate.py N` prints `STEP N: PASS`, then stop and report to Patrik with
the gate output and wait for "go". Never quote a bench number without the TOTAL line from `apscore.py`. Current baseline:
16/25 on the five grown saves, 10 years, no debt, no collapse (`s8`).

**Start here (20 December, latest):** the goal is a no-model autopilot (`tools/agent/autopilot.py`) that wins the scenario on Patrik's built cities (`test/fork-saves/`: Lugdunum, Tarsus, Valentia; hold Mediolanum; 21-40 as the weak case). Follow "Autopilot plan v5: ledger, arbiter and directive" (it carries out v4's full scope: screens, ledger, incidents, hands as candidates, arbiter with a directive, drills, regret; an LLM writes the directive only at the end) in the review doc https://claude.ai/artifact/W8ZXFL24MXN28psAvjPHt5 (Steps 0-6, each with files, tests and a done-when). Evidence and runs so far: FORK.md "Collapse cause and a no-model baseline" and the sections after it. Older notes below are about the model-driven governor.

**Start here (15 December, evening):** best run yet: 21-40 house level 5.89 to 8.21 over 10 years, no collapse, $0.12 (run 49565441469; FORK.md "Food: farms lay their own road" and the run line after it). What made it: a playbook of game rules from the source (`rule-` notes, fixed, in the cached system prompt), housing groups with an exact Detail line (entertainment points and venues, goods chain stops, Food line), build orders that lay a short road, trends and an order ledger each turn, and the cost cuts (turn caching, one-reply strategist without the controls sheet). Next: clear_for drift for desirability (the open block), repeat on another save, then save this playbook as the starting one.

**Start here (15 December, latest):** the driver now plays quarterly turns with Haiku, a Haiku review each year end, and Sonnet only every 2 years or on a trigger (level down two quarters, treasury < 0, favour < 30), $0.10 budget (FORK.md "Quarterly Haiku, rarer Sonnet"); offline-tested only (`tools/agent/test_driver.sh`), read the first real TOTALS line.

**Start here (15 December):** runs now go through the lean driver, `tools/agent/driver.py` (FORK.md "The lean driver (15 December)"), built for GitHub Actions and untested against a real model.

**Start here (14 December, latest):** Sonnet's 5-year run on 21-40 with three helpers is the best so far (house level
6.65 at month 61 vs tryout 6.58; about 245k helper tokens; FORK.md "Second long test"). Next: entertainment sites in
dense cores (the one block left), favour falling unnoticed, then merge the good notes.

**Earlier (14 December, agent system):** The fork is now the LLM city governor; Empire mode and old cities are cut (FORK.md "Cut: Empire mode and old cities"), so ignore older notes below about them. Patrik approved building the agent system (FORK.md "Plan: the agent
system"): the game becomes a tool server (look, act, try, advance, memory) that Sonnet works through like a player,
via `tools/agent/c3` in the cloud and OpenRouter tool calling on the Mac. Milestones M1-M5. M1 is built (FORK.md "M1: the tool server"); M2's first run is done (FORK.md "M2: Sonnet governs
21-40 through the tools": house level 5.89 to 6.22 in 2 years, 81 calls, ~90k helper tokens; gaps listed). M2 fixes and the first M3 campaign are done (FORK.md "M3, first
learning campaign": with the learned playbook the agent reached 6.56 on 21-40, up from 6.22, and 6.69 on held-out
21-30, beating every earlier run at 24 months). Long-run support and the tool gaps are done (FORK.md "Long-run support and tool gaps": quit/resume, history and
runsum.py, replace_houses, clear_for roads, review, tribute and loan explained). M4 postponed (Patrik). The playbook clean-up and the first long test are done (FORK.md "The first long test": Haiku playing with Sonnet
reviews reached 6.18 at 5 years on 21-40, below tryout 6.58; each helper costs ~60k tokens of overhead). Next:
Sonnet plays (two or three years per helper), fix roadless plots in clear_for and reach, then compare again. No more hand-written plays. **The Emperor's letters were cut (14 December, Patrik): only the tiered LLM governing and the old cities stay; old saves still load (FORK.md "Cut: the Emperor's letters").**

**Earlier (14 December):** Patrik decided that Sonnet learns and acts: the code gives it hands, eyes and feedback
loops, and a playbook of recipes plus cause-and-effect notes grows (FORK.md "Decided: Sonnet learns and acts"). The
notes are seeded in `tools/plays/notes.json`. Step 1 (hands) is built (FORK.md "Hands (14 December)": reach search, clear_for, demolish, aqueduct line, refusal causes; theaters now get built on 21-40; open: clear_for can pick a plot with no road, the aqueduct block is untested, 21-25 under the rule chooser fell from 6.42 to 4.85). Next: steps 2 and 3 together (eyes and playbook), then the learning campaign. Learning runs
are fresh Sonnet helpers in the cloud.

**Earlier (13 December, bench):** `tools/plays/bench.sh` (one row per save and chooser, ~3.5 minutes) and the first
play fixes are in FORK.md "Benchmark and play fixes" (road join fix, theft guardrail and wages reserve kept; tree
clearing dropped; theaters on 21-40 still missing). Next: steps 3-5 of FORK.md "Handover (13 December, end of
session)". Open question for Patrik: run Sonnet tests on his Mac through the game's own provider by default?

**Earlier (13 December, night):** docks work (FORK.md "Docks"): the open-route play builds a dock first, on the
shore plot nearest the houses, with the game's own shore checks; 21-25 now trades by sea (weapons sold by year 3).
Next: rerun Sonnet on 21-25 with trade possible, then the plays that never build (theater plot), theft, and 21-30.

**Earlier (13 December, evening):** second llm run with clearer money (FORK.md "The llm chooser, second run").
21-40: exports 3x, treasury 7,149, house level 6.59 (tryout 5.94). 21-25: routes opened but by sea with no dock, so
no trade; it ended near zero. Next: the plays that never build (theater plot, roads that do not join), theft, then
21-30.

**Earlier (13 December, later):** the llm chooser works (FORK.md "The llm chooser"). Sonnet, once a year, beat the
tryout chooser on 21-40 (house level 6.58 vs 5.94, treasury 6,163 vs -68, favour 50 vs 19) but not on 21-25 (5.87
vs 6.00: it never opened a trade route, so food and money ran short). About 10 cents for 10 calls. Next: tell it when
a play did nothing, refuse impossible settings, a theater site block, then rerun both and add 21-30.

**Earlier (13 December):** plays as data work. Sonnet wrote a desirability recipe in one call (about 1 cent) from
the building blocks, and the tryout kept it; at 60 months it raised house level on all four saves, two of them
held out (FORK.md "First learned play"). Plan: FORK.md "Plan: which plays". Next: the learner loop in code (a stuck
group with no play leads to a Sonnet call, a tryout on two saves, then the recipe is added to the playbook), move
the hand-written plays toward recipes where they fit, and 21-40's money.

**Earlier (12 December, night):** income plays built: tax forum, export industry, open route; money stops imports;
yearly books in the quarter lines (FORK.md "Income plays"). 21-43 with tryouts: house level 6.80 at 60 months,
solvent, exports ~2,000 Dn/year. Rule chooser still hits zero in year 1; 21-25 opens a route but its weapons chain
never delivers. Next: that chain, a theft guardrail (tax down when mood < 40), a year's-wages reserve for the rule
chooser.

**Earlier (12 December, late):** food, money, trade and housing plays built, and industry scales to 3 workshops
(FORK.md "Four more plays"). 60-month free test: 21-43 house level 5.90 to 6.83 with tryouts (left alone 5.38);
21-25 5.05 to 5.56 (noisy). Money is now the limit: treasury near zero by year 3, prosperity below left alone. Next:
an income play (exports from a real industry, forum coverage), then rerun at 60 months.

**Earlier (12 December, evening):** the first three plays and both choosers are built (FORK.md "The plays, built and
tested free"): on 36-month free tests house level rises on 21-43 (5.90 to 6.34) and 21-25 (5.05 to 5.79) with tryouts;
food ran out on 21-25. Next: the food play and a money guardrail, then trade and housing expansion.

**Earlier (12 December):** Patrik: **no game development until city management is automated.** The only goal now is
an automatic city manager that raises house level on a built city within the guardrails: competent *plays* the game
carries out (industry end to end, lift a block, safety sweep first), chosen by trying candidates forward on a copy of
the city (A with B). No slice brief, team consults, characters, letters or feature switches until it works. Plan and
the list of plays: FORK.md "Decided: plays the game carries out". Start with the industry play on 21-43's pottery (its
workshop sat on a road island), then the free test on 21-43 and 21-25. Tools from the governor work stay: housing,
risk, supply and chain reports, sites, dry run, progress table (`tools/test/look/track.py`), city pictures
(`cityshot.sh`). Avoid model runs through helper agents (100-300k tokens each) until plays pass the free test.

**Latest (7 December, cloud):** step 1 of the screens plan is built (FORK.md "Step 1 built: the screens and the look
loop"): the top bar, all advisors, overlays over a rectangle, map, building panel, stores and routes as text;
`FORK_SIM_GOVERNANCE=look` with today's orders; answer-from-file (`FORK_AI_PROVIDER=answers`,
`tools/test/look/play.sh`). Rungs 1, 2 and a little of 4 ran. A labour-priority bug (off by one) was fixed: rerun the
rule governor and Haiku exams before comparing with older numbers. Next: the team reviews step 1, then step 2:
the controls **plus** a ledger, yearly strategist directives with done_when/escalate_if, and caching with a "since
last turn" line (Patrik, 11 December; FORK.md "Step 2 scope"). Viability experiment done (FORK.md "Viability
experiment"): the loop works; models match left alone on people and beat the rules on culture, but lose to the
able rule governor on people (about 1,880 vs 2,303); the orders are the limit. Older context follows.

**Earlier (7 December):** Empire mode step 2, the governor. Read FORK.md "Handover (7 December, end of session)"
and "Cloud session (7 December, morning)" first: step 1 (the 12 strategist runs by pillar) has its four free
left-alone runs done; the 8 Haiku runs need the Mac. **The goal is now a model that plays like Patrik, starting
with taking over a full built city** (FORK.md "The goal, restated"): test 1 is done as an inventory (FORK.md "Toolkit coverage"):
the toolkit, not the model, is the first limit. **Decided: the governor plays through the game's own screens and
controls, opening screens as tools when it needs them** (FORK.md "Plan: the governor plays through the game's own
screens and controls"). Next: build step 1 (screens and the look loop) in a cloud session; the team kickoff is deferred (Patrik: "team will
review later"), so the team reviews the built step instead. Older context follows.

Empire mode step 1 is built (6 December; FORK.md "Empire mode step 1", plan "Empire mode step 1: built"): "Caesar III:
Empire" on the campaign list, up to 3 old cities served in turn by one background copy (OLDC v2, bare snapshots),
provinces on the empire map with a panel of standing orders, goods once a year straight to the warehouses with a
letter. Rungs 1-3 pass; tech lead and writer reviewed. Then, after the team's review of Claude's screen review: recall
with a choice of successor and his letter, goods kept when there is no room, the province outline, the real goods line
with the good's picture, the entry's own description (FORK.md "After the team's review"). Patrik played the one-old-city build (6 December, Playtest Log): it works, but old cities matter too little. His
direction: an old city gives only what it produces; finer governance; it grows or declines visibly with its governor
and his help. **Go given (6 December) for Empire mode step 2: governance** (plan "Empire mode step 2: governance,
slice brief"; kickoff done). Start with the FORK_SIMULATE prototype (able/poor x helped/not, 3 grown saves, 5 years);
if the runs end less than 30% apart in people, stop and ask Patrik before building screens. Swapping waits behind it.
Still to decide with him later: the entry's name. Switches: `empire_mode`, `empire_goods`, `empire_provinces`, `holdings_v3`, `v3_growth`,
`v3_invasions` (off). Known gaps are listed in FORK.md.
