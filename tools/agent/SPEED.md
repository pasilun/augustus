# Faster bench rounds: measure, then speed up

Asked for by Patrik on 22 December. Part of 10.1 in PLAN.md (it only changes the measuring, not how the autopilot plays), done on his Ubuntu machine.

**Question: how fast can one verdict be, with exactly the same results?** A verdict (`bench.py full --runs 3`) is 15 games: five cities, three starts, 10 years.
**Target: a round in 3 minutes or less. Stop as soon as it is reached**, also if parts are left. Budget: one session, S1 to S5.

## What is known (from the s13 rerun on a 2-core cloud machine; times on Ubuntu are not measured)

| City | Seconds for one game | Game calls |
|---|---|---|
| Mediolanum | 98 | 3,685 |
| Valentia | 73 | 4,398 |
| Mediolanum 09-12 | 71 | 3,777 |
| Tarsus | 54 | 4,109 |
| Syracusae | 25 | 4,149 |

- The five together are 321 s, so 15 games are about 960 s of work: 2 minutes on 8 equally fast cores, if they are kept busy.
- **No round can be shorter than its longest game** (98 s here). More cores don't help below that; only a faster Mediolanum does.
- Three benches in a row waste cores: each has five games for eight cores and ends with one core waiting for Mediolanum.
- Calls don't explain the time: Syracusae makes more than Mediolanum in a quarter of the time. Suspects, not measured: dry runs (each saves and reloads the
  city; about 0.07 s), the simulated months (about 0.15 s each, more in a big city), the map scan (16 calls a time; each quarter once for the ledger and
  again for the districts), and the search for district sites in Python.

**22 December, Patrik:** Mediolanum (11-12) is left out of the rounds for now. A round is 4 cities x 3 starts = 12 games. Step 10's marks were set on
five cities and are not changed.

## Rule for every change

The same results, byte for byte: `history.jsonl`, `decisions.jsonl` and `actions.jsonl` of a run before and after are equal (`cmp`). Check Mediolanum and Syracusae,
10 years. Not equal: revert, whatever the gain. One change, one commit, message `10.1 S3: ...`, with seconds before and after.

## The work

- [x] S1 One queue. `bench.py full --runs 3` puts all 15 games in one queue for `--jobs` workers, longest city first (order from the table). It prints the seconds for each
  game, for the round, and *busy*: the games' seconds together / (jobs x round). If 10.1 already did this, only add what is missing. Check that games side by side
  give the same results as one alone. Keep in mind what they share: the game folder (dry-run copies `fork_dry_run_<pid>.svx`), `$C3_RUNS`, and
  `/tmp/c3-agent-dir`, which every start overwrites.
- [x] S2 How many at once. First `lscpu` (real cores or threads), `free -h`, and whether `/tmp` and `~/c3game` are on disk (`df -T`). Then one round each with `--jobs` 4, 6, 8,
  10 and 12, nothing else running. Table: round seconds, average seconds per game, busy, peak memory. The best becomes the default for `--jobs`. Then once more
  with `C3_OUT` and `C3_RUNS` in `/dev/shm`, if memory allows: does the disk matter? Under 5% gain: leave it as it is.
  **If a round takes 3 minutes or less now, skip to S5.**
- [-] S3 (done as S8 and S9) Where one game's time goes. With `C3_PROFILE=1`, `loop.c3` adds up seconds and calls by tool and screen (look map, look housing, dry run, act, advance), and the rest is Python's
  own time (split it with `cProfile`). Mediolanum and Syracusae alone, nothing else running. One table in FORK.md "10.1 speed", largest first. Off by default.
- [-] S4 (became S10 to S14) The largest one or two items of S3, no more, and only what is over 15% of Mediolanum's time. Likely ones, the table decides:
  - *Map scan:* scan once a quarter and reuse it until an order changes the city. In the game, one answer for the whole map instead of 16.
  - *Dry runs:* keep the saved copy in memory or on `/dev/shm`, save once for several checks in a row while nothing has changed, or don't ask the same check twice.
  - *District search:* reuse the result while neither the map nor the land already taken has changed.
  - *Waiting:* `loop.c3_call` and `agent.c` nap about an eighth of the time already waited, 50 us to 0.5 ms (S25). A change here needs `tools/agent/stress.py` (six games at once, 20,000 calls each).
- [x] S5 No round played twice. An item judged BETTER becomes the baseline from the run that judged it, so the next item needs no baseline round. A round that is the same
  commit, flags and starts as a stored one is not played again (never for a working copy with changes). Then update the times in PLAN.md and CLAUDE.md
  ("about 12 minutes"), write the result in FORK.md (at most 15 lines: before, after, what gave how much, what sets the limit now), and go on with 10.1.

**S2 result (i7-6700K, 4 cores, 8 threads, 46 GB; 12 games):** S3 and S4 skipped, the target is reached.

| --jobs | Round s | s a game | Busy | Peak used GB (idle) |
|---|---|---|---|---|
| 4 | 231 | 72 | 93% | 4.9 (4.1) |
| 6 | 202 | 93 | 92% | 4.8 (4.2) |
| 8 | 187 | 107 | 85% | 5.1 (4.1) |
| 10 | 178 | 134 | 90% | 5.1 (4.5) |
| 12 | 180 | 141 | 79% | 5.0 (4.4) |

10 is the default. With `C3_OUT` and `C3_RUNS` in `/dev/shm`: 192 s, no gain, left as it is.

- [x] S6 Dry runs by `fork()` instead of save and reload (Patrik, 22 December). Result: faster, not identical, so reload stays the default and
  `FORK_DRY_RUN=fork` turns the fork on. Numbers in FORK.md "10.1 S6".

## Second round: one game as fast as it can go (Patrik, 22 December: "iterate until ms")

**Question: how fast can one 10-year game of Mediolanum be, with the same results?** Now 142 s with forked dry runs. S8 showed that the engine
is about 75% of it (0.64 s a month in Mediolanum; the earlier estimate of 0.15 s was wrong) and our Python most of the rest. A game is 96,000 steps of the whole city
(120 months x 800); under one second would mean about 10 microseconds a step, against roughly 800 today. That is not in reach with the real engine.

Goals, in order: **30 s**, then **the engine alone** (S9), then what tuning the engine gives. One task a session, at most 5 minutes (PLAN.md, working rule 5).
Do S7 first (fork as the default), since it changes the results. After S7 every change has to give byte-identical `history.jsonl`, `decisions.jsonl` and `actions.jsonl`.

- [x] S7 *Code.* Fork is the default for dry runs; `FORK_DRY_RUN=reload` gives the old way.
- [x] S8 *Measure.* `C3_PROFILE=1`: `loop.c3` adds up seconds and calls by tool and screen, and the rest is Python's own time, split with `cProfile`. Mediolanum, 2 years,
  alone on the machine. Table below, largest first. Fix nothing.
- [x] S9 *Measure.* Where the engine's 0.64 s a month go: Mediolanum, 2 years, `advance` only, `perf record -g` (build with `-O3 -g`; without perf: gprof in a build folder of its own).
  Table below: the ten most expensive functions with their share, and the share of `route_queue_from_to` with everything it calls. Fix nothing. **Under 30% for that one:
  the reading below is wrong; skip S11 and S12, and report what is on top instead.**
- [x] S24 *Engine, results unchanged (Patrik, 22 December).* A table by the two text pointers in front of S14's, in `assets.c`. Kept, see the table.
- [x] S14 *Engine, results unchanged. Next, before S10 (Patrik, 22 December).* `assets_get_image_id` (`src/assets/assets.c`) goes through a group's images one by one, comparing names, on
  every call; the walkers' actions call it on every step (S9: about 60%). Remember the answers: a fixed hash table in `assets.c`, keyed by the *text* of both names (keep copies;
  callers such as `rich_text.c` pass buffers, so never key by pointer), holding the id. Only answers that were found, and never for the group `ASSET_EXTERNAL_FILE_LIST`. When the
  table is full, look it up the old way. Empty it whenever images are loaded: in `assets_init` after the early return and again after `asset_image_load_all`, and in
  `assets_load_single_group`. A test in `fork_tests`: the same id with and without the table, for a first, a middle and a last name of a group, and for an unknown name.
  Then Mediolanum, 2 years, before and after; and S9's gdb sampling again if there is time, for what is on top now.
- [x] S10 *Build.* Link-time optimization (`CMAKE_INTERPROCEDURAL_OPTIMIZATION`), then `-march=native`, one at a time, in `setup.sh`'s cmake line only. No code change.
  Result: **neither kept** (under 5%), `setup.sh` unchanged. Mediolanum, 2 years, alone, two games each: plain 17.2 and 17.7 s; LTO 17.1 and 17.0 (2% faster);
  LTO with `-march=native` 16.7 and 17.0 (3%). `history`, `decisions` and `actions` byte-identical for both, Mediolanum and Syracusae, 2 years (10 years not run).
- [-] S11 (skipped: S9) *Engine, results unchanged.* `src/map/routing.c`: (a) `ordered_enqueue` looks through the whole queue for a tile it already holds; keep each tile's place in the queue in a
  grid instead, updated in the swaps, the pop and the insert. Same place found, same order. (b) `valid_offset`: test `determined` before calling `map_grid_is_valid_offset`.
- [-] S12 (skipped: S9) *Engine, results unchanged.* Only if path finding is still over 30%: remember finished searches. Same start, goal, directions and kind of walker, and no change in
  `terrain_land_citizen` since: the same path. Not for enemies, animals or when a fight is on. The counters in `stats` go up as before (they are saved).
- [x] S13 *Python.* `land._distances` (a search over the whole map, tile by tile, through a generator) and `planner._find`: about 5 s of the 20. Same answers, faster: flat arrays instead
  of dictionaries of tuples, or numpy.
  Result: **kept**. `survey` uses a flat list, `_find` tests a spot's tiles before building the placement. Mediolanum, 2 years, alone: 17.99 and 17.82 s before,
  15.31 and 14.82 after (16% faster). `history`, `decisions`, `actions` byte-identical, Mediolanum and Syracusae, 2 years (10 years not run).
  Wall time before the change: `survey` 2.5 s, `_find` 1.5 s.

**Closed again (22 December, after S20 to S24).** Patrik had reopened it for S20 to S24. Nothing large is left that one task can fix; `advance` is half of a game and flat (S17). Gains of a few percent are judged by `perf stat` instructions on the game process, not by wall time. Before that it was closed after S15 to S19, which Patrik asked for.
A full round (`--runs 3 --no-districts`, 12 games, 10.3, `eb611b6fb`): 33 s wall, unit tests included.

**Reading the engine (22 December, no run)** pointed at path finding (870 searches a month, counted in the saves). S9 measured it: not a single sample. Measure before the next guess.

**Stop and report when** a goal is reached, when two code tasks in a row give under 10%, or after six code tasks. Then back to step 10 in PLAN.md.

| Task | Mediolanum, 2 years, s | 10 years, s | What gave it |
|---|---|---|---|
| S8 (measure, forked dry runs) | 20.4 plain, 27.7 under cProfile | 142 (S6) | nothing changed |
| S14 (image ids remembered) | 20.8 to 17.5 (`advance` alone 16.6 to 12.2) | not measured | `assets.c`; Syracusae 3.1 to 2.2; results byte-identical |
| S10 (LTO, `-march=native`) | 17.5 to 17.1 (LTO), 16.9 (both) | not measured | nothing kept: under 5% |
| S13 (Python: `survey`, `_find`) | 17.9 to 15.1 | not measured | `land.py`, `planner.py`; results byte-identical |
| S15 (profile) | no change | not measured | `perf`: 78% of samples look up the victory video and sound files; unit tests: one test takes 29 s |
| S16 (no video or speech lookup under `FORK_SIMULATE`) | 15.6 to 5.4 | 38.6 after; before over 100 (stopped) | `video.c`, `speech.c`; results byte-identical |
| S17 (measure: where a game's time goes) | no change | not measured | Mediolanum 09-12 3.5 s, Valentia 5.1; `advance` 45-47%; table under S16 |
| S18 (unit tests: 300 maps over processes, a pass remembered) | `unit` 36 (S15) to 19-20 forced, 0.1 unchanged; `quick` Tarsus 2 years 3.1 | not measured | goal under 12 missed: one test_hands test takes 12.5 s in `ap/`; `--force` runs the tests |
| S19 (planner: tiles near industry and water worked out once per search) | 2 years: Valentia 4.8/5.1 to 5.1/5.1, Mediolanum0912 3.9/3.9 to 3.6/3.6; 10 years: 29.4 to 28.8, 42.9 to 27.9 (one run each, not alone) | `unit` 19.0 to 8.4 forced | `planner.py` kept, results byte-identical; a `land.survey` change (dilation, set counts) gave nothing on real grids, put back |
| S20 (the quarterly ledger row no longer scans and surveys the map for a "land" entry nothing read) | 2 years, alone, twice: Valentia 4.8/5.1 to 4.5/4.2, Mediolanum0912 3.9/3.6 to 2.7/2.7; 10 years, four side by side (one run): 34.2 to 29.7 all | not measured | `loop.py`, `ledger.py`, `land.summary` gone; `history`, `decisions`, `actions` byte-identical on four cities |
| S21 (no sound-effect lookup under `FORK_SIMULATE`) | 2 years, alone, twice: Valentia 4.2/4.2 to 3.9/3.9, Mediolanum0912 2.7/2.7 to 2.7/2.7 | not measured | `effect.c`; 10 years, all four byte-identical. strace of 2 years Valentia after: only `setup` and `ROME4` music names asked, once each, no city ambience |
| S22 (monthly water update) | built: skipped when nobody plays | Valentia 4.2 to 3.6 s, Mediolanum0912 2.7 to 2.7 s (2 years, twice each) | kept: four cities over 10 years byte-identical. First try (each tile once) stopped: `get_image` in `image_context.c` steps a variant counter on every call, so a player would see other pictures; normal play is unchanged |
| S23 (doctors skip the plague search while there can be none) | 2 years, alone, three times each: Valentia 3.6 to 3.6 s, Mediolanum0912 2.7 to 2.7 s: too small to see | not measured | reverted (below); first run: four cities over 10 years byte-identical; temporary check beside the old search: 2,351,945 calls, 76,488 with plague, 0 disagreements; **reverted: too small for six upstream files.** `perf` instructions, game only, 2 years, two runs: Valentia 13,689 to 13,549 M (-1.0%), Mediolanum0912 11,162 to 11,014 M (-1.3%), under the 2% rule (cycles 7,837 to 7,946 and 6,742 to 6,287 M) |
| S24 (image ids found by the two text pointers first, texts still compared) | 2 years, alone, under `perf stat`: Valentia 3.6 s, Mediolanum0912 2.7 s, both runs; 10 years, four side by side: Valentia 22.8, Mediolanum0912 24.6, Tarsus 27.9, Syracusae 7.2 s | not measured | kept: `perf` instructions, game only, 2 years, two runs: Valentia 13,689 to 13,373 M (-2.3%), Mediolanum0912 11,162 to 11,015 M (-1.3%), average -1.8% (rule: 1%); cycles 7,837 to 7,825 and 6,742 to 6,474 M, too noisy to judge; `assets.c` only; results byte-identical |

S8, the 27.7 s profiled run, largest first. S7 (fork as the default) was not done; `FORK_DRY_RUN=fork` was set by hand.

| Part | s | Calls |
|---|---|---|
| `advance` (the engine plays a month: 0.64 s each, the estimate was 0.15) | 15.4 | 24 |
| Python: `land.survey` (`_distances`, `_around`), cumulative, inflated by cProfile | 5.4 | 10 |
| Python: `planner._find` (`_place`, `_fits`), cumulative, inflated by cProfile | 5.1 | 15 |
| `look map` | 0.2 | 250 |
| dry runs (`act check`) | 0.2 | 17 |
| all other calls | 0.4 | 320 |

S9, Mediolanum, `advance` only, normal build, 24 months 16.6 s. `perf` is blocked here and gprof misses libraries (2.85 s of samples for 25 s), so: the
stack read with gdb every 0.2 s, **27 samples**, so shares are rough.

| Function (own time) | Share | Function (with what it calls) | Share |
|---|---|---|---|
| `__strcmp_avx2` | 40% | `figure_action_handle` (all walkers) | 81% |
| `asset_image_get_from_id` | 18% | `assets_get_image_id` (image looked up by name) | 62% |
| `map_terrain_is` | 7% | `figure_supplier_action` | 25% |
| `map_building_at` | 7% | `figure_dog_action` | 18% |
| `assets_get_image_id.part` | 3% | `route_queue_from_to` | 0 samples |

Six more at 3% own: `figure_prefect_action`, `walk_ticks`, `figure_action_handle`, `map_image_set`, `mdct_butterfly_first`. **The reading above was wrong:**
path finding is not the cost; walkers looking up their pictures by name is. That is S14.

After S14: a second gdb sampling got only 7 samples, too few for shares. `assets_get_image_id` is not in them; walkers (`figure_action_handle`) are
in 5 of 7, with no single function on top.

S15, profile with `perf` (measured, nothing changed). Throwaway `-O3 -g -fno-omit-frame-pointer` build, Mediolanum, 2 years, alone, one game,
`-F 499 --call-graph fp`, 15.3 s wall with startup, **6,584 samples**. On-CPU samples only, so sleeping is not seen. 79.1% of samples end in the kernel
(no kernel symbols); own time below charges them to the calling function.
S16: fixed what S15 found. 2 years, before/after: Mediolanum 15.6/5.4 s, Syracusae 2.2/2.2, Tarsus 4.0/4.0, Valentia 5.8/5.8.

| Own time | Share | With what it calls | Share |
|---|---|---|---|
| `fstatat64` | 60.8% | `fork_simulate_run` | 98.2% |
| `getdents64` | 11.7% | `fork_agent_run` | 97.2% |
| `close` | 2.5% | `plays_run_month` | 93.7% |
| `open` (libc) | 1.7% | `get_case_corrected_file` | 78.4% |
| `fight_plague` | 1.3% | `city_victory_check` | 78.1% |
| `readdir64` | 1.1% | `fstatat64` | 60.8% |
| `map_terrain_is` | 1.0% | `video_start` | 58.7% |
| `open64` | 0.6% | `window_video_show` | 58.7% |
| `map_routing_calculate_distances` | 0.6% | `load_av1` | 19.8% |
| `map_grid_is_valid_offset` | 0.5% | `load_mpg` | 19.4% |

(`main` and the start frames, about 99%, left out.) **The top:** `city_victory_check` opens the victory video and its sound, and nearly all of that is
`get_case_corrected_file` searching the disk for them: under `video_start` 19.4%, `load_av1` 19.4%, `load_mpg` 19.2%, and the intermezzo's sound 19.2%.
Guess, not checked: the run's city has already won, so this repeats and a run without a player needs none of it.
Shares of all samples: sound decoding (vorbis, ogg, mdct, SDL mixer, audio thread) 0.55%; drawing 0.47%; `assets_get_image_id` 0.53%; path finding
(`map_routing*`, `route_queue*`) 3.2%, `route_queue_from_to` 0 samples; file lookup 78%, waiting not measurable this way.

`bench.py unit`, each file alone (50 s in sum): `test_planner` 35.1 s, `test_hands` 13.1, `test_land` 0.5, `test_loop` 0.3, `test_arbiter` 0.2. Slowest
single tests of `test_planner`: `test_no_order_lands_on_another_building` 29.1 s, `test_six_cities` 3.8, `test_taken_tiles_are_not_reused` 0.6.

S17 (measured, nothing changed). 2 years, one game, today's build, after the builds had finished (one run each; load average still 5.9 from them). Mediolanum
09-12: 3.49 s; the build before S16 (`16ae3a310~1`) 3.64, same `history`, `decisions` and `actions`: **S16 did nothing to speak of there.** A first run
during the builds took 6.1 s (Valentia 9.2), so load moves these a lot. Timed with `perf_counter` around the calls and functions, no cProfile.

| Wall time | Mediolanum 09-12, s | share | Valentia, s | share |
|---|---|---|---|---|
| `advance` (24 calls, waiting for them included) | 1.56 | 45% | 2.38 | 47% |
| other game calls (556 and 803; `look map` 0.19 / 0.34, dry runs 0.03 / 0.28) | 0.61 | 18% | 1.06 | 21% |
| Python `land.survey` (8 and 10 calls) | 0.60 | 17% | 0.65 | 13% |
| Python `planner.district` with `_find` in it | 0 | 0 | 0.23 | 4% |
| `start.sh`: game start and save loading (it asks every 0.2 s) | 0.47 | 13% | 0.47 | 9% |
| other Python | 0.12 | 3% | 0.21 | 4% |
| Python starting up and imports (wall minus the timed part) | 0.12 | 3% | 0.10 | 2% |
| total | 3.49 | | 5.09 | |

Waiting and polling is inside the call rows, not apart. Estimate: wall minus on-CPU time of the game (perf samples / 499: 2.1 and 3.1 s) and of Python
(1.02 and 1.44 s) leaves 0.3 and 0.55 s; a guess, the game run under `perf` is another run and the two can overlap. Response file times are too coarse to measure it.

`perf -F 499 --call-graph fp`, game only, throwaway `-O3 -g -fno-omit-frame-pointer` build, whole game life: **1,068 and 1,547 samples**. Med = Mediolanum
09-12, Val = Valentia; counts with callees are share times total. (`main` and the start frames, about 97%, left out.)

| Own time, Med | samples | Own time, Val | samples | With callees | Med | Val |
|---|---|---|---|---|---|---|
| `map_terrain_is` | 62 (5.9%) | `map_terrain_is` | 98 (6.4%) | `fork_simulate_run` | 975 | 1450 |
| `map_grid_is_valid_offset` | 41 (3.8%) | `..._calculate_distances_water_boat` | 62 (4.3%) | `fork_agent_run` | 909 | 1377 |
| `fight_plague` | 38 (3.7%) | `..._exists_tile_in_radius_with_type` | 53 (3.6%) | `plays_run_month` | 810 | 1182 |
| `map_routing_calculate_distances` | 34 (3.2%) | `get_image` | 47 (3.2%) | `game_tick_run` | 792 | 1174 |
| `get_image` | 22 (2.2%) | `map_grid_is_valid_offset` | 46 (3.0%) | `figure_action_handle` (walkers) | 436 | 692 |
| `figure_service_provide_coverage` | 22 (2.1%) | `fight_plague` | 42 (2.9%) | `walk_ticks` | 160 | 258 |
| `memset` | 20 (1.9%) | `id_slot` | 40 (2.7%) | `figure_route_add` | 110 | 212 |
| `map_terrain_exists_tile_in_radius_with_type` | 20 (1.9%) | `ordered_queue_reorder` | 39 (2.7%) | `map_tiles_update_all_water` | 62 | 181 |
| `controls_sites` | 21 (1.9%) | `figure_action_handle` | 24 (1.7%) | `image_load_climate` | 104 | 104 |
| `add_desirability_at_distance` | 18 (1.8%) | `map_routing_citizen_can_travel_over_land` | 24 (1.7%) | `assets_init` | 102 | 102 |

Three largest of wall time (Med / Val): `advance` 45% / 47%, the other game calls 18% / 21%, `land.survey` 17% / 13%. Inside the game no single function is
above 6.4% own time.

## Not now

- Fewer cities, fewer years or fewer starts: faster, but it makes the verdict weaker, and noise is the bigger problem. Only Patrik decides that.
- Stopping a round early when an item is clearly worse: worth a look when the noise after 10.1 is known.
- A simplified city model that plays 10 years in milliseconds (people, goods and money by month, no walkers). It could sort out bad ideas fast, but it can't show whether
  pottery reaches a house, which is what step 10 is about, and it has to be checked against the real engine all the time. Only if the goals above are not enough.

**S25 (kept):** shorter first naps on both sides. 2 years, four runs each: Valentia 3.44-3.49 s to 3.05-3.13, Mediolanum0912 2.46-2.74 to 2.29-2.42; four side by side, 10 years, 28.2 to 27.2 s (one run each); processor time about the same; 12 files identical; stress 120,000 calls, 0 wrong. start.sh's 0.2 s ready poll not tried.
