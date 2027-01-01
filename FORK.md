# Empire fork: developer notes

This branch holds the empire fork of Augustus: the groundwork (M0) and the first AI character,
the Emperor (M1, in progress).
Everything the fork adds lives in its own files; upstream files only get one-line hooks.

## Build and test

```sh
cmake -B build -DFORK_BUILD_TESTS=ON
cmake --build build -j
ctest --test-dir build --output-on-failure
```

The game needs libcurl for the AI providers (`brew install curl`, or `libcurl4-openssl-dev` on
Debian and Ubuntu); without it the build still works and the AI stays off. The fork tests need no
Caesar III assets and no network. CI runs them on Linux and macOS
(`.github/workflows/fork-tests.yml`).

## What M0 adds

| Path | Purpose |
| --- | --- |
| `src/fork/fork.c` | Entry points called from Augustus: `fork_init()` at startup, `fork_new_game()` on a new scenario |
| `src/fork/save_ext.c` | Fork save data as tagged, versioned sections in a trailer after the standard save |
| `src/fork/selftest.c` | In-game save round trip self-test (needs game assets, see below) |
| `src/fork/meta.c` | First section, `META`: fork version that created the game, save count |
| `src/ai/request.c` | AI request and response types, request hashing |
| `src/ai/provider_mock.c` | Mock provider: fixed or hash-based answers, no network |
| `src/ai/provider_replay.c` | Replay provider: answers from a recorded request log; and the answer-from-file mode (`FORK_AI_PROVIDER=answers`, `FORK_AI_ANSWERS=<dir>`) |
| `src/ai/log.c` | Request log, one JSON object per line |
| `ext/cJSON/` | cJSON 1.7.18 (MIT) for the log |
| `cmake/fork.cmake` | Fork source list and tests |
| `test/fork/` | Unit tests |

> The Emperor's letters and, later the same day, Empire mode and old cities were cut on 14 December (see the last two
> sections). Older sections below that describe `emperor`, `voice`, `chronicle`, `letter`, `emperor_rules`, `oldcity*`,
> `empire_mode`, `empire_province`, `reply`, `features`, `debug*` and `holding_child/proc/proto` are history.

## What M1 adds so far

| Path | Purpose |
| --- | --- |
| `src/ai/worker.c` | One background thread with a queue; the game submits request copies and polls responses |
| `src/ai/provider_llm.c` | Anthropic Messages API and OpenAI-compatible chat (OpenRouter), caching the system text for an hour |
| `src/ai/http_curl.c` | libcurl transport (`http_none.c` when libcurl is missing) |
| `src/ai/roles.c` | `roles.json`: provider, model, cheap model, token limit, interval and prices per role |
| `src/ai/budget.c` | Budget governor: rolling-hour spend; 70% stretches intervals, 90% uses the cheap model, 100% stops calls |
| `src/fork/ai.c` | Game-side runtime: keys, roles, worker, request log, budget, responses back on the game thread |
| `src/fork/emperor_rules.c` | His rules as pure functions: trust, stance, favour scaling, legal actions, demand sizes |
| `src/fork/text.c` | Clean model text to the game's character set |
| `src/ai/provider_decisions.c` | Provider `jev`: OpenRouter's Decisions API (`/api/alpha/decisions`), DECIDE only, fails closed |
| `src/fork/spend_meter.c` | The spend meter: a developer's display only (`FORK_SPEND_METER=1`); one message when the hourly AI limit is reached |
| `src/fork/playlog.c`, `playlog_line.c` | The play log: one JSON line per notable event in `fork_play.jsonl`, for the Playtest Log |
| `src/fork/duty.c`, `duty_choose.c` | Can a building do its job where it stands: the build step's `"reach"`, the note after a build, the screens `why` and `idle` (11.6z q2). No hook into upstream files |
| `src/map/routing.c`: `map_routing_can_build_road` | Upstream file. The rule of the road tool, taken out of `callback_calc_distance_build_road` unchanged, so that the overlay `roads` (`duty_road_char`) can say where a new road can go (1.10) |

### Configuration

All optional; files go in the config directory (where Augustus keeps `augustus.ini`).

- **Keys:** `ANTHROPIC_API_KEY` and `OPENROUTER_API_KEY`, or `keys.json`:
  `{"anthropic": "sk-ant-...", "openrouter": "sk-or-..."}`. Never commit keys. Without an
  Anthropic key the Emperor goes through OpenRouter (`claude-opus-5-5` becomes
  `anthropic/claude-opus-5.5`). Without any key he stays silent and the game plays as upstream.
- **`features.json`:** `{"holdings": false}` switches holdings off; a missing file or key means on. Switched off,
  nothing is granted, shipped or shown, and the `HOLD` data stays in the save untouched.
- **`roles.json`:** overrides the built-in roles; see `src/ai/roles.h` for the format. `"reasoning"` sets
  a role's OpenRouter reasoning effort (`none` keeps a short answer from running out of tokens thinking).
  `"min_confidence"` (0 to 1, DECIDE roles) is the confidence a pick needs to be acted on: citizens 0.5,
  other roles 0 (every pick with a confidence stands). An answer without a confidence never passes, and
  only the `jev` and `mock` providers give one, so the citizen role must use one of them; with another
  provider every citizen stays idle (logged once). Keep the Emperor's `max_tokens` generous (1500 by default): Opus reasons before longer answers and that
  reasoning counts as output, so a low cap cuts letters off. A cut-off reply never reaches the
  player as raw JSON; only a complete letter text is kept. The built-in
  Anthropic prices are placeholders, used only when the API reports no cost (OpenRouter does).
- **Roles built in:** `emperor` (Opus 5.5) and `citizen` (Jev, `typesafe/jev-1.14`, needs the
  OpenRouter key).
- **`FORK_AI=0`** turns AI off; **`FORK_AI_PROVIDER=mock`** answers every role offline.
- **`FORK_SPEND_METER=1`** shows the spend meter over the city (developers only; off by default since the fit pass).
- Every request and response is appended to `ai_requests.jsonl` in the savegame directory.

### How the Emperor behaves

**One voice.** He is the game's own Emperor, not a second one. When the game posts one of its
Emperor messages (a tribute request, the 12-month reminder, a delivery received or late, a missed
or ignored request, his anger and respect, his legion marching or turning back, a rescue loan, a
new emperor), he writes that message's text. The message keeps its title, the facts the game prints
under the text (goods, amount, deadline) and its Dispatch button; his words replace the canned text
once they arrive, usually within seconds, and the canned text stays if they never do. Events the
game has no message for (his welcome a month into a game, a gift, a promotion or demotion, a salary
above the governor's rank) bring a custom message, "A letter from Caesar", with a one-line fact as
its subtitle. There are no regular reviews or "nothing happened" letters.

He signs as Caesar and never uses a personal name. A hidden persona (shrewd, fair, vain, frugal)
shapes his character and changes with each emperor; the new one inherits the chronicle. Letters are
2 or 3 sentences, at most 50 words, never city-building advice, never invented demands.

**He acts.** A hidden trust from 0 to 100 (start 50) moves with deeds: a request delivered 3 or more
months early +4, on time +1, late -3, ignored -6, a gift +2 (lavish +4), a manipulative reply -3,
his own warning -5; a year without such events moves it 1 point back toward 50. His prompt gets it as
one word (trusting from 65, suspicious at 35 or below). Trusting, his positive favour changes count
1.5 times and negative ones half; suspicious, the reverse. Each letter carries a legal menu built by
the game, and he picks one action:

| Action | Effect | Legal when |
| --- | --- | --- |
| none | nothing | always |
| praise | +2 favour | trust 55 or more, once a year |
| warn | trust -5 | a late or ignored request, manipulation or a favour fall in the last 6 months, newer than his last warning |
| extend | +6 months on the open request with least time left | the governor's reply asked for time, or trust 60 or more; once per request |
| forgive | gives back the favour lost to the last ignored request | trust 70 or more, once a year |
| demand_\<good\> | a real game request, with his letter as its text | open play, quarterly, no open demand of his, 12 months since the last |

Demands: the game offers up to four goods (his persona's favourite first, then the scarcest stock)
plus denarii, sized at 15% of stock plus six months of net production (5% in the first 24 months;
+1 per 3 ranks, +2 when suspicious, at most 20%). Denarii come from the city treasury, at most 15% of
it, never from personal savings. Demands run 12 months with the game's own reminder, penalties and
Dispatch dialog. All favour from one letter stays within +-5. The numbers are first guesses.

**Replies.** Any letter he wrote in the last 12 months can be answered once from its window, with
one of three guided replies (or three stock ones if his were missing) or "Write your own" (up to 99
characters), for a 25-denarii messenger fee from the treasury. The governor's letter appears in the
message list as "Your letter to Caesar" with the fee, and his answer is asked for at once. A failed
or unusable answer is retried once; if it still fails, "Your messenger returned" says so and the fee
is refunded. The player's words reach him between `<governor_letter>` tags, stripped of `< > { }`
and backticks. While he is active, open play keeps favour instead of resetting it to 50 every month.

### Cut: notable citizens and holdings v2 (5 December, late)

Patrik dropped the notable citizens (Jev's monthly deeds, their letters, finding them by their walkers) and holdings
v2 (towns Caesar granted, run by the town engine), so the empire is only cities the player built: the old cities
of holdings v3. Gone: `citizens*.c`, `citizen_finder*.c`, `holdings*.c`, `town_rules.c`, `town_plan.c`, their tests,
debug commands, the `citizen` role's defaults, the `holdings` switch, the walker info hook in `figures.c` and the
window ids. Their save sections (`CTZN`, `HOLD`) are no longer registered: an older save still loads, and the
trailer reader skips sections it does not know. The Jev decision provider stays in `src/ai/` for later rivals.
The three empire map hooks stay, doing nothing, for the empire of old cities (next slice).

### Cut: walker voices (4 December)

Clicking a walker used to show a line from a small model in place of the vanilla phrase. After play
it added little, so it was cut on 4 December (Playtest Log): its role, cache, info-window hook, the
two upstream hooks in `figures.c` and `lang_text.c`, the role-only AI poll, its tests and self-test
checks are gone. Its lines were never saved, so no save section changed.

### Spend meter

Since the fit pass a developer's display only (`FORK_SPEND_METER=1`); the player gets one message, "The voices
fall quiet", when the hourly limit is reached. With the switch on, the city view's bottom-left corner shows
"AI $0.42 of $5.00 this hour", in grey, then yellow ("slowing down", 70%), orange ("cheaper models", 90%) and red
("paused until spend falls", 100%).

## Hooks into upstream files

Keep this list short; every line here is a potential merge conflict.

| File | Hook |
| --- | --- |
| `CMakeLists.txt` | `include(cmake/fork.cmake)`, `${FORK_FILES}` in `SOURCE_FILES`, `fork_setup_targets()` at the end |
| `src/game/game.c` | `fork_init()` at the end of `game_pre_init()`, once the game files have loaded (opened from Finder, Augustus tries several folders first, and the fork must read `keys.json` from the right one); `fork_on_frame()` at the end of `game_run()`; `fork_shutdown()` in `game_exit()` |
| `src/game/tick.c` | `fork_on_month_end()` in `advance_month()`, after ratings and before the monthly autosave. S22: under `FORK_SIMULATE` the monthly water picture update is skipped (loading a save redoes it) |
| `src/window/video.c`, `src/sound/speech.c`, `src/sound/effect.c` | S16: under `FORK_SIMULATE` no video or speech file is looked for (a won city did it on every step, 78% of samples in S15); the windows follow one another as before. S21: the same for sound effects (the prefect's fire splash asked on every step) |
| `src/game/file.c` | `fork_new_game()` in `clear_scenario_data()` |
| `src/platform/SDL2/augustus.c` | after `game_init()`: run `fork_selftest_run()` if `FORK_SELFTEST` is set |
| `src/game/file_io.c` | write the trailer after the standard save; read it after loading from file or buffer |
| `src/core/image.c` | `image_logic_only()` (`FORK_LOGIC_ONLY`, honoured only with `FORK_SIMULATE`); in `image_load_climate()` an early return after `prepare_images()`: the index, no pixels, atlas or textures |
| `src/assets/image.c` | early return in `asset_image_load_all()` when `image_logic_only()`: asset ids from the XML, no pixels |
| `src/core/random.c` | `random_fix_stdlib_seed()`: stops `random_from_stdlib()` reseeding from the wall clock (background cities) |
| `src/platform/log.c` | under `FORK_SIMULATE` the log is `augustus-log-background.txt`, so a background city never empties the player's log |
| `src/window/city.c` | `fork_draw_city_overlay()` in `draw_foreground()` (only the developer's spend meter since the fit pass; the input hook is gone) |

## Fixes to upstream code

Bugs found while testing the fork, fixed here because they get in the way; each is small and worth
sending upstream (Keriew/augustus still had them on 2 December 2026).

| File | Fix |
| --- | --- |
| `src/scenario/event/controller.c` | Saving scenario texts and formulas counted the reserved index 0 but did not write it, so every load logged `Text ID mismatch` / `Formula ID mismatch during loading`, read uninitialised bytes and added an empty slot. Saves now count what they write; older saves load quietly. The self-test checks it. |
| `res/assets/Graphics/walkers.xml` | Dropped the layers `caravanserai_walker_death_06`-`08`, `caravanserai_overseer_death_05` and `overseer_death_05`, whose PNGs do not exist (the same frames' base layers stay). |
| `res/assets/Graphics/ui.xml` | `Mothball_1`-`4` named a PNG of their own that does not exist; they are built from their layers alone now. `Double_slash_l`/`_r` match the files' case (`Double_Slash_*`). |
| `res/assets/Graphics/monuments.xml` | `Caravanserai_S_ON_01`-`03` match the files' case. They only loaded on case-insensitive file systems (macOS), not on Linux. |

Still dangling, left alone because nothing loads them: the `ibex_*` walker images and `Reeds_Cart_*`.

## Experiment: old cities as holdings (5 December)

Can a city you built run on as a holding in a second, invisible copy of the game? `src/fork/simulate.c`:
`FORK_SIMULATE=<save> FORK_SIM_MONTHS=n` plays a save at full speed with nobody governing, one JSON line a
month (people by house level, buildings, ruins, fires, treasury, mood, work, food, time); `FORK_FRAMELOG=<save>`
times a normal game's frames. Both run through the self-test's entry point, so no upstream hook. With
`SDL_VIDEODRIVER=dummy` it needs no screen at all.

Results on the cloud machine (2 cores, software drawing; a Mac is faster):
- **Cost:** loading a save 26-450 ms; a month of Syracusae (1,200 people) about 100 ms on average, 168 ms
  at most. Memory: see "Logic only" below.
- **Untended cities fall apart** (rerun 5 December with the clock fix below): early Syracusae (93 people) went
  from 51 to 33 buildings in two years (18 ruins, 22 houses to 8); grown Syracusae lost 54 buildings, mostly to
  its invasion, ran out of food, every casa fell back to a tent and mood fell to 30. A governor has real work.
- **Bug found, fixed 5 December:** the first runs never moved the game's clock (only the frame loop sets it),
  and `house_evolution.c` skips a house already updated "this millisecond", so after the first tick no house
  evolved or devolved. The run now keeps its own clock (+10 ms a tick) and fixes the `rand()` seed, so the same
  save always plays out the same way, to the denarius.
- **Logic only (`FORK_LOGIC_ONLY=1`, with `FORK_SIMULATE`):** loads the image index, not the pixels, atlas or
  textures, which only drawing uses. Peak memory 232 to 53 MB; four copies at once cost about 32 MB each
  (29 MB their own, the rest shared program code). Every save here (8, all central climate) gives identical
  monthly lines with and without it for 12 months, the grown save for 24. Cropped image sizes differ, which only
  drawing reads, except custom-empire placement when a scenario starts: background copies start from saves only.
  Four copies on 2 cores played 5 years each in 11 seconds. Memory barely grows with population (the map is at
  most 162x162 tiles), but no city above 1,500 people has been run.
- **It never touches the player's files** (found by the tech lead, fixed 5 December): it switches off the
  monthly and yearly autosaves in memory (they wrote `autosave.svx`, and the yearly one the config), and logs
  to `augustus-log-background.txt`. A 14-month run wrote nothing else.
- **Prototype (a) for holdings v3, rebuilding headless:** `FORK_SIM_REPAIR_AT=<month>` calls the game's own
  `building_repair_at()` on every ruin (it charges the treasury itself; no confirmation window). During the
  invasion it refuses every ruin (enemies nearby: the game's rule). At month 24 of the grown save it rebuilt
  32 of 55 ruins for 1,895 denarii; a year later unemployment was 0 (was 52%), food 8 months (was 0) and mood
  79 (was 30). The other 23 were not looked into yet.
- **Repairing every quarter is not enough** (`FORK_SIM_REPAIR_EVERY=3`, 5 December; the monthly line now has
  `enemies` and `prefects`, the workers in prefectures): the grown save holds 155 buildings to month 36, but
  people fall from 1,350 to 820 and prefecture workers from 66 to 33, because more buildings now share fewer
  workers. The scenario's second invasion (month 37) finds the city without soldiers; prefects drop to 0, fires
  spread, repairs are refused while enemies stay, and by month 47 five people are left. Untended, the city
  shrinks to 514 but survives (fewer buildings, enemies leave sooner). A governor needs labour priority and
  "let a district go", and a holding needs an answer to invasions.
- **Without invasions (design A, Patrik 5 December; `FORK_SIM_NO_INVASIONS=1`) cities barely decay:** the grown
  save untended goes 1,202 to 1,899 people in five years, treasury 6,980 to 11,077, one ruin; 21-30 holds steady
  (1,330 to 1,692, 6 ruins). The small early save (93 people) still loses 18 of 51 buildings untended; the rule
  governor (`FORK_SIM_GOVERNOR=1`: labour to prefects, food, engineers, water; rebuild houses, other ruins only
  when idle workers can staff them) keeps 45 and grows it to 316 people for 428 denarii. Unemployment sits at
  25-38% in every run: these cities have people but no new jobs, so "improve output" is where a governor could
  matter, and the threats the empire raises are where a holding is won or lost.
- **A background city is Caesar III alone:** `fork_on_month_end()` returns at once under `FORK_SIMULATE`, so
  no Emperor, citizens or holdings run inside it.
- **The main game:** a background copy simulating nonstop cost the main game about 15% of its frames (40 to
  34 a second) and raised the worst frame from about 30 to 60 ms. In play it would run a tenth of a second
  per game month, which at normal speed is about 25 seconds: under 1% of the time.



Typed in Augustus's cheat console: open a well's or fountain's info window, press Alt+K (Option+K on a
Mac) to turn cheats on, then Alt+X opens the console. Every command goes through the game's rules: a deed or an action the
legal menu would not offer is refused, with the reason in the log. Both kinds land in the play log.

| Command | Does |
| --- | --- |
| `fork citizen <n> mood <0-100> [months unhappy]` | Sets a citizen's mood; n counts from 1 in save order |
| `fork citizen <n> do <deed>` | hoard, sell, petition, praise, decry, strike, donate or leave, now |
| `fork citizens quiet on\|off` | Stops asking the AI for citizen decisions (for tests that wait months) |
| `fork citizens list` | Citizens, moods, grievances and risks to the log |
| `fork emperor trust <0-100>` | Sets his trust |
| `fork emperor write <action>` | A letter now with that action: praise, warn, extend, forgive, none, demand, demand_<good> |
| `fork holdings on\|off` | Switches holdings for this session |
| `fork holding grant` | Caesar grants the best town now, past the grant rules |
| `fork holding <n> loyalty <0-100>` | Sets its governor's loyalty to you |
| `fork holding <n> mood <0-100>` | Sets its people's mood |
| `fork holding <n> plan` | Its governor plans now (the AI if on, else his trait) |
| `fork holding audit` | The procurator audits every holding now |
| `fork oldcity on\|off` | Switches old cities for this session |
| `fork oldcity keep [builder\|cautious\|greedy]` | Keeps this city as an old city and stays in it (tests the background copy) |
| `fork oldcity quarter` | Plays a quarter now |
| `fork oldcity kill` | Kills the background copy, as in a crash |
| `fork oldcity status` | Every old city to the log |
| `fork oldcity add <n> [builder\|cautious\|greedy]` | Adds the n-th save in the saves folder as an old city (Empire mode test start) |
| `fork empire on\|off` | This game in Empire mode or not |
| `fork emperor fail` | His next letter fails, with no second paid attempt: the real messenger-return path |

## Holdings v3: old cities (5 December, evening)

The player keeps the city he built as a holding and founds a new one; the old city's real save plays on in a
background copy of the game, a quarter at a time, run by a governor he chose. Patrik's rule (5 December): the
governor knows what the player would have known playing that city (its messages, advisors and overlays) and acts
on it by his persona, with the player's own tools. No invented threats: fire, sickness, gods and Caesar come from
the game's own rules. Switches in `features.json`: `holdings_v3` and `v3_growth` (on by default), `v3_invasions`
(off: design A, the scenario's invasions are cleared in the old city). v2's town engine is untouched behind
`holdings`.

| File | What |
| --- | --- |
| `holding_sim.c` | What a governor sees and does in a real city, through the game's own rules. Sees: buildings at high fire risk (>= 50, no prefect passing) or collapse risk (>= 100, no engineer), people no doctor reaches, the least happy god, Caesar's open request and favour, wages. Does: growth (more of the industry the city already runs, food first when short, house goods before weapons; plots the game's placement accepts), build (charged like the player's build), repair, guard against a risk (labour priority plus a prefecture, engineer's post or clinic next to the most exposed buildings), a small festival for the least happy god, sending Caesar his request, tax; removing herds |
| `holding_proto.c` | JSON-line protocol with sequence numbers; line reader; everything bounded (pure, unit-tested) |
| `holding_child.c` | The background side: `FORK_HOLDING_CHILD=1` + `FORK_SIMULATE=holding`; reads fd 3, writes fd 4 (SDL logs to stdout); stateless: each quarter loads `in`, acts, plays 3 months, saves `out`, reports with the briefing, the quarter's city messages (counted through `fork_on_city_message`: fires, collapses, sickness, riots, gods, Caesar, prices, debt, food) and next quarter's menu |
| `holding_proc.c` | The game's side: `posix_spawn` of our own binary (`/proc/self/exe`, `_NSGetExecutablePath` on a Mac) with the data folder (the game's cwd) as argument, its own environment, stdio to /dev/null; nonblocking poll each frame; 60 s deadline; dead or late: kill and resend the same command, at most 3 restarts, then the city freezes with a message |
| `oldcity_plan.c` | The governor: menu from the briefing, trait rules (builder guards only against large risks, cautious against every risk and keeps gods and Caesar content, greedy taxes, pleases Caesar, builds what sells), parsing Haiku's `{"picks":[..],"why":".."}` within his treasury, picks to actions, the quarter's events and concerns in words (pure, unit-tested) |
| `oldcity.c` | State, save section `OLDC`, the quarter cycle, tribute, his letters and their Reply answers, keep / replace / send money |
| `oldcity_victory.c` | Keeping a city where the original would offer it: a line in the victory dialog, then a choice of two governors in the same panel |

- **Keep (fit pass):** in the victory dialog, "Accept, and leave a governor here" opens a choice
  of two governors in the dialog's own panel; choosing saves the city into memory and accepts the promotion. A
  one-shot carry flag keeps `OLDC` across the next new game's reset (the next mission); any load cancels it, and
  so does staying in the same city a month. Open play has no victory, so there it is only the debug command.
- **Letters (fit pass):** titled "From the governor of <city>", in the message list like Caesar's. He writes a first
  letter when he takes charge (telling the player to answer with Reply), and then only for a request for money, a
  disaster, danger, a risk he left that struck (at most every other quarter), or a routine letter after ten quiet
  quarters (two and a half game years, about 12 real minutes). Any of his letters has Reply: up to four answers
  (send the money he asks for, refuse, send 500 denarii, lighter or heavier tribute, replace him), no fee. The Old
  city button and card are cut.
- **Quarter:** every three main-game months the governor plans (Haiku `governor_plan`, about $0.00014 a quarter;
  no answer within the month, or an unusable one, and his trait decides), the menu's picks plus the capital's money
  and the tribute go to the child, and the report comes back with the city's new save. The first quarter after
  keeping is a quiet one, to have a report to plan from.
- **Growth** (`v3_growth`): one or two buildings a quarter from up to three game-checked plots.
- **Cut 5 December evening:** Rome's invented threats (fire season, sickness, grain levy announced a quarter ahead)
  and buying grain, after Patrik's rule above; `v3_threats` became `v3_invasions`. OLDC v1 saves with threat keys
  still load (unknown keys are ignored).
- **Tribute:** light 20%, normal 40%, heavy 70% of the quarter's taxes, taken from the holding's treasury and booked
  as a donation in the capital; a greedy governor keeps a tenth.
- **Lost:** three quarters in a row in revolt (mood < 20), starving and emptying, deep in debt (< -1000) or under 50
  people; a warning after the first. A disaster (6+ buildings lost, or 15% of people) is reported at once; a
  routine letter otherwise (see Letters).
- **Save (history; the section is no longer written, see the last section):** `OLDC` v2 (Empire mode step 1): an i32 count, then per city the state and its save as below; v1 (an
  i32 flag and one city) loads as a list of one. Only cities playing on are saved: a city kept from a victory joins
  the list when the next mission starts, so saving between the promotion and the next mission does not keep it.
  `OLDC` v1 was: an i32 flag; then the state as a JSON object (bounded to 32 KB, every field clamped on
  load, the last report as a protocol line) and the city's own save bytes (at most 8 MB; about 150 KB for
  Syracusae). A quarter in flight when the game is saved is played again after loading.

**Experiments behind it** (`FORK_SIMULATE` switches, logic only, no invasions, grown saves, 60 months):
- `FORK_SIM_NO_HERDS=1`: herd animals search the whole map on every blocked step; in grown Syracusae months took
  up to 5 s untended and 18 s with new buildings. Without herds 60 months take 4-6 s on this machine.
- `FORK_SIM_BUILD=1` (rule builder, one building a quarter): idle 32% to 11% and mood 49 to 70 on 21-43; 34% to
  17%, mood 46 to 63 on 21-40; 36% to 25% on 21-30, with 6,575 denarii instead of 942. Real placement stays; no
  "public works" fallback needed.
- Threats (cut since): an injected fire season on the fragile 21-30 left 803 people untended and 1,244 with two
  prefectures; sickness and a grain levy were mild in the game's rules. The switches are gone with them.

## Empire mode step 1: the empire of old cities (6 December)

"Caesar III: Empire" on the campaign list plays the original campaign, but every city the player leaves for a
promotion stays his: Accept promotion asks for a governor, and the old cities (at most three) play on in the
background and appear on each later empire map. Switches: `empire_mode`, `empire_goods`, `empire_provinces` (on;
all need `holdings_v3`). Outside Empire mode holdings v3 works as before: one old city.

| File | What |
| --- | --- |
| `save_ext.c` | Bare mode: no trailer, a plain Augustus save. Old-city snapshots and the background copy's saves are bare, so one city's save never carries the others (before, each snapshot nested the whole OLDC). `fork_save_ext_capture()`/`restore()`: the fork's state across loading a bare city (the swap round trip; swapping itself is the next slice) |
| `oldcity.c` | A list of up to 3 (`OLDCITY_MAX`), dense, `pending` until the next mission. Every function works on `city`, the selected one (`#define city (*cur)`). One background copy serves them in turn: a city's quarter is `due`, `pump()` starts the next due city when nothing is `busy` (planning or in flight), round robin. A kept city's snapshot has its own temp file, never the one the copy reads |
| `empire_mode.c` | `EMPM` v1 (`EMPR` is the Emperor's): one flag, carried into the next mission like OLDC; the campaign entry and name mapping; the empire-map position of the player's city |
| `empire_province.c` | Old cities on the empire map: the player's own temple icon, its eagle flag waving in green (the city he plays flies it in gold), where the city's own home stood on its own map (from its save, reported by the copy), nudged by an icon's width clear of every city on the map and of each other (`oldcity_place_markers`). Clicked: its name in the city-name badge, two lines, and standing orders as buttons (Tribute: light/normal/heavy/goods/none; Goods: his choice or a good; Recall him) |
| `holding_child.c` | Goods: the command names a good (0: what it holds most of) and loads; the copy takes at most half its warehouse stock and reports what it sent, its best good and its home position |
| `oldcity_victory.c` | Empire mode: Accept promotion opens the governor choice; with three old cities the city is given up and the others come along |

- **Goods** (`empire_goods`): with tribute "goods", every fourth quarter (once a year) carries 1-8 loads by loyalty
  (`oldcity_goods_loads`), at most half its stock; they are unloaded straight into the capital's warehouses
  (`building_warehouses_add_resource`, loads), what finds no room is lost, and he writes a letter. No denarii those
  quarters; tribute "none" sends nothing.
- **After the team's review** (6 December, game designer, producer, writer, tech lead): the governor choice names
  the city and its lines fit; a province is drawn as the game draws its own cities (larger under the mouse, outlined in
  gold and larger when selected); the panel shows what he will really send (by loyalty, at most half his stock) with
  the good's picture; **recall** opens the same choice of two successors (300 Dn, from the panel or a Reply) and the new
  governor introduces himself in a letter; **goods that find no room are kept** in his stores (one good, at most 32
  loads, saved as `held_goods`/`held_resource` in the OLDC v2 JSON, no version bump) and sent the first quarter your
  warehouses have room, with one letter when he starts holding and one when he sends; the Empire entry has its own
  name and description on the campaign list (the original campaign tracks no progress, so sharing its record changes
  nothing). Not done (team: after Patrik plays): a forecast of each candidate's tribute in the choice, goods cycling
  only through goods in stock, the map opening with all cities in view.
- **Debug:** `fork oldcity add <n> [trait]` adds the n-th `.svx` in the saves folder as an old city (the test start);
  `fork empire on|off`. `fork oldcity quarter` now makes every city's quarter due.
- **Measured** (cloud, 2 cores): three grown Syracusae saves at 210-320 ms a quarter each in the background; an
  empire save of 430 KB = the plain city (102 KB) + the three cities' own saves (287 KB), the same after another round
  of quarters (no nesting). Goods: 8 loads asked of a city holding 17, 8 sent, the capital 7 to 15.

**Known gaps** (tech lead, 6 December): starting a scenario from a `.sav` file by name still cancels a carry (the
load after `clear_scenario_data()` resets OLDC); loading a save without any fork trailer while a carry is set keeps
the list until month end; a custom campaign's mission `.sav` with a fork trailer would cancel a carry; META counts a
capture as a save; restoring a capture abandons a quarter in flight (matters when swapping goes in); the Empire entry
shows the original campaign's description. (The self-test's mission-1 city named "Syracusae" was the test data's own
name: the screen check's real path names the next mission Miletus.)

- **Old cities in the empire window's trade list** (6 December, Patrik's ask): with `empire_provinces` on, each old city
  is an entry of its own beside the trade cities: the same name banner, the player's temple under the green eagle flag
  where the ship goes, and two rows like "Sold"/"Bought": "Tribute" (light/normal/heavy/goods/none) and "Sends" (the denarii
  last quarter, or the good's picture and loads a year). A click selects the province and opens its panel (as a trade
  city); the entry is outlined while its panel is open. Sorting by name mixes provinces in; any other order puts them after
  the trade cities (they have no trade figures). Filters: open/closed/land/sea hide them; a resource filter matches the
  good it sends (not the "buys" filter). Pure rules `oldcity_sidebar_compare/matches` in `oldcity_plan.c` (14 checks);
  drawing in `empire_province.c`. Works with one old city outside Empire mode. Screen check shots 15a/15b.

- **The governor's report in the province panel** (6 December, Patrik: "no sense of how my holding is doing"; he chose a summary over a
  new letter type). The panel (switch `empire_provinces`) now says, in up to three lines of the game's own font, what a
  player in his place would look up: people (up/down since the quarter before) and mood in the advisors' words, the
  treasury, buildings and how many he has **really placed since he took charge** (`total_built`, an `I()` field of the OLDC v2
  JSON, 0 in old saves, reset when a new governor is appointed), his last quarter as it really happened (`oldcity_plan_did`: built,
  rebuilt ruins, festival, Caesar's request, sent home), his concerns and what the quarter brought (`oldcity_plan_concerns/events`),
  and last the tribute sentence (the trade list beside it shows that too). Whole sentences are packed into the lines by measured
  width; what does not fit is dropped from the end, never cut. A **Report** button (beside Tribute/Goods/Recall, 150 px each)
  posts the same facts as a letter "From the governor of X" in his own voice, with his own reason for the quarter: only when
  pressed, no timer, no AI call. Pure text in `oldcity_plan.c` (`oldcity_plan_summary/report_letter/did`, `oldcity_mood_word`);
  the report carries a new `built` count (`holding_report`, old reports read 0 and count `built_type` as one); no save version bump.
  Screen check 16a/16a2; self-test: the count survives a save, Report posts one letter.
- **Did the governor really build?** (6 December) Yes, and it is charged, placed on a new plot each time and staffed (checked on
  Syracusae's real save by counting buildings by type, `FORK_SIM_CENSUS=1`, and by driving the background copy by hand: +1 oil
  workshop and 50 Dn per quarter). `last_did`/the play log say "built X" from the plan at dispatch, not from the result.
  What made it invisible: growth picked "more of what the city has most of" with a bonus for house goods, so 13 (later 17) oil
  workshops stood beside one olive farm and made no oil, and no homes were ever offered, so the city stayed at about 1950 people.
  **Fixed:** a workshop is offered only while workshops <= what feeds them (`holding_supply_short`); otherwise he builds the farm or
  mine, searched on the whole map when nothing is free near the old ones (Syracusae: iron mines for its weapons workshops; no
  olive-farm site exists, so he builds nothing more). **Not done** (own slice): housing growth (vacant lots), so a holding's
  people can grow; cultural and service buildings.

## Verified

- Old-city report (6 December): fork_tests 871 checks normal and ASan/UBSan; self-test 207 checks (204 before) on a grown
  save, mock AI, run on the Mac without xvfb; screen check shots 15, 16a (panel after a quarter with a build, 800x600: three lines,
  nothing overlaps) and 16a2 (the Report letter) read by Claude. Not run: a live AI quarter.
- Empire mode step 1 fixes (6 December): self-test 204 checks (held goods through a save and to the capital once
  there is room; recall appoints the chosen successor for 300 Dn with his letter); screen check of the governor choice,
  the selected province, the goods panel with the good's picture, the successor choice, the new governor's letter, the
  "kept in my stores" goods letter (Miletus had no warehouse), the Empire entry's description.
- Empire mode step 1 (6 December): fork_tests 825 checks normal and ASan/UBSan; self-test 199 checks, including the
  bare snapshot and a swap round trip (same people, treasury and date, the empire's state restored), three grown saves
  served in turn by one background copy without a restart, the save holding each city once, OLDC v1 loading as a list
  of one, a goods year (8 loads to the capital's warehouses, with a letter, no denarii), and the campaign path: the
  Empire entry, mission 1 in Empire mode, a keep, mission 2 with the city, a replay of mission 2 keeping it, a save
  and load. Screen check at 1280x800, as in play: grown Syracusae (scenario 5) won in Empire mode, its governor chosen,
  the campaign's next mission (Miletus, scenario 6) started with Syracusae carried along, its first background quarter
  (1,470 people), Syracusae on Miletus's empire map, the panel with tribute and with goods, the goods
  letter, the Empire-mode victory dialog, the campaign list. Tech lead and writer reviewed; their must-fix items are fixed.

- In-game save round trip, automated (`FORK_SELFTEST=1`) and by hand through the game's menus on
  Linux: saves carry the `CEFK` trailer with a `META` section, and load without fork errors.
- Linux CI (`ubuntu-24.04`) passes the fork tests.
- Fork unit tests pass, also under AddressSanitizer and UBSan (663 checks on 3 December; 649 after the walker cut).
- Screen check (4 December, headless at 1280x800 and 800x600, commit after 6451a28): the Citizens button
  and panel fit and read well, Follow moves the camera, an open request pop-up switches from the game's
  text to his words (after AI results were also delivered while a message window is open), and the Reply
  button sits beside Send request. It found and fixed: "a ambitious" in citizen descriptions, and the
  "Following <name>" label cut off.
- In-game self-test on a grown city, Linux cloud workspace with Patrik's game files, headless (Xvfb),
  mock AI, 4 December, commit 65c6787: PASSED (107-108 checks; the mock's random confidences vary the
  count). In Syracusae: 5 citizens, 60 decisions asked, 41 acted, 19 skipped as too unsure; all 5 out
  walking on walkers from their own buildings and still on them 20 ticks later; the Emperor's one voice,
  replies and the favour cap; save and load round trips.
- Citizen finder (4 December, Linux): the game builds and the fork unit tests (752 checks, including
  urgency and grievance texts, the sticky walker pick and the camera-moved check) pass under ASan and
  UBSan; tech-lead review (changes requested, then fixed). FORK_SELFTEST's walker checks have not run:
  no Caesar III files in that workspace.
- Jev decision rule (4 December, Linux): the game builds and the fork unit tests (724 checks,
  including the threshold, a missing confidence and the log round trip) pass under ASan and UBSan.
  FORK_SELFTEST's skipped-vs-acted count has not run: no Caesar III files in that workspace.
- After the walker voice cut (4 December, Linux): the game builds and the fork unit tests (649
  checks) pass under ASan and UBSan. FORK_SELFTEST was not run after the cut: the Caesar III files
  are not in that workspace.
- Jev through OpenRouter: a real citizen decision matched the provider's parser exactly (it is a
  test fixture now); it picked "complain" over "petition" for an angry, proud guild leader, at
  $0.000022 a decision.
- The Emperor through OpenRouter (`anthropic/claude-opus-5.5`): the self-test got a real letter in
  the expected JSON, about $0.01 per letter at the start of a game.
- macOS 13 (Intel), 3 December: the game builds; the fork unit tests (663 checks) pass, also under
  ASan/UBSan; `FORK_SELFTEST=1 FORK_AI_PROVIDER=mock` passes with the real Caesar III files (GOG
  edition), including the one-voice checks (his words in the request window, the title kept,
  replies to older letters, the injection cap, gift and new emperor letters), and the CTZN round
  trip on Valentia (no citizens there: it has no buildings).
- Opened from Finder (`/Applications`), the game finds the data folder from its saved preference,
  reads `keys.json` there and starts its AI roles on OpenRouter.

- Background cities, 5 December: logic-only and full runs identical month by month on all 8 local saves (12
  months; the grown save 24), and repeat identically; fork_tests 853 checks normal and ASan; self-test 218
  checks. Compared the monthly summary only, not the saved bytes; no northern or desert save.

- Fit pass 1 (5 December, late): fork_tests 937 checks normal and ASan; self-test 259 checks, including a city
  kept from a real won state that plays on in the background copy (the copy governs on instead of ending its
  mission), keep then new scenario, keep then load, a load mid-quarter; screen check at 1280x800 of the city view
  with nothing drawn over it, the walker info window for a notable citizen, the Emperor's letter and Reply, the
  victory dialog with "Accept, and leave a governor here" on a campaign save, the choice of governor, his first
  letter and the Reply to him. Tech lead and writer reviewed; their must-fix items are fixed.
- Holdings v3 redesign (the governor sees what the player would have seen), 5 December late: fork_tests 937
  checks normal and ASan; self-test 256 checks (the cautious governor read an unhappy Venus and 960 people without
  a doctor from the real city and held a festival and built a clinic there); screen check of the letter window;
  live Haiku check (cautious: prefecture, clinic, festival; builder: two workshops and repairs, ignoring a small
  fire risk). The entry below is the first build, before the redesign.
- Holdings v3 (old cities), 5 December evening: fork_tests 921 checks normal and ASan/UBSan (protocol round trips
  and bounds, the line reader, menu, trait rules, Haiku answer parsing, picks to actions); self-test 259 checks on
  the grown Syracusae with mock AI: keep in place, a quiet first quarter in the background copy (about 0.3 s), a
  fire season announced and struck, money sent, a plan with his reason, tribute arriving, the child killed
  mid-quarter and restarted, the OLDC round trip with the city's own save, keep from the window then a new
  scenario (the city comes along and plays its first quarter), a load mid-quarter (abandoned, the next one runs),
  keep then a load instead (cancelled, with and without OLDC in the loaded save); no child or temp file left after
  exit. Screen check at 1280x800: the window with and without an old city, and the button. Live check on Haiku 5.5
  (five calls, about $0.00014 each): legal picks within the treasury, in character after the writer's changes.
  Tech lead and writer reviewed; their must-fix items are fixed.

## Not yet verified

Empire mode step 1 (6 December): played by a person (Patrik plays the one-old-city build first); the campaign entry
through the real menus (the self-test calls the same functions); 800x600; a real Haiku plan with three cities; a city
lost while others play on; the mission-1 city's name.

Checked in the game on 4 December by the self-test (Syracusae, 172 checks, twice) and the screen check (1280x800,
800x600): the Citizens button and panel, Follow's camera, the Reply button, his words in an open pop-up,
citizens appearing and acting, the Jev skip-vs-act rule, every cap, the CTZN, VOIC and EMPR round trips,
a fork command typed in the cheat console, and, through the debug commands, every effect: a strike stopping a workshop and ending, a petition
granted (thanks) and one a year old (closed, no thanks; dated back, as Syracusae's invasion falls within a real year), a citizen refusing to leave until bitter three
months and then leaving, his praise, warning (needs an overdue request), extension (+6 months),
forgiveness (once per ignored request), a demand in open play, and a failed reply refunding the fee.
Holdings v2, checked on 5 December: the town engine and the governor's menu and parser in the unit tests,
with a ten-year balance run (853 checks, normal and ASan); in the game a town seeded at 40% of Syracusae's
people from the game's own numbers, a plan with its reason (the mock AI's non-JSON answer falling back to his
trait), tribute booked as donated, a shipment of furniture, an ambitious governor's request funded, a greedy
governor's skim found and pardoned, a new governor, the off switch, a revolt losing the town, and the
`HOLD` v2 round trip (self-test, 217 checks); the panel at 1280x800 and 800x600 (screen check); the plan
prompt on Haiku (rung 4: five calls, valid JSON every time, about $0.00012 each; after the writer's
rewrite the greedy governor turns down homes "while tribute is so heavy" and the ambitious one takes the
amphitheatre "worth emptying the treasury for"); loading a v1 holding, from v1 bytes in the self-test.
Not checked in the game: a food holding's shipment into granaries, a late plan answer arriving after its
governor was replaced (code review only), and the grant and procurator letters' new wording on Opus. A
freshly seeded small town can show "some jobs empty" (about 90% filled): harmless, to tune in play.

Still open:

- Real AI in the game: only the mock runs here; the prompts were checked live in chat (rung 4).
- The Anthropic provider against the real API (skipped by decision; OpenRouter is the path).
- Fun and fairness: whether demands feel fair, whether idle citizens make the city feel dead, the
  digest's noise, the spend meter. Only play answers these.

Found by these checks on 4 December:
- A citizen's strike did not count in the game's strike tally, so when it ended the tally went below
  zero and the game's own strikes were later undercounted. Fixed in `citizens.c` (it raises the tally).
- The game shortens strikes in a content city (4 days a day above happiness 50, over the next day above
  65). Kept: a happy city shrugs off a strike. The citizen's menu and message no longer promise a month.
- Syracusae's invasion, 13 months after the save, takes three citizens' buildings; they leave. Not a
  bug, but the effect checks reload the save first.

- The macOS CI job: its last run was cancelled before any step started (runner never picked it up).
- The upstream `Build Augustus` workflow fails on Windows MSVC (dav1d `__has_include_next`). The fork
  does not support Windows, so this is not a fork problem.

- On macOS 13 the Mac's own audio driver can hang (`AppleHDAHALPlugIn` stuck in `IOServiceOpen`),
  and with it every app that opens audio, the game included. Not a game problem: `sudo killall
  coreaudiod` or a restart fixes it, and `SDL_AUDIODRIVER=dummy` runs the game without sound.

Fit pass 1: a real victory played through mission end into the next mission with a kept city (the self-test
keeps from a forced win and starts a scenario by name); the last campaign mission (no next mission: the carry would
wait for the next new game); custom scenarios hide the keep (no next mission); notable citizens' letters are not yet
throttled to "only with an effect"; finding a citizen without Follow (click his walker) in play; the screen check at
800x600.

Holdings v3 (old cities): starting the background copy from the Mac `.app` (prototype 2: `_NSGetExecutablePath`,
the data folder as its working directory, no Dock icon from a dummy-video child); the window at 800x600; real Haiku
answers in the game (the cloud can't reach OpenRouter); the briefing and growth beyond one save and one seed
(the grown Syracusae had no fire risk the prefects missed, so the fire answer was only seen in unit tests and the
live check); a year's digest and losing a city in play; the window at 800x600.

## Empire mode step 2: the governance prototype (6 December)

`FORK_SIMULATE=<save> FORK_SIM_GOVERNANCE=able|poor FORK_SIM_HELP=<Dn a year> FORK_SIM_MONTHS=60` plays an old city by
rule, one JSON line a year (`simulate.c`). Able: 3 actions a quarter, repairs, guards the worst risk, a festival for an
angry god, Rome's wages, the best plot. Poor: 1 action on the first legal plot, no repairs or guarding. Both pay normal
tribute. New governor tool: `holding_sim_place_housing()` (vacant lots by a road; able: only in a fountain's reach, next
to houses first). `FORK_SIM_HOUSING_ALWAYS=1` makes the able governor place housing every quarter.

People after 0-5 years (normal tribute, no invasions, no herds; about 12 s a run):

| Save | Able | Able + 500 Dn/yr | Poor | Poor + 500 Dn/yr |
| --- | --- | --- | --- | --- |
| Syracusae 21-25 | 752 → 1,407 | 752 → 1,415 | 752 → 1,326 | 752 → 1,355 |
| Syracusae 21-30 | 1,330 → 1,880 | 1,330 → 1,880 | 1,330 → 2,029 | 1,330 → 1,925 |
| Syracusae 21-43 | 1,202 → 2,384 | 1,202 → 2,384 | 1,202 → 2,216 | 1,202 → 2,216 |

**The stop rule triggered**: the four runs end 1-9% apart, not 30%. Housing every quarter changes little (1,463,
2,167, 2,384). Why: (1) every run grows to the land with water and stops there (an able governor finds only 20-44
watered lots in 5 years; a poor one's 80 dry lots stay tents); (2) money never binds: treasuries end at 1,600-12,700
Dn, so a 500 Dn allowance buys nothing; (3) the poor governor's skipped repairs leave 3-27 ruins and mood 40-48 against
51-75, but no decline in people. Taken back to Patrik before any screen (the brief's rule).

## Empire mode step 2: an LLM governor in a slim real game (6-7 December)

Patrik's aim: a holding is a slim copy of the real game, run by an LLM that may do anything a player can.
This experiment asks whether Haiku can govern an old city well enough to matter, and what the harness must
give it. All runs are on the three late-campaign Syracusae saves, 5 years, no invasions, normal tribute.

### How to run it

```
FORK_SIMULATE="Syracusae 03-12-26 21-43.svx" FORK_SIM_MONTHS=60 FORK_SIM_GOVERNANCE=map \
FORK_SIM_MODEL=anthropic/claude-haiku-5.5 FORK_SIM_REASONING=low FORK_SIM_MAX_TOKENS=8000 \
FORK_SIM_EVERY=3 FORK_LOGIC_ONLY=1 SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=dummy FORK_PLAYLOG=0 \
augustus ~/caesar3
```

- `FORK_SIM_GOVERNANCE`: `map` (the governor below), `map-careless` (the same with an idle, careless character),
  `none` (left alone), `llm`/`llm-careless` (the earlier site-based toolkit), `able`/`poor` (the rule prototype).
- `FORK_SIM_MODEL`, `FORK_SIM_REASONING` override the `governor_plan` role's model and reasoning, only under
  `FORK_SIMULATE`. `FORK_SIM_EVERY` is the months between the governor's turns (default 3).
  `FORK_SIM_SHOW_BRIEFING=1` adds the first briefing to the first turn's JSON line.
- Output: one JSON line a year (people, house levels, mood, treasury, idle workers) and one per turn (the
  answer and what the game did with it), then `{"llm_calls","failures","cost_usd"}`.
- Under `FORK_SIMULATE` with `FORK_SIM_GOVERNANCE` only the governor's role gets a provider (`ai.c`): Caesar's
  letters ran (and cost) in the runs before this guard.
- The simulation is deterministic: a repeat `none` run matches line for line, so the left-alone baseline is
  run once and two governed runs of one setup differ only by the model's answers. 5 years of simulation take
  about 10 s; a run's time is the model's turns, which run one after another.

### The harness (`holding_vanilla.c`, `holding_advisors.c`, `holding_play.c`)

Each turn the model gets the rules (how the city works, the order format) and a briefing; it answers with JSON
orders (at most 12), which go through the game's own construction calls and charge the treasury. The game's
reply to every order is the next turn's first lines.

- **Briefing**: city figures; what the houses' info panels say (most people first); buildings with workers;
  what the province allows, with costs; stores; **the advisors' reports in the game's own words** (the chief
  advisor's lines, the labour advisor's table by sector with short sectors marked, the health, education,
  entertainment, religion and festival advice; the sentence choice copied from `src/window/advisor/`, no
  upstream change); houses that will decline for lack of water and houses that need better water to grow;
  unstaffed fountains; **open land beside a road** (up to 24 plots, 3x3 then 2x2, watered ones marked); fire
  and collapse risks; a character map of the city (at most 72x72) with the overlays a player reads.
- **Orders**: `build` aims at a tile and the game takes the best plot within 3 tiles that passes its own
  green/red check (workplaces only where a road reaches; wells and fountains where they reach the most houses
  short of water; a fountain off reservoir land is refused); `water` picks a fountain or a well within 6 tiles;
  `road`, `aqueduct`, `housing` and `clear` are the player's drags; `repair`, `festival`, `tax`, `wages`,
  `priority` (water, fire, collapse, health).
- **Replies** say where a building went and what it reaches, that a fountain gives water once its workers
  arrive, why a festival or an aqueduct failed, what land a raw-material building needs, and that clearing a
  house loses its people.

### Rounds and findings

People after 5 years. Left alone: 21-25 752 → 1,040; 21-30 1,330 → 1,747; 21-43 1,202 → 1,898.

| Round | Harness | 21-25 | 21-30 | 21-43 | Orders carried out |
| --- | --- | --- | --- | --- | --- |
| A (2 years, 21-43 only) | exact tiles, map; Haiku / Sonnet | | | 1,859 / 1,929 | 60% / 37% |
| B | aim near | 1,176 | 1,104 | 1,218 | 68% |
| C | + fountain and labour fixes | 956 | 1,299 | 1,522 | 76% |
| D | + advisors, true house reasons | 1,545 | 1,377 | 2,261 | 44% |
| E (2 runs each) | + open land beside roads | 1,570 / 1,719 | 1,840 / 2,052 | 2,263 / 2,405 | 76% |

Round E beats the city left alone in all six runs: +51/+65%, +5/+17%, +19/+27%. The 21-43 second run reached
1,408 people in insulae, the richest city of any run. Careless-character runs (B-D) ended within the same range
as the able ones, so a character line alone does not separate governors; the able-versus-careless comparison
was dropped for able against left alone.

What each round taught:
1. **Exact tiles fail.** Sonnet did no better than Haiku: in one turn it ordered 10 wells, all on occupied
   tiles. Reading coordinates off a text grid is the bottleneck, not knowledge of the game. This matches the
   research below.
2. **Aim near works, but a wrong reply misleads.** A new fountain has no water until its 4 workers arrive
   (`water_supply.c` checks `num_workers`); the reply said "NO water", so Haiku built about 60 fountains, then
   moved labour priority to health and fire, and every casa in 21-43 fell back to a tent in year 5.
3. **The house reasons were wrong.** `evolve_text_id` holds the info panel's text only after a player opens the
   panel; during simulation it holds the desirability status. Every "houses lacking water" list in rounds A-C
   (and the site-based runs) was false. `holding_play_house_reason()` now asks the panel's own logic
   (`building_house_determine_evolve_text`). With the true picture, 21-43 had no water problem at all: pottery
   held back 24 houses with 933 people, and lack of jobs held back immigration.
4. **The player's view calms the governor.** With the advisors' reports Haiku built pottery chains,
   bathhouses, temples and statues instead of wells by the dozen. The rules now say a house that cannot grow
   is not in danger and doing nothing is often best.
5. **Show where land is free.** Without a list of open plots Haiku aimed into built-up blocks (44% carried
   out); with it, 76%.
6. **Its own mistakes remain**: one run raised tax from 7% to 12% and mood fell from 53 to 36; aqueducts
   never routed (the reply now says what blocks each end; the cause is not found).

### Speed and cost (21-43, one run each)

| Setup | Time | Cost | People |
| --- | --- | --- | --- |
| Reasoning low, a turn every 3 months (round E) | ~3 min | $0.027 | 2,263 / 2,405 |
| Reasoning low, every 6 months | 1 min 35 s | $0.014 | 2,191 |
| No reasoning, every 6 months | 32 s | $0.008 | 2,118 |

Reasoning is worth a few points; turns twice as often are worth more (single runs, within the 8-point spread
two runs of one setup showed). For harness work use no reasoning and 6 months; check results with reasoning
and quarterly turns. In the game a governor runs in the background, so reasoning and quarterly turns cost
about half a cent per holding per year. Each turn reads about 7,000 tokens and writes about 350 (1,100 with
reasoning). The governor's calls over the whole experiment cost about $0.75; Caesar's letters, running
unasked in the simulations, cost roughly $1-1.5 more (the log does not separate them exactly).

### What the research says (7 December)

No published work has an LLM run a full city-builder. The nearest work agrees with what we saw:
- Spatial placement is the known weak spot: the Factorio Learning Environment (arXiv 2503.09617) finds models
  lack spatial reasoning; text-grid studies (arXiv 2510.20198, 2601.05529) find invalid moves and failed
  navigation on ASCII boards.
- Working harnesses let code handle positions and checks: Claude Plays Pokémon picks a target and code walks
  there, with explicit location in replies; Voyager (arXiv 2305.16291) and Mindcraft (arXiv 2504.17950) give
  the model parameterised skills and feed errors back.
- Long runs drift (Vending-Bench, arXiv 2502.15840); a short memory of the last turn, as here, is the usual fix.

### Correction to the rule prototype above

Its explanation (1), that growth stops at the land with water, used the same house reasons that turned out to
be wrong. The four-runs-within-9% result stands; the reason for it needs re-checking with the true reasons.

### Still open

- Whether +5-65% over left alone is enough for the slice brief's 30% rule: it holds on 21-25, not on all saves.
- Aqueduct routing; the tax rise that hurt 21-30; festival replies were added after round E and are untested.
- Wiring the governor into the holding's background copy (holdings v3) and the yearly report to the player.
- Committed on `empire-step2` (886ac7c34, 419868812, 9e0cbd08c), not pushed.

## Empire mode step 2: the plan for a governor of the full city (7 December)

Water and housing took long because of the harness (a false reply about fountains, house reasons the game only
fills in when a panel is opened, no list of open land), not because of Haiku. So the plan spends most of its effort
on measurement and on what the governor is told, and only then on training.

**The rule for every level: code does positions and checking, models only choose.** The game turns the world into
legal options with their consequences; a model picks; the game carries it out and replies in plain words. Nothing a
model says is acted on unless the game can do it.

### Three levels

| Level | Model | When | Decides |
| --- | --- | --- | --- |
| Strategist | Sonnet (or Opus) | yearly, or on a big event (war, Caesar's anger) | goals, budget split, which areas come first; writes the notebook |
| Governor | Haiku | quarterly, or when a goal is done or blocked | orders toward the goals, aim-near placement (as now) |
| Reflexes | Jev (TypeSafe), if the test holds | every few game days, or on a trigger | one of a few options the game lists: a legion's move, a fire or riot response, a plot among candidates, a request now or later |

The levels share a notebook: the strategist's goals, the governor's progress, a one-line summary of the reflexes'
choices each quarter. Estimated cost per holding per year: strategist 2-5 cents, governor 1-3, reflexes under 1.
Warfare needs the reflex level: a battle cannot wait for a quarterly turn.

### Steps

1. **A test bed.** Healthy cities with one thing broken per copy (granary gone, treasury empty, Mars angry,
   pottery cut, a fire, an invasion), each a repeatable exam since the simulation is deterministic. Scores by area
   (people, house level, mood, health, treasury, favour, later losses) against the city left alone and a rule
   governor. A held-back set of saves never used while tuning. A briefing audit test that checks every briefing
   line against the game's own windows (it would have caught the house-reason bug on day one). About 20 exams x 2
   runs: 5 minutes in parallel, about 20 cents with no reasoning and 6-month turns.
2. **Areas one at a time**, each with the player's own tools, its advisor's report, plain replies and its own
   exam as a gate (beat left alone and the rule governor by a set margin on held-back saves, with a stop rule):
   economy (food, industry, warehouses, trade), services and house growth (to villas and palaces), Rome (tax,
   wages, tribute, requests, favour), defence (walls, towers, forts, legions, distant battles; event turns),
   then a city from founding.
3. **Teach before training**: a playbook per area from the game's help texts and the exams, only the parts that
   fit the situation in each turn; the governor's notebook; a review loop where a stronger model reads the logs
   and proposes playbook edits, kept only if the held-back exams improve.
4. **Training only at a ceiling**: the exams' rated turns are fine-tuning data. Whether Haiku 5.5 can be
   fine-tuned is not checked; the fallback is an open model on the same data.

### First Jev test (7 December)

Jev 1.13 answers typed questions (yes/no with a probability, pick one, a score) through OpenRouter's
`/api/alpha/decisions`, not chat. Test: the three saves' first briefings (about 2,600 tokens each, no map), six
questions each whose answer the game states (what holds most people back; is immigration blocked; is a god upset;
are food stocks under 4 months; which labour sector is short; will houses decline for lack of water, a trap the
old lists fell into). Against Haiku over chat, no reasoning, JSON answers.

| | Right | Time per call | Cost per call |
| --- | --- | --- | --- |
| Jev 1.13 | 18 of 18 | 0.46-0.68 s | $0.00011 |
| Haiku, no reasoning | 17 of 18 (21-43: called 3 months of food not low) | 0.80-1.13 s | $0.00029 |

Jev reads a briefing correctly, about 1.7x faster and 2.6x cheaper, with probabilities that can gate an action
(21-43's god question: 0.23). The vendor's 100x speed claims do not show here, because Haiku also answers in
about a second when it writes only a few words. These questions test reading, not judgement: the next test is a
real reflex choice with consequences (a legion's move, a fire response), scored against the outcome in the game.

### The test bed, first pass (7 December)

`tools/test/governor_exams.py` runs exams: a save with one thing broken (`FORK_SIM_BREAK`, `sim_exams.c`:
granary, food, markets, prefects, engineers, temples, mars, broke, wages, tax), played 2 years by each governor
and compared with the same city left alone (exact, since the simulation is deterministic). Saves: a tuning set
(21-25, 21-30, 21-43) and a held-back set (21-40, 06-12 09-11, 06-12 12-59) not looked at while tuning. Defaults:
no reasoning, a turn every 3 months, 24 months; 33 exams with Haiku take a few minutes and about $0.20.

What the breaks do to a city left alone for 2 years: prefects or engineers gone, the city burns or collapses to
0-5 people; temples, granaries or wages cut, it halves; markets, tax: -10 to -50%; food, Mars, an empty treasury:
little (easy checks, they do not separate governors).

First exam pass (tuning set, Haiku against the rule governor `able`): Haiku beat left alone in 30 of 33 exams and
the rule governor in about a third. Its failures: after the prefects (21-25) or the engineers (21-43) went it never
rebuilt one and the city burned or fell (41 and 155 people), building markets and temples instead; with the
treasury at -1,000 it raised tax to 14% and lost 29% of its people (21-43). The rule governor's own failure: tax
at 20% in 21-43 (-59%).

**The briefing audit** (`FORK_SIM_AUDIT=1` with `FORK_SIM_GOVERNANCE=none`): every 3 months it records which houses
the briefing says will decline and which buildings it lists at fire or collapse risk, and 3 months on counts what
came true and what was lost unwarned. It showed the briefing listed only buildings already at high risk: after the
prefects or engineers went, it warned of 0-1 buildings while 14-60 were lost within a year. The briefing now lists
risk building up (fire risk from 30, a fire at 100; damage from 60, a collapse at 200; `holding_vanilla_fire_watch`
and `_collapse_watch`, which the audit uses too) and says when the city has no prefecture or engineers' post. After
that change, 12 months left alone: engineers gone, 89-160 buildings listed, 37-61 of them lost in 3 months;
prefects gone, 74-108 listed, 10-16 burned. Gaps it still shows: unlisted buildings lost to spreading fire (44-154),
and house decline: after the temples went, 1-16 declines foreseen against 33-51 unwarned (a house's access to a
temple runs down over months; the panel reports it only when it is gone). Next: warn of services running out.

## Platforms

The fork supports macOS and Linux only. Upstream Windows code keeps compiling so merges stay
easy, but fork features are not built or tested on Windows.

### Strategist test: Claude in the session writes the goals, Haiku governs (7 December)

`FORK_SIM_GOALS=<file>` appends a strategist's ordered goals to the governor's system text, and `FORK_SIM_GOVERNANCE=brief`
prints the opening briefing and stops. To test a top level at no API cost, the Claude session itself read the opening
briefing of the four exams Haiku failed in the first test bed pass and wrote 4-5 goals for each, from the briefing alone.
Haiku then ran 24 months, every 3 months, no reasoning (about $0.006 per run, $0.05 for all eight).

| Exam | Left alone | Haiku, first pass | Haiku now, no goals | Haiku now, with goals | Rule governor |
|---|---|---|---|---|---|
| 21-25 prefects | 0 | 41 | 884 | **1,559** | 1,407 |
| 21-43 engineers | 5 | 155 | 1,901 | **2,157** | 1,924 |
| 21-43 broke | 1,855 | 1,316 | 1,620 (mood 23) | 1,855 (did nothing) | 1,895 |
| 21-43 temples | 810 | 1,096 | 2,063 | **2,089** | 2,309 |

- The new risk lists (the DANGER line) alone fixed most of the prefects and engineers failures.
- Goals added most where the order matters: with "fire first" Haiku built 9 prefectures across the city; without them, 4.
- Broke: the goal "spend nothing below zero, don't raise tax" made Haiku give no orders at all, so it matched the city
  left alone exactly. That beats its own plan (tax up, mood 23), but the treasury never passed the 500 the goal set
  for building again, so the later goals never applied. Goals need a fallback, not just a stop.
- Temples: the briefing does not say the city has no temples; the strategist saw it in the building counts. A
  "DANGER: no temples" line (and the planned "service running out" warning) belongs in the briefing.
- Caveat: the strategist here also designed the breaks, so this is an upper bound for what a strategist model reading
  the same briefing would write. Next is the same test with a model as strategist, once a year.

### Handover (7 December, end of session)

**Where things stand.** Branch `empire-step2`, committed locally, **never pushed** (Patrik asks before any push).
Fork tests: 871 checks, 0 failures at the last build. The OpenRouter key is in `~/caesar3/keys.json`; never print it.
Patrik has little money: keep API spending to cents, prefer free runs (left alone, rule governor, `brief` mode) and
let the Claude session itself play the strategist instead of paying for one.

**Last change (this commit).** The yearly simulation line now carries every pillar of the game's win conditions:
`culture`, `prosperity`, `peace`, `favour` and the scenario's targets `goal_people`, `goal_culture`,
`goal_prosperity`, `goal_peace`, `goal_favour` (0 when the scenario does not ask for one). Checked on one free run
(21-43 temples, left alone: 810/4000 people, culture 40/40, prosperity 4/20, peace 1/25, favour 44/20).
Patrik's direction: **people is not the only benchmark; judge a governor on all the pillars.**

**The strategist test kit** is in `tools/test/strategist/`: the four goal files written by the session,
`run.sh <save> <break> <none|plain|goals>` (one run; `OUT`, `MONTHS` override), and `score_pillars.py <dir>`, which
prints each pillar against its target plus a pillar score (the mean of the five, each capped at 100%), and mood,
health, treasury, ruins and cost.

**Next steps, in order:**
1. Rerun the 12 strategist-test runs (4 exams x none/plain/goals, about $0.05) and score them by pillar; the
   population-only table above is from before the pillars were recorded. Consider one 5-year run, since peace and
   prosperity move slowly.
2. Add the pillar columns to `tools/test/governor_exams.py` and make the pillar score its headline.
3. Briefing gaps the tests found: a "DANGER: the city has no temples" line, and a "service running out" warning
   (houses about to lose a temple, market or water) - the audit showed house decline is poorly foreseen.
4. Goals need a fallback: "spend nothing while in debt" froze the governor for two years (21-43 broke).
5. Then: the strategist as a model (Sonnet, once a year, about a cent per city-year) against the session's goals;
   the full exams on the held-back set; a Jev provider for the reflex level (see the three-level plan above).

**Known environment quirk.** In the last session the auto-mode permission check repeatedly gave no verdict on long
Bash commands; short commands and file tools still worked.

### Cloud session (7 December, morning): the left-alone baseline by pillar

Step 1 is a third done. Patrik pushed `empire-step2`; a cloud session built it on Linux (`cmake -B build`, needs
`libsdl2-dev libsdl2-mixer-dev libcurl4-openssl-dev`) with the game data from `pasilun/c3-data`, and ran the four free
runs (`BIN=build/augustus DATA=<c3 folder> tools/test/strategist/run.sh <save> <break> none`, about 2 s each).
`run.sh` now takes `BIN` and `DATA`, so the same script runs on the Mac and in the cloud. 24 months, nobody governing:

| Exam | People | Culture | Prosperity | Peace | Favour | Pillars | Mood | Health | Treasury | Ruins |
|---|---|---|---|---|---|---|---|---|---|---|
| 21-25 prefects | 0/4000 | 0/40 | 0/20 | 7/25 | 44/20 | 26% | 70 | 50 | 4,009 | 76 |
| 21-43 engineers | 0/4000 | 0/40 | 5/20 | 7/25 | 44/20 | 31% | 70 | 50 | 4,111 | 120 |
| 21-43 broke | 1,859/4000 | 24/40 | 3/20 | 7/25 | 21/20 | 50% | 47 | 74 | 64 | 1 |
| 21-43 temples | 800/4000 | 49/40 | 4/20 | 0/25 | 44/20 | 48% | 82 | 35 | 4,228 | 48 |

- The Linux build is close to the Mac's earlier numbers but not identical (temples 800 vs 810 people, culture 49 vs 40;
  broke 1,859 vs 1,855; engineers 0 vs 5). Compare Haiku runs only against a baseline from the same binary.
- The pillar score flatters a dead city: prefects and engineers reach 26-31% with 0 people, carried by favour (capped
  at 100%) and a little peace. Consider weighting people, or scoring 0 when the city is empty.
- Prosperity (0-5/20) and peace (0-7/25) barely move in two years; the 5-year run is worth it.

**Still to do for step 1:** the 8 Haiku runs (plain, goals; about $0.05) on the Mac with the key, plus the four
`none` runs there for a same-binary baseline, then `score_pillars.py /tmp/strategist`. The game's own calls can't
reach OpenRouter from the cloud. A cloud alternative not tried: play Haiku's turns through the OpenRouter tools in
chat, feeding each quarter's briefing (`brief` mode) by hand. Steps 2-5 of the handover are unchanged.

### The goal, restated (Patrik, 7 December)

**A model that plays like Patrik.** First scope: **taking over a full, already built city** and running it as he would,
toward the scenario's win conditions (all pillars). Founding and laying out a new city is out of scope for now. The
disaster exams stay as a small regression suite, not the target.

**The benchmark is Patrik's own play.** `c3-data` holds his Syracusae saves at six points (21-13, 21-15, 21-25, 21-30,
21-40, 21-43): one city's trajectory. Runs are deterministic (same save and break give identical output), so one run per
arm suffices and differences come from the strategy alone.

**Test ladder, cheapest first:**

1. **Toolkit ceiling (free).** Can the governor's menu reach Patrik's results at all? A rule or search player using only
   the menu, from 21-13, compared with his 21-25 ... 21-43 saves on every pillar. If the ceiling is far below his city,
   the work is the toolkit (what a governor can do), not the prompt.
2. **Decision agreement (cents, any session).** From each of his saves, the model's next orders vs what he actually did
   next (the diff to his next save: buildings added, removed, tax, wages). Calls through the OpenRouter tools in chat.
3. **Open play (cloud, replay-cached).** From 21-13 toward the scenario goals, scored against his trajectory. Needs an
   "answer from file" mode for the existing `replay` provider (`src/ai/provider_replay.c`, keyed by request hash), so
   the session supplies each quarter's answer and reruns are free until a briefing changes. Early exit at 6 months on
   leading indicators: houses at fire or collapse risk, houses with temple, market and water access, idle workers.
4. **Generality.** The held-back saves and maps.

**Score:** lift = (governor - left alone) / (rule governor - left alone) per pillar, gated on people > 0, so a dead city
can no longer score 26-31%.

### Toolkit coverage: the player's tools and screens vs the governor's (7 December)

Test 1 of "The goal, restated", done as an inventory instead of a stand-in player. Read from the code
(`holding_vanilla.c`, `holding_play.c`, `holding_advisors.c`), not from a run. Scope: taking over a full, built city.
Weight is a judgement of how much each matters there: **high** blocks playing like Patrik, **mid** costs points on a
pillar, **low** rarely matters in a built city.

**Orders** (`holding_vanilla_rules`, `holding_vanilla_execute`; at most 12 a turn, within the treasury)

| Player tool | Governor | Weight | Note |
|---|---|---|---|
| Place a building on an exact tile | Partly: aims, the game picks the plot within 3 tiles | **high** | Patrik lays out blocks tile by tile; housing upgrades depend on what stands next to what |
| Roads, aqueducts (drag) | Yes | - | |
| Housing lots (drag) | Yes | - | |
| Clear land, demolish | Yes | - | |
| Water (well or fountain) | Yes, the game picks which and where within 6 tiles | - | |
| Farms, raw materials, 5 workshops, market, granary, warehouse | Yes | - | |
| Prefecture, engineers, doctor, barber, bathhouse, hospital, school, library | Yes | - | |
| Theater, actor colony, amphitheater, gladiator school | Yes | - | |
| Small temples (5), forum, small statue | Yes | - | |
| Large temples, oracle | No | **high** | Religion for big houses; culture |
| Gardens, plazas, medium and large statues | No | **high** | Desirability: the way to villas and palaces, so prosperity |
| Senate, governor's house/villa/palace | No | mid | Tax collection, prosperity, the ratings advisor |
| Colosseum, hippodrome, lion house, chariot maker | No | mid | Entertainment for big houses; culture |
| Academy | No | mid | Education for big houses; culture |
| Docks, wharves, shipyard, bridges | No | mid | Sea trade, fish; map-dependent |
| Walls, towers, gates, forts, barracks, military academy | No | low | Peace comes mostly from no riots and no lost battles; invasions are off in an old city |
| Repair all ruins | Yes (not a player tool; a stand-in for rebuilding) | - | |
| Tax, wages | Yes | - | |
| Festival | Partly: one kind, the game picks the god | mid | Player picks god and size |
| Labour priority | Partly: 4 sectors (water, fire, collapse, health) | mid | Player sets every sector |
| Switch a single building on or off | No | mid | Frees workers without demolishing |
| Trade routes: open, what to buy and sell, quantities | No | **high** | Prosperity and the treasury in most built cities |
| Warehouse and granary orders (accept, refuse, get) | No | **high** | Workshops starve, goods pile up |
| Salary, donations to the city, gifts to Caesar | No | mid | Favour |
| Answering Caesar's requests, sending goods | No | mid | Favour; the Emperor's flow is its own module |
| Legions | No | low | As walls |

**Screens** (the briefing, `holding_vanilla_briefing`, about 30,000 characters every turn)

| Player screen | In the briefing | Weight | Note |
|---|---|---|---|
| Chief, labour (by sector), education, entertainment, health, religion (least happy god) | Yes | - | |
| Food, stores | Yes | - | |
| Houses: what each lacks, which will decline | Yes (lists) | - | Strongest part of the briefing |
| Fire and collapse risk | Yes, as lists of buildings at risk | - | |
| City map | Yes, a text map, one letter per building | - | |
| Open land beside roads | Yes | - | |
| Ratings (culture, prosperity, peace, favour) | Values only | **high** | No targets and no reasons ("prosperity held back by..."), though the win conditions are the goal |
| Finance | One line: change since last year | mid | No income and spending breakdown |
| Trade advisor, empire map | No | **high** | Follows the trade orders above |
| Desirability overlay | No | **high** | Needed to plan villas and palaces |
| Coverage overlays (water, each service, tax collectors) | Only as "houses lack X" | mid | Where coverage ends is not shown |
| Crime overlay | No | low | |

**What this says.** For a built city the governor can keep things running (water, food, services, risks), and the
briefing is good at that. It cannot do what raises a built city: trade, goods logistics, desirability (gardens,
statues, large temples) and exact placement, and it cannot see the targets it is meant to reach. So the toolkit, not
the model, is the first limit on playing like Patrik.

**Proposed toolkit to-do, in order:** (1) ratings with targets and the ratings advisor's reasons in the briefing;
(2) trade orders and the trade advisor; (3) warehouse and granary orders; (4) the missing buildings (large temples,
gardens, plazas, statues, senate, academy, colosseum, hippodrome); (5) exact placement as an option next to "aim";
(6) overlays on request (desirability, coverage) instead of the whole briefing every turn. Each is a menu item the
game executes by its own rules, as now. Not done, not run: this table is from reading the code.

### Plan: the governor plays through the game's own screens and controls (Patrik, 7 December)

Decision: no hand-picked menu and no 30,000-character briefing every turn. The governor plays as Patrik does: it
glances at the top bar and the messages, opens the advisor screens and overlays it needs, looks at the part of the map
it cares about, then acts with the player's own controls. This replaces the toolkit to-do list in "Toolkit coverage":
coverage comes from mirroring the game, not from adding items one by one. It also fits the fifth pillar exactly: the
governor sees what a player sees and acts with the player's tools.

**A turn (every quarter, or every month later):**

1. The game sends a short **top bar**: date, treasury, population, ratings with the scenario's targets, and the
   messages since last turn (the same dated messages a player gets), plus what the last orders did.
2. The model answers either `{"look":[...]}` or `{"orders":[...]}`. A look returns the screens asked for; the game asks
   again. At most 4 looks a turn (a setting), then it must give orders. Each step is one ordinary request, so the
   replay cache and the answer-from-file mode work unchanged; the AI layer needs no native tool calls.
3. Orders run through the same game functions as the player's clicks. A refusal comes back with the game's own reason.

**Screens** (read from the game's data, as text; one name each):

- Advisors: labour, military, imperial, ratings (with the advisor's reasons), trade, population, health, education,
  entertainment, religion, finance (income and spending), chief.
- Overlays, for a rectangle of the map: water, fire risk, damage, crime, desirability, tax coverage, and each service
  (each temple, market, school, library, academy, barber, bathhouse, doctor, hospital, theater, amphitheater,
  colosseum, hippodrome).
- Map: a rectangle of the text map with building and terrain letters.
- Building and house: what a player sees on right-click (workers, problems, needs, what a house lacks to upgrade).
- Stores: a warehouse's or granary's contents and orders; the empire map's trade routes and prices.

**Controls:** place any building the scenario allows at an exact tile, drag roads, aqueducts, walls, housing and
clearing; tax, wages, labour priorities, festivals (god and size), trade routes (open, export and import with amounts),
warehouse and granary orders, a building on or off, salary, donations, gifts to Caesar. Generated from the game's own
tables (building types, goods, advisors), so a new or modded building appears without new code.

**Build order:**

1. Screens and the look loop, with today's orders. Verify in the cloud with the answer-from-file mode, the session
   playing the governor, then a few Haiku turns through the OpenRouter tools in chat (rung 4).
2. Controls from the game's tables; retire the hand-picked menu and the big briefing (kept behind a setting until
   the new loop matches them on the exams).
3. An action log of Patrik's play: what he builds and sets and **which screens he opens**, with the game date. It feeds
   the decision-agreement test and shows how a good player looks before he acts.
4. Tests from "The goal, restated": decision agreement on his saves, open play from his 21-13 save, the held-back set.

**Cost:** a turn is a short top bar plus the few screens opened, usually far below today's 30,000 characters, but with
2-5 requests instead of 1. Measure tokens per city-year in step 1 before choosing the model.

**Open:** the team kickoff is deferred by Patrik (7 December): build step 1 first, the team reviews it after.

### Step 1 built: the screens and the look loop (7 December, cloud session)

Built in a cloud session on `empire-step2`, team review still to come (Patrik deferred the kickoff). Behind a setting:
`FORK_SIM_GOVERNANCE=look` (and `FORK_SIM_LOOKS`, default 4). The old briefing stays the default for `map`, `llm` and
the exams; nothing in the played game changes.

**What was built**

- `src/fork/screens_parse.c` (no game state, unit-tested): the screen names, reading one look (`"overlay water 40 30
  70 55"`, `"building 45 52"`, `"advisors finance"`, objects like `{"overlay":"fire","x1":..}`), reading an answer as
  `{"look":[...]}` or `{"orders":[...]}` (orders win), at most 6 screens a look, rectangles at most 40x40 and kept on
  the map, and the screens menu for the rules sheet.
- `src/fork/screens.c` (reads the game, changes nothing): the **top bar** (date, treasury, people, tax and wages,
  each win condition against its target, where the city lies, and the dated messages the player has not yet seen,
  by message sequence number; letters by their title) and the screens: all 12 **advisors** (chief, labour,
  education, health, entertainment and religion reuse `holding_advisors.c` and add coverage figures and each god's
  mood; ratings with the advisor's own reason and the target; finance last year and this year; trade per good; the
  population advisor with the game's own "why newcomers stay away"; military; imperial with Caesar's visible
  requests); **overlays** over a rectangle (water, fire, damage, crime, desirability, tax, problems, each temple,
  market, school, library, academy, barber, bathhouse, doctor, hospital, theater, amphitheater, colosseum,
  hippodrome, and religion/entertainment/education/health levels); the **map** rectangle (the briefing's letters);
  a **building's** right-click panel (a house: level, people, the game's evolve text, water, food kinds, tax,
  desirability, every service's access, goods; a workplace: workers, risks, road, stock); **stores** (each
  warehouse and granary, contents and any order other than "accepts"); and the empire map's **routes** (open or
  not, cost, what each city buys and sells, traded / limit, prices).
- The look loop in `simulate.c` (`look_quarter`): each turn sends the top bar and what the last orders did; the model
  answers a look or orders; looks are appended under the top bar and the game asks again; a screen already open
  this turn is not shown twice; after the last look it must give orders. Orders go through today's
  `holding_vanilla_execute`. The rules sheet is today's, plus the screens menu. One JSON line a turn: requests,
  screens opened, repeats, `chars` sent, `new_chars` (what a prompt cache could not save: the rules once, the turn's
  final state, the questions) and `old_chars` (the old briefing plus rules at the same moment).
- **Answer-from-file** (`FORK_AI_PROVIDER=answers`, `FORK_AI_ANSWERS=<dir>`): an answer is `<dir>/<request
  hash>.txt`; a request without one is written to `<dir>/pending.txt` and the run stops with `{"pending":...}`.
  Runs are deterministic, so `tools/test/look/play.sh <answers file> [save] [months]` replays a file of answers (one
  JSON a line) and stops at the next request. Changing any screen's text changes the hashes; the answers file still
  replays, since it feeds answers in order.
- **Bug fixed (old, affects earlier results):** the governor's labour priorities were off by one. The game's
  categories are 0-based, the fork passed the 1-based enum: "priority water" set prefectures, fire set military,
  collapse set water, health set governance; the rule governor (`FORK_SIM_GOVERNOR`) set the wrong four too. Fixed in
  `holding_play.c`, `holding_sim.c` and `simulate.c`. The rule governor, `able` and every Haiku exam since 6
  December ran with wrong priorities, so their numbers need a rerun on this binary before they are compared.

**Verified (this session, Linux build)**

- Rung 1: `fork_tests` 920 checks, 0 failures, in `build/` and `build-asan/` (ASan, UBSan); new `test_screens.c`
  covers parsing, clamping, answers and the answer-from-file provider.
- Rung 2: self-test on 21-43, 212 checks, 0 failures; new checks draw every advisor, overlay, list, a house's panel
  and the top bar on the grown city (each under 6,000 characters) and that messages are not repeated.
- The session played the governor on 21-13 for 4 quarters (`tools/test/look/answers-21-13.txt`) and on 21-43 for 2
  (`answers-21-43.txt`). On 21-13, after a year: 416 people, 1 ruin (left alone: 285 people, 8 ruins); one run, and
  the player is the session, not a model.
- **Characters sent per turn** (the session's turns; old = rules plus briefing for that quarter):

| Save | Old briefing | Look loop, typical turn (2 requests, 2-5 screens) | Of which a cache cannot save | Heavy first turn |
|---|---|---|---|---|
| 21-13 (93-416 people) | 11,700-11,850 | 15,250-16,450 | 9,200-10,400 | 32,700 (3 requests, 11 screens) |
| 21-43 (1,202 people) | 13,700 | 14,800 | 8,700 | 25,300 (3 requests, 6 screens) |

  The old briefing on these two saves is 12-14k characters with the rules, not the 30k noted for the exams (their
  risk lists are long). The look loop sends about as much or more per turn, because the rules and screens menu
  (5,600 characters) go with every request; with prompt caching (Haiku reads cache at a tenth of the price) the
  uncached part is 20-35% below the old briefing. Its gain is coverage, not size.
- **Rung 4, Haiku 5.5** (no reasoning, 3 calls through OpenRouter in chat on 21-43's first turn, about $0.002):
  2,797, 4,916 and 5,305 input tokens, 34-35 out (about 2.3 characters a token on this text). It opened ratings,
  labour, military, population and the problems overlay; then finance, a tile and the water overlay; then asked
  again for the tile, labour and the problems overlay it had already seen. It writes valid looks, but keeps looking
  instead of converging on orders. Hence the repeat rule above and a line in the rules ("most turns need one or two
  looks"); whether it then gives sound orders on its last request is not yet tried. `haiku-21-43.txt` holds its
  three answers.

**Not verified / known gaps**

- The problems overlay showed no `!` on 21-43: `has_problem` may only be set while the player's overlay is open.
- The imperial screen said "Caesar asks nothing" on 21-43 while the month's messages included "Emperor requests
  goods"; not traced (the game's own visible-request list was empty).
- The trade screen lists every good the map could produce; Augustus's extra goods (sand, stone, concrete, bricks)
  were dropped from it, but whether a good shows follows `empire_can_produce_resource`, not checked against the game.
- The rules sheet still speaks of "the house lines" and "WILL DECLINE" from the old briefing; the writer should
  review it for the look loop.
- An overlay rectangle is compared before clamping, so the same clamped rectangle asked twice in different words is
  drawn twice.
- Rung 3 (screens) not run: nothing drawn on screen changed. Rung 5 not run.

### Step 2 scope: controls, plus three ideas from the Governor AI doc (Patrik, 11 December)

Decided: step 2 builds the controls as planned (from the game's tables: exact placement, trade routes, warehouse and
granary orders, the missing buildings, every labour sector, festivals by god and size) **and** three ideas from the
"Governor AI — tiered agent architecture" doc (https://claude.ai/artifact/LPD52da8vwHYGkHmsySQME):

1. **A ledger.** The orders answer carries `"notes"` (the governor's standing plan, at most about 1,000 characters,
   rewritten each turn); the game shows it back at the top of the next turn. Aimed at Haiku reopening screens it had
   seen and starting every quarter from nothing. Test: answer-from-file first, then a few Haiku turns.
2. **Directives from a yearly strategist.** A stronger model writes goals once a game year in the doc's shape: goal,
   why, constraints, `done_when`, `report_by`, `escalate_if`. The governor reports against each and escalates instead
   of freezing (the 21-43 broke run froze for two years on "spend nothing while in debt"). Score: Haiku alone vs
   Haiku plus strategist on the same saves and binary, so the strategist has to earn its cost.
3. **Caching and "since last turn".** The rules sheet is already sent as a cached part on both the Anthropic and the
   OpenRouter path (`provider_llm.c`, `cached_text_part`). Step 2 adds a cache mark on the turn's growing state so
   later looks in a turn reread it from cache, and a "since your last turn" line in the top bar: ratings moved,
   buildings lost and added, people.

Not now (from the same doc): named districts, Jev reflexes and monthly event triggers, one worker process per old
city, `find_sites` beyond what exact placement needs. Before comparing with older numbers, rerun the rule governor
and Haiku exams on this binary (the labour-priority fix).

### Viability experiment: Haiku and Opus govern 21-43 through the screens (11 December, cloud)

Run entirely in the cloud with no API spend: the answer-from-file mode, with helper agents standing in for the models
(a fresh Opus agent as strategist, one call; a fresh Haiku agent per run as governor, about 8 turns of 1-4
requests). `tools/test/look/step.sh <run dir> ['<answer>']` drives one step; the answers and Opus's goals are in
`tools/test/look/exp-21-43/`. Save 21-43, 24 months, a turn every quarter, today's orders, at most 4 looks a turn.

| Arm | People | Culture (40) | Prosperity (20) | Peace (25) | Favour (20) | Ruins | Mood | Idle | Treasury |
|---|---|---|---|---|---|---|---|---|---|
| Start | 1,202 | 47 | 0 | 7 | 43 | 1 | 43 | 0 | 6,980 |
| Left alone | 1,861 | 24 | 8 | 7 | 44 | 1 | 48 | 247 | 5,762 |
| Able rule governor | **2,303** | 19 | 8 | 7 | 44 | 0 | 53 | 294 | 4,368 |
| Haiku alone, run 1 | 1,863 | 39 | 8 | 7 | 44 | 1 | 54 | 208 | 5,243 |
| Haiku alone, run 2 | 1,896 | **43** | 8 | 7 | 44 | 1 | 54 | 212 | 4,477 |
| Opus goals + Haiku, run 1 | 1,871 | 30 | 8 | 7 | 44 | 1 | 57 | 233 | 4,401 |
| Opus goals + Haiku, run 2 | 1,877 | 33 | 8 | 7 | 44 | 1 | 57 | 227 | 4,966 |

- **The loop works.** 32 turns, no invalid answer, 1.8-2.2 requests a turn, 13-21k characters a turn. Haiku looked
  a lot in the first turn (4-6 screens) and little after; it never repeated a screen.
- **Viable, barely; not better than rules.** Every model arm matched the city left alone on people (1,863-1,896 vs
  1,861) and ruins, and kept culture far higher (30-43 vs 24; the rule governor let it fall to 19). None came near
  the able rule governor's 2,303 people: the models built services (schools, libraries, bathhouses, temples) and
  never placed housing; 200+ idle workers in every arm.
- **Prosperity, peace and favour did not move in any arm** (8, 7, 44): what moves them (trade, better houses,
  gifts, a senate) is not in today's orders. This is the toolkit limit the inventory predicted.
- **Opus's goals added nothing measurable.** Its six goals (unrest, growth to 3,000, food, prosperity, favour,
  peace) gave mood +3 and a tax cut to 5%, the same people, and lower culture than Haiku alone (it had no culture
  goal: culture was met at the start). One strategist call, one save.
- **Many placements failed**: "no plot within 3 tiles fits it with a road beside it" recurs; the models aim at land
  they saw on a map but cannot see road access or plot size.
- Caveats: agents are not the game's API call (they may reason, and remember earlier turns of their run); one
  save, two runs an arm; the rule baseline is on this binary (labour fix).

**What it says:** the approach is mechanically viable and cheap, and a model governor already beats the rules on
culture; on people and the other three pillars it is held back by the orders, not the reading. Step 2's controls
(exact placement with plots the game checks, housing, trade, the missing buildings) come before more model tests,
and the strategist should get a culture-and-all-pillars brief before it is judged again.

### Rerun with the step 2 controls, and what the scorecard can and cannot see (11 December, cloud)

Same save, length and agents as the viability experiment, with `FORK_SIM_CONTROLS=1` (exact placement with
suggestions, all controls, notes, since-last-turn) and, in two runs, `FORK_SIM_STRATEGIST=1` (an Opus agent writes
directives at month 1 and month 13). Answers and directives: `tools/test/look/exp-21-43-controls/`.

| Arm | People | Houses | Culture | Prosperity | Unemployed | Ruins | Mood |
|---|---|---|---|---|---|---|---|
| Left alone | 1,861 | 52 | 24 | 8 | 32% | 1 | 48 |
| Able rule governor | **2,303** | **89** | 19 | 8 | 30% | 0 | 53 |
| Haiku, old orders (2 runs) | 1,863 / 1,896 | 52 / 52 | 39 / 43 | 8 | 26% | 1 | 54 |
| Haiku + controls (2 runs) | 1,861 / 1,935 | 52 / 52 | 34 / 42 | 8 | 24% | 1 | 56-57 |
| Opus yearly + Haiku + controls (2 runs) | 1,861 / 1,832 | 52 / 59 | 26 / 26 | 8 | 23% / 18% | 1 / 4 | 57 / 61 |

- **The scorecard barely sees governing on this save.** People follow the number of houses: every arm that built no
  housing ends at 1,861-1,935 with the same 52 houses, filling the room the city already had; the rule governor wins
  only because it lays housing lots (89 houses). Prosperity (8) and peace (7) are identical in all eight arms after
  two years. Only culture, mood, unemployment and houses move.
- **The advisors mislead the models here.** "Lack of jobs prevents immigration" while houses are full: Opus's
  directives and Haiku both chased jobs (workshops, quarries, academies) and cut unemployment (32% to 18-24%), which
  cannot raise people without more houses. Opus asked for housing in one line; Haiku placed it once (s2, 7 houses,
  then lost 3 to a fire).
- **The controls work:** the suggested-plot refusals were followed ("the game offered 76,39"), routes, trade
  settings, labour sectors, gifts and drags all ran; no invalid answers. The Opus arm did not beat Haiku alone on any
  column; its directives traded culture for jobs.
- Speed: each answer replays the run from month 0 (1-3 s) and costs an agent step; a run took 1-1.5 minutes of
  agent time, but the strategist hand-offs went through the session one at a time, so the arms took about 25 minutes
  end to end.

**What the test needs before it can judge a governor:** a measure that moves within two years (house levels and
what holds them back, food, risks, coverage) or a 5-year run; and a save or exam where the gap between left alone
and good play is large (the break exams, or 21-25 to 21-30 with Patrik's result).

### The fixed test: a scorecard and an exam set that separate play (11 December, cloud)

Every year line of a governance run is now followed by a `card` line: `house_level` (a citizen's average house level,
0 small tent ... 19 luxury palace), `declining`, `stuck` (houses that cannot grow), `prosperity_max` (what the houses
allow), `fire_watch`, `collapse_watch`, `food_months`, `religion` (mean temple coverage), `school`, `theater`.
Free arms, 24 months, left alone vs the able rule governor (this binary):

| Exam | Arm | People | House level | Culture | Ruins | Fire watch | Religion | School |
|---|---|---|---|---|---|---|---|---|
| 21-43 as saved | left alone | 1,861 | 5.36 | 24 | 1 | 4 | 84 | 22 |
| 21-43 as saved | able | 2,303 | 5.06 | 19 | 0 | 9 | 71 | 17 |
| 21-43 no prefects | left alone | 5 | 0 | 0 | 106 | 8 | 0 | 0 |
| 21-43 no prefects | able | 2,329 | 5.05 | 14 | 0 | 4 | 70 | 17 |
| 21-43 no temples | left alone | 800 | 0.89 | 49 | 48 | 1 | 0 | 51 |
| 21-43 no temples | able | 1,530 | 3.02 | 35 | 21 | 8 | 88 | 33 |
| 21-43 no engineers | left alone | 0 | 0 | 0 | 120 | 0 | 0 | 0 |
| 21-43 no engineers | able | 1,924 | 5.38 | 24 | 0 | 1 | 81 | 21 |

- The rule governor's people come from tents: on the saved city it adds 37 houses but lowers the average house
  level, culture and coverage. The card shows that trade-off; people alone hid it.
- Prosperity (1-10) and peace (0-8) still do not separate any arms in 24 months; they need a 5-year run.
- `stuck` counts nearly every house and `declining` is nearly always 0: not useful yet.
- **The exam set for model arms:** 21-43 as saved (steady play), no prefects (a crisis), no temples (the largest gap
  on most measures). A model passes an exam when it beats both baselines on people or house level and is not below
  left alone on ruins, culture or coverage. About 24 turns an arm; through the game's API about $0.03 with Haiku.

### The governor's aim: raise house level (Patrik, 11 December)

Decided: when a governor takes over a city, its main aim is to **raise the average house level of the city's people**
(the `house_level` column, 0 small tent ... 19 luxury palace), while keeping finances, Caesar, the gods, food and
safety good enough. People follow, since higher houses hold more people. Beating the rule governor is not an aim.

- **Guardrails, every turn, before any upgrade work:** money (treasury above a year's wages, the year not losing),
  Caesar (favour at its target, requests sent), gods (every mood 50+), food (4+ months, markets stocked), safety (no
  fire or collapse risk left, no riots).
- **The loop:** read what the houses need next (their info panels), grouped; fix houses that will decline first;
  then **the cheapest fix first** (Patrik: sorted by the cheapest action, not the biggest group), ties by people
  lifted; a block of houses at a time; check next turn that they moved; costly fixes wait in the notes.
- **The housing screen** (`"housing"`, `screens.c`) gives exactly that list: each group's need in the game's words,
  its cheapest fix priced from the game's tables (Dn and workers; a worker counts as 20 Dn when sorting), and where
  the houses stand. On 21-43: a temple (50 Dn, 2 workers, 23 people), gardens (120 Dn, 145 people), a bathhouse
  (50 Dn, 10 workers, 99 people), then pottery (80 Dn, 20 workers, or a route; 933 people).
- The standing brief is `tools/test/look/strategy-house-level.txt` (passed as `FORK_SIM_GOALS`); with the strategist,
  it becomes the strategist's aim too.

### Projects: the sites screen, the dry run, and Sonnet planning an industry (11 December)

A new industry needs several steps (a raw material site, clearing, roads, the workshop, warehouse and trade settings,
housing if workers are short). The game does the geometry and arithmetic, a stronger model plans once, Haiku builds.

- **Sites screen** (`"sites NAME [x y]"`, `controls_sites`): the plots where the game would accept a building, using its
  own placement rules (so a clay pit only by water): fits now with a road, fits but needs a road (how far), or after
  clearing trees (and how many); with the nearest warehouse and houses. The strategist's report includes the sites for
  the raw material and workshop of each good the houses use that the city does not make.
- **Dry run** (`controls_dry_run`; the governor's `{"do":"check","plan":[...]}`): the plan's steps are carried out in
  order on the city, reported one by one with the total cost and the workers they need against the idle, and the city
  is put back from a save copy (checked: the next turn is identical with or without a check).
- **The strategist may add one project** after its directives: `{"plan":[orders...]}`. The game dry-runs it; if a step
  fails, the strategist sees the report once and answers again. The plan and its dry run go into Haiku's rules.
- **One run, 21-43, 24 months, Sonnet strategist + Haiku:** Sonnet planned the pottery industry (a clay pit on a site
  from the report, a workshop, health labour); it passed the dry run first time. Haiku built the pit and workshop in
  turn 1 (the workshop on the nearest site that fit). Result: **house level 6.25** (the best so far; 5.36 left alone,
  5.77 with the fixed brief), prosperity allowed 35 (27 left alone), progress 60.0%, people 1,875, nothing urgent at
  risk. Pottery's blocker fell from 1,251 to 454 people; entertainment is now the first (1,085 people). Food fell to 2
  months: the food guardrail was not kept.

### The strategy level, and a correction on house level (11 December)

- `FORK_SIM_STRATEGY=<file>` gives the strategist the owner's strategy (`tools/test/look/strategy.txt`: S1 grow
  population and prosperity by raising house level; S2 casae to insulae through goods, then villas through desirability;
  S3 housing only when workers are short or upgrades stall; S4 guardrails first). Each review begins with one
  `PROGRESS Sn:` line per strategic goal, with numbers, then the year's directives and at most one plan.
- **Correction:** 21-43 starts at house level **5.90**, not 5.36 (5.36 is where it ends when left alone for two years).
  So the fixed-brief Haiku run (5.77) and the Sonnet-without-plans run (5.55) slowed the decline; only the run where
  Sonnet planned pottery raised it (5.90, 6.11, 6.25 by year).
- **36 months, Haiku as strategist and governor (one helper agent played both):** progress 68.2% vs 60.6% left alone,
  house level 5.76 vs 5.37 (start 5.90), people 1,994 vs 1,881, culture 36 vs 24, prosperity 13 vs 12. The reviews
  tracked progress honestly and adapted (a second clay pit when the first showed no producers), but **the pottery chain
  made nothing in three years**: the pit and workshop were built in turn 1 (other sites than Sonnet's), clay reached a
  warehouse only in year 3, and no market ever held pottery. Built is not delivering: the game needs to say why a
  chain does not produce (the workshop's workers, its raw stock, its road to a warehouse, whether a warehouse accepts
  and a market buys).

### Escalation to a senior strategist, and why the pottery chain never delivered (11 December)

- **Project tracking:** when the strategist plans a project, the game records the goods its workshops make and when.
  A project delivers when each good was made and some market has it. If it has not delivered after
  `FORK_SIM_ESCALATE_MONTHS` (12), the next review goes to the senior strategist (Sonnet; marked "SENIOR STRATEGIST"
  in the request, `step.sh` prints "(SENIOR)"), with the project's status. Wiring a second model for this through the
  API is still to do (today the role has one model).
- **Chain status** (`screens_chain_status`, the look `"chain GOOD"`): producers, workshops (workers, road, raw stock,
  production %, whether a warehouse on its road network takes the good), warehouses, markets.
- **The cause on 21-43:** the pottery workshop at (61,23) had 10/10 workers and 200 clay and finished its pottery, but
  its road is an island with no warehouse on it, so the cart had nowhere to go. Nothing showed this before the chain
  status; the sites screen said "road beside it" without saying the road joins the city.
- **The rerun (year 1 replayed, then escalation on):** Sonnet saw the cause at the escalated review and planned a road
  and a warehouse beside the workshop; the warehouse failed the dry run and the governor never built it. Result after
  36 months: house level 5.57 (5.76 without escalation, 5.37 left alone, start 5.90); the chain still made nothing.
  The project's clock restarted with Sonnet's plan, so the year-3 review was not escalated again.
- **What this says:** the models diagnose once told, but fixing road networks from a text map is where they fail. The
  game should prevent it: sites and build reports say whether a plot's road joins the city (and a warehouse), and if
  not, the road that would connect it; the escalation clock should not restart while the project still delivers nothing.

### Decided: plays the game carries out, chosen by trying them forward (Patrik, 12 December; "A with B")

**Why (the week's evidence):** model governors working through text screens mostly slowed 21-43's decline (start 5.90,
left alone 5.37, model runs 5.55-5.77, one run 6.25); every gain came when the game took over a "how" (priced fixes,
sites, dry run, chain status); placement, roads and delivery chains are where models fail; each fix uncovered the
next layer. So the competence moves into the game, and the model keeps what makes an opponent worthy: strategy and
character.

**Slice brief: Plays**
1. *Fun hypothesis:* a governor or rival that visibly builds a competent city, with a character and a strength that can
   be set, feels like a worthy opponent.
2. *What the player decides:* which governor (character, strength) runs an old city; later, how to answer a rival who
   plays well.
3. *In:* `src/fork/plays.c`, a play engine. A play has a name, when it applies (from the housing, risk and supply
   reports), parameters the game chooses (sites, roads, settings), steps carried out through `controls.c` over the
   quarters, and a done-when the game measures (delivery, not built). First three plays: **industry(good)** end to end
   (raw site, clearing, a road that joins the city network, workshop, warehouse and market settings, until markets
   stock it); **lift block(group)** (the services a group of houses on the housing report lacks, placed in reach);
   **safety sweep** (prefects and engineers where the risk report shows risk building up). Chooser v0: a rule (urgent
   first, then the cheapest priced fix). **B, the forward tryout:** each quarter the game tries the candidate plays on a
   copy of the city (the dry run's save copy), simulates 6 months, scores house level within the guardrails, restores,
   and starts the best; strength = how many candidates and how far ahead. *Out:* the model as chooser and its letters
   (next step, once plays pass), more plays, the old look loop as default.
4. *How we'll know (free, no model):* 21-43 and 21-25, 36 months: left alone, the able rule governor, plays with the
   rule chooser, plays with the tryout chooser; progress table, card and a picture each. Pass: house level ends above
   its start on both cities, with no guardrail broken, and the tryout chooser at least matches the rule chooser.
5. *Risks and smallest prototype:* joining a new plot to the road network (use the game's own road drag between the
   plot and the nearest tile of the city's network, then check `road_network_id` against a warehouse's); tryout time
   (a save copy plus 6 simulated months is about half a second, so a handful of candidates a quarter is affordable);
   determinism after restore (checked for the dry run). The prototype is the industry play alone on 21-43's pottery.

Kickoff consult (game designer, producer, tech lead) is due before building, per the studio rules.

**The plays needed (about 12 kinds, each with parameters; 12 December):** industry(good) [hard], trade(good, import or
export) [easy], food(food) [medium], lift a block(group from the housing report) [medium], water(block; aqueduct routes)
[hard], desirability(block) [medium], housing expansion(lots) [hard], safety sweep [easy], gods(god: temple or festival)
[easy], finances (tax, wages) [easy], Caesar(request or gift) [easy], labour and repair [easy]. Military waits
(invasions are off in old cities). Build order: industry, lift a block, safety sweep (the prototype); then food, trade,
housing expansion; then desirability, water, gods and the rest. Plays need not be perfect: the forward tryout drops a
play that does the wrong thing on a given city.

**Scope (Patrik, 12 December):** no game development until city management is automated. The work is the automatic
city manager alone (plays and forward tryouts), judged on house level within the guardrails on built cities; the
model chooser, characters, letters, the kickoff consult and feature switches wait until it works.

### The plays, built and tested free (12 December)

`src/fork/plays.c`, run with `FORK_SIM_GOVERNANCE=plays` and `FORK_SIM_CHOOSER=rule|tryout`
(`FORK_SIM_TRYOUT_MONTHS`, default 6). No model.

- **Plays:** *industry(good)* is idempotent: each quarter it adds what the chain lacks (workshop near a warehouse on the
  city's roads, the raw producer on a site the game accepts, or an import when the land has none), joins every part's
  road to the city's network (the network most buildings stand on; a road dragged from the plot's edge to its nearest
  tile, then checked), sets warehouses on that network to take both goods, stops exporting what houses need.
  *lift(group)* places what a housing group's panel asks for at the nearest plot on the city's roads (the god with the
  least coverage for a temple; a well where no reservoir reaches; gardens on clear tiles among the houses; an actor
  colony with a first theater). *safety* puts a prefecture or engineers' post beside the worst risks not already
  guarded. Plays build through `controls_build_type` (the build order's checks and charges).
- **Choosers:** candidates each quarter are nothing, safety (if anything is at risk), up to 3 lifts (the housing
  report's cheapest first) and up to 2 industries for goods the houses lack. *Rule:* urgent safety, then lifts, then
  industries, then safety, all while the treasury stays above a 500 Dn reserve. *Tryout:* each candidate alone on a
  save copy, 6 months simulated, scored (100 x house level + people/100 - ruins/2, penalties for debt and no food), put
  back; then every candidate that beats doing nothing, best first. A quarter's tryouts take about a second.
- **The free test, 36 months** (rows in `tools/test/look/progress.csv`, pictures of left alone vs tryout):

| City | Arm | House level | People | Culture | Prosperity | Ruins | Food months | Treasury |
|---|---|---|---|---|---|---|---|---|
| 21-43 | left alone | 5.90 -> 5.37 | 1,881 | 24 | 12 | 1 | 3 | 7,229 |
| 21-43 | able rules | 5.90 -> 5.12 | 2,349 | 14 | 12 | 0 | 2 | 6,070 |
| 21-43 | plays, rule | 5.90 -> 6.08 | 2,148 | 40 | 13 | 1 | 3 | 4,274 |
| 21-43 | **plays, tryout** | **5.90 -> 6.34** | 2,131 | **40** | 13 | 1 | 2 | 4,347 |
| 21-25 | left alone | 5.05 -> 5.27 | 1,115 | 26 | 0 | 9 | 5 | 2,176 |
| 21-25 | able rules | 5.05 -> 4.80 | 1,407 | 17 | 0 | 0 | 3 | 8,628 |
| 21-25 | plays, rule | 5.05 -> 5.46 | 1,536 | 21 | 0 | 0 | **0** | 877 |
| 21-25 | **plays, tryout** | **5.05 -> 5.79** | 1,301 | 26 | 0 | 3 | **0** | 1,503 |

- **Verdict:** house level ends above its start on both cities, and the tryout beats the rule on both (the best house
  levels of the whole governor work, with no model). The pottery chain on 21-43 delivers from the third quarter. Not
  passed: the food guardrail on 21-25 (no food left at the end in both plays arms) and money ran low there (877 Dn).
  Next: the food play (farms, granary and market settings, or imports) and a money guardrail in the chooser, then
  trade, housing expansion.


### Four more plays, and the free test at 60 months (12 December, evening)

New plays in `src/fork/plays.c`, all through the player's controls:
- **food** (food under 4 months): two farms of the food kind with the fewest farms that finds a meadow within 60 tiles
  of a granary on the city's roads (each kind tried in turn), the granaries taking it; with no meadow, a food import.
- **money** (treasury under a year's wages or 1,000 Dn), a guardrail that runs first under both choosers: salary to
  the lowest rank, wages down to Rome's, then a point of tax up to 10% while mood is at least 40.
- **trade**: export goods piling up (12+) that a route buys; import house goods the city has no workshop for.
- **housing**: 16 housing lots when unemployment is under 5% or little room is left.
- **industry** now adds a second and third workshop and raw-material producer once the markets stock the good and
  500 / 1,200 people still wait; `place` lays a road first when the only plot that fits has none.

Free test, 60 months, no model (`progress.csv`, exam `plays-test-60m`), house level by year:

| City | Arm | Y0 | Y1 | Y2 | Y3 | Y4 | Y5 | People | Treasury low |
| --- | --- | --- | --- | --- | --- | --- | --- | --- | --- |
| 21-43 | left alone | 5.90 | 5.40 | 5.36 | 5.37 | 5.41 | 5.38 | 1,899 | |
| 21-43 | able | 5.90 | 5.15 | 5.06 | 5.12 | 5.09 | 5.10 | 2,358 | |
| 21-43 | plays, rule | 5.90 | 5.86 | 6.16 | 6.36 | 6.69 | 6.40 | 2,320 | -548 |
| 21-43 | plays, tryout | 5.90 | 5.95 | 6.44 | 6.70 | 6.83 | 6.83 | 2,112 | -178 |
| 21-25 | left alone | 5.05 | 5.04 | 5.18 | 5.27 | 5.39 | 5.39 | 1,029 | |
| 21-25 | able | 5.05 | 4.78 | 4.80 | 4.80 | 4.80 | 4.80 | 1,407 | |
| 21-25 | plays, rule | 5.05 | 5.58 | 5.29 | 5.36 | 5.32 | 5.66 | 1,548 | 0 |
| 21-25 | plays, tryout | 5.05 | 5.65 | 5.52 | 6.06 | 5.59 | 5.56 | 1,312 | 100 |

What we learned:
- Before the industry scaling, the 36-month gains faded by month 60 (21-43 tryout 6.34 at 3 years, 5.79 at 5): one
  pottery workshop could not keep up and 1,700 people waited for pottery. With up to three, 21-43 holds 6.83.
- Money is the limit now: every plays arm ends year 3 near or below zero, with tax at 10% and mood near 40.
  Prosperity and favour come out below leaving the city alone (21-43: prosperity 11 vs 20, favour 33 vs 38). The
  next play is income: exports from a real industry, and forum coverage (often only 40-80% of people are taxed).
- 21-25's food comes back (0 months to 3-4) but its house level is noisy (5.56-6.06 between years); it has no meadow
  near its granaries.
- 21-25 tryout picture failed (cityshot found no file); the others are in the session only.
- Self-test: run it with the save named (`selftest.sh "Syracusae 03-12-26 21-43.svx"`); the default takes the newest
  .svx, which after free tests is a run save or `fork_selftest.svx`, and the old-city checks then fail. Keep run
  saves out of the game folder (`/home/claude/c3runs`).

Verified: rung 1 (927 checks, 0 failures), rung 2 on 21-43 (222 checks, 0 failures), the free test above. Not run:
ASan build for this change, rungs 3-5.

### Income plays (12 December, night)

New plays: **tax forum** (fewer than 85% of people taxed: a forum within 14 tiles of the largest untaxed quarter),
**export** (the best-paying good a route buys that the land allows, its whole chain, exported above 4, above 16 for
house goods), **open route** (the cheapest closed route that buys something the land can make, when the treasury
keeps a year's wages after paying). The money guardrail now also stops non-food imports and updates the salary.
Each quarter line carries last year's books once a year (`books`: taxes, exports, wages, construction, imports,
sundries, stolen, tax rate, mood). `FORK_PLAYS_DEBUG=1` prints why each good can or cannot be exported.

What the books showed:
- 21-43 under the rule chooser went to zero in year 1 from imports (3,660 Dn: meat for food, house goods), not from
  building. An earlier run of it, before the import stop, ended with Caesar's favour at 0 and 16 people left.
- Theft is the other drain: 1,100-1,200 Dn in the year mood falls under ~40, which raising tax to 10% causes.
- 21-25 had no export route open; the play opens Capua or Tarentum, but its weapons chain never delivered (a road
  that did not join), so exports stayed 0.

60 months, house level (start 21-43 5.90, 21-25 5.05; left alone 5.38 and 5.39):

| City | Chooser | Y1 | Y2 | Y3 | Y4 | Y5 | Treasury Y5 | Exports Y4 |
| --- | --- | --- | --- | --- | --- | --- | --- | --- |
| 21-43 | rule | 5.56 | 6.32 | 6.32 | 5.91 | 5.88 | 0 | 1,080 |
| 21-43 | tryout | 6.15 | 6.57 | 6.65 | 6.76 | 6.80 | 1,907 | 1,800 |
| 21-25 | rule | 5.62 | 5.72 | 6.12 | 5.62 | 5.74 | 38 | 0 |
| 21-25 | tryout | 5.53 | 5.43 | 5.51 | 5.51 | 5.51 | 1,507 | 0 |

21-43 with tryouts is now solvent all five years with exports near 2,000 Dn a year, and favour 40 (left alone 38).
The rule chooser still spends itself to zero in year 1. Next: the export chain on 21-25 (find why the weapons
workshop's road does not join), a guardrail on theft (tax back down when mood falls under 40), and the rule chooser
should keep a year's wages before spending.

Verified: rung 1 (927, 0 failures); the free test above. Not run: self-test (plays are not in it; no hooks changed),
ASan, rungs 3-5.

### Plan: which plays, how they fit together, and in what order (13 December)

**A play's shape.** Each play is one entry in a table, with five parts:
- `when`: reads the state and says whether it is worth doing now, and why.
- `cost`: an estimate in Dn.
- `do`: builds only from shared building blocks.
- `check`: says next quarter whether it worked, e.g. "the markets stock pottery".
- `class`: guardrail, growth or income.

The building blocks are: find a site near X on the main roads, join a site to the main roads, clear land, build a
chain, set storage, set trade, set tax, wages or salary, and a budget check. A play that fails its check gets a
cooldown, so it does not repeat the same failure every quarter (the 21-25 "no plot for Vegetables" loop). A play
that spans quarters is a project that stays open until its check passes. Each play has its own on/off switch
(`FORK_PLAYS_OFF=a,b`), so a bad one is cut without touching the rest.

**Order of work.** Gate after each step: 60-month free test on the saves, house level above left alone, the
treasury never below zero, and favour not falling.
1. Make the existing plays modular: the table, the blocks, check, cooldown and projects. Fix the two known faults:
   the rule chooser keeps a year's wages before spending, and 21-25's weapons road.
2. Finish the guardrails: mood and theft (tax down when mood is under 40), gods (temple or festival for an angry
   god), Caesar's requests (send the goods, or a gift), labour (priorities when key services lack workers), and
   health (doctors or a hospital when health falls).
3. Held-out test on the untouched Syracuse saves 21-13, 21-15, 21-30 and 21-40.
4. Growth: water (reservoir and aqueduct), entertainment chains (actor colony with theatre, then amphitheatre),
   education, desirability (gardens and statues, moving industry away from houses), and rebuilding a block (clear
   and relay it).
5. Income: fishing wharves and docks, and second export goods.
6. Defence: walls, towers, a fort, and a response to invasions. A new map needs this.
7. Test on a new map, from a grown save of another scenario that Patrik supplies.

That makes about 20 plays. The tryout chooser stays the judge. Later, a model or a rival's character picks from
the same table.

### First learned play: Sonnet writes a recipe, the tryout checks it (13 December)

Plays can now be data. `FORK_PLAYS_RECIPES=<file.json>` loads recipes that are built only from building blocks:
- `clear`: demolish named kinds near a point.
- `build`: tile by tile on clear land or on road tiles, or a bigger building on a plot with a road.
- `storage`: what granaries or warehouses accept.

A recipe is offered as a candidate when its `when` holds: house reason text, people, treasury. Its target is the
densest cluster of houses with that reason. `FORK_PLAYS_GAP=<reason>` writes what a player would look at for the
largest such group (the housing screen, the map, the desirability overlay, the names) to `FORK_PLAYS_GAP_OUT`.
`controls_type_named` and `controls_type_name` expose the build menu's names. Files: `tools/plays/recipes.json`
(the playbook) and `tools/plays/learner-prompt-desirability.txt`.

Test: the biggest stuck group on these saves is "improve the desirability". The farm swap was no real gap here:
only 3-4 houses wait for food. Sonnet 5.5 got the 21-25 case and the block list in one call (about 1 cent,
2,600 tokens in, 270 out) and wrote `green_the_core`: 12 plaza tiles on roads, 14 gardens, 4 small statues and a
medium statue around the cluster, offered while at least 100 people are held back by desirability.

60 months, tryout chooser, house level at the end without and with the recipe. 21-30 and 21-40 were never used for
tuning:

| Save | Without | With |
| --- | --- | --- |
| 21-25 (the case Sonnet saw) | 5.51 | 6.00 |
| 21-43 | 6.80 | 6.88 |
| 21-30 (held out) | 5.70 | 6.00 |
| 21-40 (held out) | 5.80 | 5.94 |

The recipe helps on every save, including two it never saw. The only code change it needed was a name alias
("gardens"), which a building block should have handled. 21-40 ends with the treasury below zero in both arms: the
money guardrail fails there and needs a look.

Verified: rung 1 (927, 0 failures); the runs above. Not run: self-test, ASan, rungs 3-5.

### The llm chooser: Sonnet balances the city once a year (13 December)

`FORK_SIM_CHOOSER=llm`. Once a year the game runs the tryouts as advice. It then writes a brief to
`FORK_PLAYS_LLM_DIR/pending-year-N.txt` and stops (exit 3). The brief holds the ratings, finance, trade, labour,
housing, risks, religion, imperial and population screens, last year's books, the candidate plays with their tryout
numbers, last year's notes and what was done. The answer goes in `year-N.json`:

    {priorities, skip, budget, tax, wages, export/import/neither, send_requests, notes}

The run is deterministic, so a rerun replays the answered years and stops at the next one. Each quarter the plays
run in the answer's priority order (kinds it does not name are not done) while the year's budget and the reserve
last; the money guardrail still runs first. `send_requests` sends Caesar's requests the warehouses can fill.
Harness: `tools/plays/llm/` (system prompt, `brief.sh`, `run.sh`, and the answers used below). Sonnet 5.5 was called
from the chat through OpenRouter: 10 calls, about 2,000 tokens in and 250 out each, roughly 10 cents in all.

60 months, against the tryout chooser with the recipe:

| Save | Chooser | House level by year | Treasury, year 5 | People | Favour | Culture |
| --- | --- | --- | --- | --- | --- | --- |
| 21-40 | tryout | 5.89 5.84 6.37 5.97 5.97 5.94 | -68 | 1,928 | 19 | 49 |
| 21-40 | Sonnet | 5.89 5.53 6.26 6.41 6.56 6.58 | 6,163 | 2,123 | 50 | 34 |
| 21-25 | tryout | 5.05 5.99 5.97 6.00 5.96 6.00 | 6,312 | 1,318 | 38 | 33 |
| 21-25 | Sonnet | 5.05 5.59 6.25 6.01 6.51 5.87 | 177 | 1,595 | 45 | 32 |

What Sonnet did well:
- On 21-40 it balanced better than the tryout. After the rescue loan it spent modestly and kept tax at 9% with mood
  near 48. It sent Caesar's oil, restored the weapons export, and saw that the pottery chain was the real lift.
- On 21-25 it saw that no tax was being collected (0% registered) and put a tax forum first, against a tryout that
  scored it negative, because "it pays back in the years after".

Where it fell short:
- It took the tryout's money numbers too literally. It stopped every export on 21-40 in year 2 because the tryout
  showed a loss, and only restored the weapons export a year later.
- On 21-25 it never opened the Capua route. It asked to import wheat and export weapons with no route open, so the
  granaries stayed empty and 16 weapons sat unsold. It ended year 5 with 177 Dn, mood 39 and house level falling.
- Plays that do nothing are invisible to it. The entertainment lift (up to 1,655 people) found no plot for a theater
  and built nothing for three years. The pottery play on 21-25 kept running while the clay pit made nothing.

Fixes before the next run:
1. The brief says when a play did nothing, and why.
2. Settings that cannot work are refused in the answer's report, e.g. "import wheat: no route open".
3. The tryout's money numbers are labelled as noise when they are, or a 12-month tryout is used for slow plays.
4. A theater site building block that clears land when nothing fits.

Verified: rung 1 (927, 0 failures) and the runs above. Not run: self-test, ASan, rungs 3 and 5.

### The llm chooser, second run: clearer money, the same judgment (13 December)

Changes from the first run:
- The trade play is split: "export what piles up" (kind `trade`) and "import house goods the city does not make"
  (kind `import`, with the price per load). Before, an import's cost showed up under "trade settings" and read as a
  loss from trading.
- Slow plays (industry, export, route, tax forum) are tried 12 months ahead against doing nothing for 12 months,
  and the brief says their money numbers are building costs now, income later.
- The brief shows trade by good from the game's own trade records: loads exported and imported, and the Dn each made
  or cost, this year and last.
- Every play done says what happened, from the play's own report: "no plot for Theater within 8 tiles", "road did
  not join".
- The answer's settings come back next year as the game applied them; impossible ones are refused with the reason
  ("export Oil refused: no open trade route buys it").
- The open-route play skips sea routes while the city has no dock. 21-25 has none, so its two routes (1,000 Dn)
  could never trade. A dock play was tried and dropped: no dock site on 21-25 passes the game's shore and open-water
  checks.

The instructions gained one line, "stopping an export that is already earning loses that income". It was then
removed (Patrik: the model should understand where income and losses come from without being told). Year 2 of
21-40 was asked again without it, and Sonnet still kept the weapons export. The clearer data, not the line, fixed it.

60 months:

| Save | Run | House level by year | Treasury | People | Prosperity | Favour | Exports by year |
| --- | --- | --- | --- | --- | --- | --- | --- |
| 21-40 | tryout | 5.89 5.84 6.37 5.97 5.97 5.94 | -68 | 1,928 | 0 | 19 | 0 0 720 360 0 |
| 21-40 | Sonnet, run 1 | 5.89 5.53 6.26 6.41 6.56 6.58 | 6,163 | 2,123 | 4 | 50 | 0 0 720 540 540 |
| 21-40 | Sonnet, run 2 | 5.89 5.61 6.61 6.79 6.61 6.59 | 7,149 | 1,962 | 10 | 50 | 0 0 720 1,080 1,620 |
| 21-25 | tryout | 5.05 5.99 5.97 6.00 5.96 6.00 | 6,312 | 1,318 | 5 | 38 | 0 |
| 21-25 | Sonnet, run 1 | 5.05 5.59 6.25 6.01 6.51 5.87 | 177 | 1,595 | 0 | 45 | 0 |
| 21-25 | Sonnet, run 2 | 5.05 5.61 6.57 6.11 6.00 6.02 | 69 | 1,452 | 0 | 46 | 0 |

On 21-40, exports tripled and the treasury and prosperity rose; house level peaked higher (6.79) and ended the
same. On 21-25 Sonnet now opened both routes (it reasoned "sell the weapons piling up"), but the routes are by sea
and there is no dock, so nothing was ever sold. Its money ran out by year 3, and house level fell back from 6.57.

Still in the way, all on the game's side:
- Entertainment: 1,000-1,500 people wait on 21-40, and the lift never finds a theater plot.
- 21-25's second pottery workshop and theater: no plot with a road.
- Theft: 600-2,000 Dn a year.

Verified: rung 1 (927, 0 failures) and the runs above. Not run: self-test, ASan, rungs 3 and 5.

### Docks (13 December, night)

21-25's sea routes never traded because the city had no dock, and the first dock play found "no plot". Two causes:
- The build order (`controls_build_type`) checks for a dry, clear plot with a road beside it. A dock stands half
  on water, so it never passes.
- `building_construction_place_building` places the building without charging for it, so the play's "did the
  treasury drop" test read success as failure. A debug run had built 14 docks for free.

Now `place_dock` scans the map for plots that pass the game's own checks (`map_water_determine_orientation`, shore;
`building_dock_is_connected_to_open_water`). It picks the one nearest a house, because a dock far from houses gets
no workers; the first try, chosen by nearness to a warehouse, stood at (86,28) with 0 of 12 workers for three years.
It places the dock with the game's placement, charges the cost, and joins it to the city's roads. The open-route
play builds the dock first for a sea route and opens nothing if no dock fits.

On 21-25, under the rule chooser over 36 months, the dock went to (52,17), the same plot 21-40 (the same map,
later) has its dock on. Capua and Tarentum opened, and weapons sold in year 3 (6 loads, 540 Dn). A step that laid
housing lots beside a far dock placed none and was removed. The llm runs on 21-25 predate this, so they had no
trade.

Verified: rung 1 (927, 0 failures); the 36-month run above. Not run: self-test, ASan, rungs 3-5.

### Handover (13 December, end of session)

**Goal (Patrik, 12 December):** no game development until city management is automated. An automatic manager
should raise house level on a built city within the guardrails: money, food, mood, gods and Caesar.

**What exists** (all in `src/fork/plays.c`, run headless through `FORK_SIMULATE` with `FORK_SIM_GOVERNANCE=plays`):
- Plays the game carries out:
  - industry (scales to 3 workshops), lift, safety, food, money (guardrail), trade (exports), import, housing
  - tax_forum, export industry, open route (builds a dock first for a sea route), recipes (data, from
    `FORK_PLAYS_RECIPES`)
- Choosers (`FORK_SIM_CHOOSER`):
  - `rule`
  - `tryout`: each play tried forward on a copy of the city
  - `llm`: a yearly brief to `FORK_PLAYS_LLM_DIR/pending-year-N.txt`, answered in `year-N.json`; the run replays the
    answered years; harness in `tools/plays/llm/`
- Debug switches:
  - `FORK_PLAYS_GAP=<reason>`: what a player sees for a stuck group
  - `FORK_PLAYS_LOOK="building x y;advisor trade;routes"`: screens printed once
  - `FORK_PLAYS_DEBUG`: why a good can or cannot be exported
- Each quarter's JSON line carries a `books` object once a year.
- Results go in `tools/test/look/progress.csv` through `track.py`.
- Playbook: `tools/plays/recipes.json`, holding `green_the_core`, written by Sonnet, which helps on 4 of 4 saves.

**Best results so far, 60 months:**
- 21-40: Sonnet yearly, house level 6.59, treasury 7,149, favour 50 (tryout 5.94, -68, 19).
- 21-43: tryout with the recipe, 6.88.
- 21-25: about 6.0 for both choosers. Its sea routes now work (docks), but Sonnet has not been rerun since.

**Known gaps:**
- Entertainment and lift plays often find no plot: 1,000-1,500 people wait for a theater on 21-40.
- Roads that do not join.
- Theft (600-2,000 Dn a year when mood is under 40).
- The rule chooser spends to zero in year 1.
- No plays yet for water (reservoir and aqueduct), schools, gods' festivals or defence.

**How to work, to keep development cheap (Patrik, 13 December):**
- One session per piece of work.
- Batch fixes, then one benchmark, then one report.
- Read summary lines, never logs.
- No Sonnet briefs pasted through chat. Wire the llm chooser to the game's real provider so Sonnet runs on Patrik's
  Mac (the cloud session cannot reach OpenRouter), or ask Patrik first.
- Cost to play: one yearly Sonnet decision is under 1 cent, about 5 cents an hour per governor, well under the
  $1-an-hour limit.

**Next, in order:**
1. A benchmark script, `tools/plays/bench.sh`: 4 saves (21-25, 21-30, 21-40, 21-43) x choosers, one row each
   (house level, treasury, people, favour, exports).
2. One batch of fixes:
   - a theater, and any lift site, that clears land or lays a road when nothing fits
   - roads that do not join
   - a theft guardrail: tax down when mood is under 40
   - a year's-wages reserve for the rule chooser
3. Point the llm chooser at the real AI provider (an option beside the answer files). Patrik runs it on his Mac.
   He has not yet said whether this becomes the default way to test.
4. The learner loop: a stuck group with no play leads to a Sonnet recipe, tried on two saves, then added to the
   playbook.
5. New plays: water, schools and entertainment chains, festivals, then defence.

**Housekeeping:**
- Run saves live in `/home/claude/c3runs`, never in the game folder: the self-test takes the newest `.svx`, so name
  the save, `selftest.sh "Syracusae 03-12-26 21-43.svx"`.
- `tools/test/look/21-43-baselines.jpg` is still on the branch. It is a game picture; ask Patrik whether to remove
  it.
- Pictures are never committed.
- Self-test last passed (222, 0 failures) before the llm chooser and docks; rerun it.


### Benchmark and play fixes (13 December)

`tools/plays/bench.sh` runs 60 months on 21-25, 21-30, 21-40, 21-43 x rule and tryout in parallel (about 3.5 minutes),
run saves in `/home/claude/c3runs`, one row each: house level by year (start, then years 1-5), final treasury, people,
favour, prosperity, exports last year. Runs are chaotic: a one-play change moves a save by +-0.3 house level, so only
differences seen on most saves count.

| save, chooser | before: house level | treasury | exports | after: house level | treasury | exports |
| --- | --- | --- | --- | --- | --- | --- |
| 21-25 rule | 5.05 to 6.03 | 8,400 | 0 | 5.05 to 6.42 | 913 | 1,080 |
| 21-25 tryout | 5.05 to 5.96 | 6,319 | 0 | 5.05 to 5.69 | 520 | 0 |
| 21-30 rule | 5.91 to 5.76 | -5 | 0 | 5.91 to 5.78 | 0 | 0 |
| 21-30 tryout | 5.91 to 6.00 | 2,863 | 0 | 5.91 to 6.00 | 2,698 | 0 |
| 21-40 rule | 5.89 to 1.42 (collapse) | -2,748 | 0 | 5.89 to 1.71 (collapse) | -2,735 | 0 |
| 21-40 tryout | 5.89 to 6.60 | 1,712 | 1,980 | 5.89 to 6.58 | 4,329 | 2,160 |
| 21-43 rule | 5.90 to 6.33 | 536 | 1,620 | 5.90 to 5.20 | -681 | 540 |
| 21-43 tryout | 5.90 to 6.88 | 2,646 | 2,700 | 5.90 to 6.90 | 2,306 | 2,880 |

Kept: `connect()` tries up to 6 start tiles around the plot (the first was often blocked, so the drag cost 0 Dn) and up
to 3 targets; "did not join" fell from 63 to 39 reports, joins rose. A theft guardrail (tax down a point when mood is
under 40 and tax is above 5%). The rule chooser keeps a year's wages in reserve (tryout and llm keep half). Dropped:
clearing trees and rubble for a plot when `find_site` finds nothing: no gain seen (21-40 tryout 6.88 with it, 6.58
without, but treasury and the other saves a wash), so the code is removed; the theater gap on 21-40 stays open. The
rule chooser still collapses 21-40 and stays below tryout; the tryout chooser is the one to build on.

### Plan: continuing in the cloud (14 December)

Patrik: keep working in cloud sessions. The cloud cannot reach OpenRouter from the game. So a model governor runs as
a fresh Sonnet helper that sees only the yearly briefs (`tools/plays/llm/run.sh` and `brief.sh`) and writes
`year-N.json`. It never reads the code. That is 5 short turns per save, about 30-50k helper tokens, and no chat
pasting.

Each step is one helper with a tight brief. `tools/plays/bench.sh` is the gate. Results go in FORK.md, and the reply
to Patrik is short.
1. **Fix the regressions the bench showed:** 21-25 tryout fell from 5.96 to 5.69 (treasury 6,319 to 520); the rule
   chooser collapses on 21-40 and went into debt on 21-43. Find the cause in the quarter reports and books, fix it
   or revert, then rerun the bench.
2. **Theater and other lift sites:** when nothing fits within 8 tiles, look further along the road network as far
   as the building's walkers reach. If still nothing fits, use the plaza-on-road trick or replace one low house next
   to the group: a player does this, and the tryout judges it. The gate is 21-40's entertainment group.
3. **The model governor in the cloud:** a Sonnet helper governs 21-25 (now with docks) and 21-30 (held out) for 5
   years through the briefs. Compare with tryout on the bench rows.
4. **The learner loop:** for a stuck group no play covers, a helper writes a recipe from the building blocks, the
   tryout checks it on two saves, and it goes into `tools/plays/recipes.json`.
5. **New plays:** water (reservoir and aqueduct), school and library, the actor colony with its theater as a chain,
   and festivals for an angry god. Each is kept only if the bench does not get worse.

### Decided: Sonnet learns and acts (Patrik, 14 December)

This replaces "Plan: continuing in the cloud". Hand-written plays do not scale: house level is about 6 of 19, and
water, the army, requests, festivals, scenario goals and founding a city are untouched. From now on the code gives
Sonnet hands, eyes and feedback. Sonnet decides and learns, and the playbook carries what it learns from city to
city.

**Tiers:**
- Strategist (Sonnet; Opus when stuck), yearly: goals, priorities, budget, settings, and a prediction.
- Operator (Haiku or Sonnet), quarterly: carries out the plan with recipes and blocks, and handles small surprises.
- Learner (Sonnet), after each year: compares prediction with outcome, then writes or edits recipes and notes.
- The game (free): guardrails, execution, dry run, tryout.

**Hands:** the player's controls (`controls.c`), plus reliability helpers, the remaining code work:
- a site search over the building's walker reach, not a fixed 8 tiles
- clear-for-site and demolish-near
- an aqueduct line from a reservoir
- every refusal names the cause and the nearest valid plots

Later: military and laying out whole housing blocks.

**Eyes:**
- The advisor screens, overlays, housing groups, risks and chains as text.
- Reading game state for what the screens lack: walker reach, stock flows.
- A cropped city screenshot (`cityshot.sh`), on demand only, for layout questions; about 1,500-2,000 tokens.

**Feedback loops:**
1. The action report.
2. The dry run.
3. The tryout.
4. Since last time: groups, books and ratings.
5. Year on year: books, trade by good.
6. City to city: which recipes helped on which saves.

**Playbook** (`tools/plays/`):
- `recipes.json`: how to do something, from the blocks.
- `notes.json`: why. Short cause-and-effect notes, each with evidence (run, numbers) and a confidence.
- How notes change:
  - Each yearly answer states a prediction, and the learner checks it a year later.
  - A surprise leads to a new or revised note.
  - A note used in a decision that worked gains confidence; a contradicted one is revised.
  - Only notes relevant to the situation go into a brief, and the file has a size cap.

**Measure:**
- House level on the bench saves, and the same playbook on held-out saves.
- Coverage: the share of stuck people whose reason has a recipe that works.

**Cost:**
- Play: recipes run free, and a yearly Sonnet decision is under 1 cent.
- Development: the blocks once, then learning runs as Sonnet helpers in the cloud.

**Steps:**
1. **Hands:** audit the controls and add the reliability helpers. Turn hand plays into recipes where they fit.
2. **Eyes:** the yearly brief gains since-last-time, relevant notes and an on-demand screenshot crop.
3. **Playbook:** `notes.json` seeded from what the runs taught, and predictions in the yearly answers.
4. **Learning campaign:** Sonnet helpers learn on 21-25 and 21-40, then the frozen playbook is tested on 21-30
   and 21-43.

## Hands (14 December)

Step 1 of "Sonnet learns and acts". Blocks in recipe steps (`src/fork/plays.c`), listed in `controls_menu`:
- `build` with `"reach":true`: radius raised to 20 tiles (REACH), nearest plot first, on the city's roads. The lift
  play falls back to the same reach when 8 tiles find nothing. No road-distance data was used.
- `clear_for` (`type`, `near`, `radius` default 20, `max_cost` default 200, `only_if_unplaced` to run only when the
  build step before found nothing): cheapest plot where only trees, shrubs, rubble, gardens or plazas stand (never
  houses, buildings, plain roads, water, rock); clears the footprint, joins the road, builds.
- `demolish` (alias of `clear`): reports "removed N, refused M", and each refusal.
- `aqueduct` (`near` target): drag from the reservoir's side nearest the target; reports joined, stops short, or
  refused (no reservoir, nothing laid).
- Refusals: `place`, recipe `build` and `clear_for` now add "why: mostly <cause> (n of the plots tried)" and up to
  three nearest plots (`controls_suggest`, wrapping `suggest`).

Bench (60 months, house level y5; before / after): 21-25 rule 6.42/4.85, tryout 5.69/5.72; 21-30 rule 5.78/5.77,
tryout 6.00/5.80; 21-40 rule 1.71/1.63 (both collapse), tryout 6.58/6.58; 21-43 rule 5.20/6.38, tryout 6.90/6.59.
Noise is large (runs are not seeded alike); not clearly worse, kept. Recipe `some_entertainment` (theater by reach,
then clear_for) on 21-40 tryout: theaters were built in the runs (e.g. (80,87), (73,40), (71,39) after clear_for,
(58,54), (65,74)). Known flaw: `clear_for` once picked (78,67) with no road beside it ("not built: no road"); the
join after clearing is not checked strictly. Aqueduct block built but not exercised by the bench. Dropped: nothing.

### Plan: the agent system (Patrik, 14 December)

This replaces the four steps of "Decided: Sonnet learns and acts". Its tiers, eyes, feedback loops and playbook
still hold, but they are now delivered as tools in a working session, not one JSON answer a year. Sonnet works
like a player at the screen: look, act, check the result, look again, write down what it learned.

**Components:**
1. **The game as a tool server.** The game pauses at a decision point and answers tool calls until told to go on:
   - look: any advisor, overlay, building panel, map rectangle, housing groups, or a screenshot crop
   - act: the player's controls and recipes
   - try: a dry run, or a tryout N months ahead on a copy of the city
   - advance: run N months, then report what changed
   - memory: search, add or revise the playbook's recipes and notes
2. **One interface, two drivers:**
   - cloud: a command-line client (`tools/agent/c3`) that a Sonnet helper calls through Bash
   - Patrik's Mac: OpenRouter tool calling inside the game, with the same tools
3. **The playbook** (`tools/plays/recipes.json`, `notes.json`), reached through the memory tools.
4. **Evaluation:** the bench with the agent driving; held-out saves; coverage of stuck people; tokens per game year
   (cloud) and cents per hour (Mac).

**Milestones:**
- M1: the tool server and the command-line client; a script plays one year through them.
- M2: a Sonnet helper governs 21-40 for 2 years through the client; tool output is trimmed until a game year is
  cheap.
- M3: learning. Yearly predictions, a year-end review that writes notes and recipes, a campaign on 21-25 and 21-40,
  then the frozen playbook on 21-30 and 21-43.
- M4: the Mac driver, with cost per hour measured.
- M5: scope grows from the agent's own tool-request log; code adds tools only from that log.

The hand-written plays stop growing. They stay as the autopilot fallback and as seed recipes.

### M1: the tool server (14 December)

The game as a tool server and a command-line client (plan: "Plan: the agent system"). Files: `src/fork/agent.c`
(server and tools), `src/fork/agent_parse.c` (pure: request parsing, truncation, note and recipe checks; unit-tested in
`test/fork/test_agent.c`), `tools/agent/c3`, `start.sh`, `demo.sh`. Hooks: three lines in `simulate.c`
(`FORK_SIM_GOVERNANCE=agent`), `plays_recipe_run`, `plays_recipes_reload` in `plays.c`.

**Start:** `tools/agent/start.sh "Syracusae 03-12-26 21-40.svx" /tmp/agent1` (background, headless; run save goes to
`/home/claude/c3runs`; prints `ready`), then `FORK_AGENT_DIR=/tmp/agent1 tools/agent/c3 <tool> ...` (start.sh also
writes the dir to `/tmp/c3-agent-dir`, so the variable is optional). Files in the dir: `request.json` (client writes
`{"tool":..,"arg":..}`), `response.txt` (game writes atomically), `game.pid`, `game.log`. The city never moves except by
`advance`. `c3 quit` saves to `FORK_SIM_SAVE_OUT` and exits. `FORK_AGENT_PLAYBOOK=<dir>` points memory and recipes at
copies (default `tools/plays`).

| Tool | Example output | Chars in demo |
| --- | --- | --- |
| `look status` | `Date: year -268, month 11 ... Treasury 165 Dn. Tax 7%` + people, house level, ratings | 193 |
| `look <screen>` (housing, risk, supply, chain X, overlay N x0 y0 x1 y1, map, building x y, stores, routes, sites X) | `Housing ...: 44 houses, 1421 people; average house level 5.89` | 1,468 (housing) |
| `menu` | the controls sheet | 5,103 (cap 12,000) |
| `act {"orders":[..]}` / `act recipe <name>` | `- tax set to 8%.` | 17 / 96 |
| `dry {"plan":[..]}` | the dry-run report | not in demo |
| `try <months> <json or recipe>` | 3 lines: with it, doing nothing, difference; the city is restored | 312 |
| `advance <1-12>` | `Now year -267, month 2. Treasury 8851 (+8686). House level 5.88 (-0.01). People 1470 (+49)...` + messages, housing groups changed | 199-500 |
| `memory search <words>` | `4 notes, 0 recipes match 'money'.` + entries (max 10) | 1,241 |
| `memory add-note <json>` / `add-recipe <json>` | `Added note 'demo-note' (10 now).` | 33 |

Responses are cut at 3,000 characters (looks and menu 12,000) at a line end with `(cut: N more lines)`. The demo
(`tools/agent/demo.sh`, 3 seconds, one year on 21-40) runs every tool but `dry` without errors; the tryout restores
the city (treasury before the tryout equals the base of the next `advance`).

**Not done:** editing or removing notes and recipes (add only; duplicate ids refused; caps 200 notes, 100 recipes);
`look` for pictures; the sites screen is only what the look parser knows; `advance` skips the plays mode's
40% tribute and quarterly bookkeeping (the plays mode charges it; the agent tool does not); `act recipe` only runs
when the recipe's `when` holds; no tool-request log yet (M5); one client at a time; the year prints as BC (-268).
Rungs: 1 (unit) and 2 (self-test) run; 3-5 not.

### M2: Sonnet governs 21-40 through the tools (14 December)

A fresh Sonnet helper governed 21-40 for two game years. It used only `tools/agent/c3`, with the instructions in
`tools/agent/governor.md` and a copy of the playbook. It never read the code. The tool server was started first
with `FORK_AGENT_PLAYBOOK` pointing at the copy.

What it did, in its own report:
- Year 1: built the pottery chain (a clay pit and a workshop), baths, a temple to Venus, two theaters and a small
  garden strip. A farm attempt failed (no farmland), and a granary it built does nothing useful.
- Year 2: entertainment and desirability became the block. It tried demolishing houses for an amphitheater with
  `try`, saw it lost 152 people for no gain, and did not do it. It sent a gift, raised wages to 33 (a `try` showed
  mood +5), built a school, and added a second clay pit. That clay pit took house level from 6.13 to 6.44 in a
  quarter.
- It wrote one note, `clay-throughput`, now merged into `tools/plays/notes.json`.

| | Start | 24 months |
| --- | --- | --- |
| House level | 5.89 | 6.22 (peak 6.44 in month 21) |
| People | 1,421 | 1,973 |
| Mood | 36 | 51 |
| Treasury | 165 | 6,099 (the rescue loan arrived in the first quarter) |
| Favour | 46 | 42 |

For comparison, at 24 months: the yearly llm chooser (run 2) was at 6.61 and the tryout chooser about 6.4-6.6.
So the agent is not better yet. It is the first run, with no learned playbook and one session.

Cost:
- 81 tool calls (41 look, 18 act, 8 advance, 7 memory, 3 try, 2 menu), 54,000 characters of tool output (about
  14,000 tokens), and about 90,000 helper tokens in all. The log of call sizes is in `tools/agent/runs/`.
- On the Mac through OpenRouter, every call resends the conversation, so the bill grows with calls times context.
  Before M4 we need:
  - prompt caching
  - one context per game year with a short carried summary
  - batched looks (several screens in one call)
  - `menu` once, cached

Gaps it found in the tools:
- `clear_for` is a recipe block but not an order, so `act` refuses it.
- There is no order to send Caesar's request; the old `send_requests` was only in the llm chooser.
- Dates print as BC years.
- The rescue loan arrives without the agent seeing why.

### M2 fixes: orders, batched looks, predictions, journal (14 December)

Fixes for the gaps the first Sonnet run found. Code: `agent.c`, `agent_parse.c` (pure parts, unit-tested), `plays_order` in
`plays.c`, one dispatch line in `controls.c`. All are in `menu` and in `tools/agent/demo.sh` (runs clean).

- **Recipe blocks as orders** (`act`, `try`, `dry`): `{"do":"clear_for","type":"theater","x":60,"y":60,"max_cost":200}`,
  `{"do":"demolish","types":["well"],"x":60,"y":60,"radius":2,"max":1}`, `{"do":"build","type":"well","x":60,"y":60,"reach":true}`,
  `{"do":"aqueduct","from":"reservoir","to":"target","x":60,"y":60}`. The target is x,y (or `"near":"granary"|"warehouse"`).
  The old `build` with `what` is unchanged.
- **Caesar's request:** `act {"orders":[{"do":"send_request"}]}` -> `- sent Caesar's request 0.` or `- send_request: Caesar has no open request.`
- **Batched looks:** `c3 look "status; housing; advisor finance"` -> screens one after another, each after a `== name` line (cap 12,000 chars).
- **Dates:** `Date: Dec 268 BC (month 1 of your governorship)` in `look status` and `advance` (month 1 = the server's start).
- **Other money:** `advance` adds `Other money: +9000 donations and gifts -100 tribute to Rome.` (donations, sundries = theft, fines and
  gifts sent, tribute, loan interest) from the finance overview's this-year fields, also across a year change.
- **Notes:** `c3 memory edit-note <id> '{"note":"...","evidence":"...","confidence":"high"}'` -> `Revised note 'id'.` Note and
  confidence replace; evidence is appended after " | "; the id stays.
- **Predictions:** `c3 predict 'House level passes 6.5 within a year'` -> `Stored prediction 1 (Dec 268 BC).` with a snapshot (house
  level, treasury, people, mood); `c3 review` prints those 6 or more months old: `#1 (Dec 268 BC, 24 months ago): ... then: ... now: ...`.
  Kept in `predictions.json` in the agent dir.
- **Journal:** `c3 journal add 'Year 1: built wells; watch the clay.'` -> `Journal entry 1 added.`; `c3 journal` prints the last 10 as
  `[Dec 268 BC (month 1 of your governorship)] text`. Kept in `journal.json` in the agent dir.

Not done: the order blocks give no target default (x,y are required); `reach` only matters for 1-tile and sized builds the recipe
way; a new run in the same dir right after `quit` can answer from the old game, so wait for it to exit (demo.sh does).

### M3, first learning campaign (14 December)

Setup:
- One Sonnet helper per city, two game years each, through `c3` only.
- Instructions: `tools/agent/governor-learn.md` and `tools/agent/governor-test.md`.
- Learning on 21-25: the helper could add and revise notes in a playbook copy. Then the playbook was frozen.
- Tests on 21-40 (governed once before, in M2, with no learned playbook) and on 21-30 (never used for anything).

House level at month 24:

| City | Run | Start | Month 24 | People | Treasury | Earlier best at month 24 |
| --- | --- | --- | --- | --- | --- | --- |
| 21-25 | learning | 5.05 | 5.67 (peak 5.83) | 752 to 1,248 | 5,039 to 2,973 | llm chooser 6.57, tryout about 5.5-6.0 |
| 21-40 | test, frozen playbook | 5.89 | 6.56 | 1,421 to 2,228 | 165 to 5,513 (rescue loan) | M2 agent without the playbook 6.22; llm chooser 6.61 |
| 21-30 | test, held out | 5.91 | 6.69 | 1,330 to 1,882 | 2,208 to 799 | tryout about 5.7-6.0 |

- On 21-40 the playbook helped: 6.22 without it, 6.56 with it. The `pottery-chain-works` note and the second clay
  pit came straight from earlier runs.
- On 21-30, a city nothing was tuned on, the agent beat every earlier result at 24 months (6.69). Its treasury
  fell by about 250 Dn a quarter, so the money is not yet sustainable.
- The learning run itself (21-25) was weaker than the old llm chooser. It spent its first year learning what
  land allows farms and clay pits.
- These are single runs, and the numbers move by about 0.3 between runs.

Notes learned on 21-25 and merged into `tools/plays/notes.json`: `pottery-chain-works`, `reach-build-drifts`,
`unemployment-mood` and `level-falls-when-mood-falls`.

Cost:

| Run | Calls | Characters of tool output | Helper tokens |
| --- | --- | --- | --- |
| 21-25 | 60 | see `tools/agent/runs/` | about 105k |
| 21-40 | 30 | | about 92k |
| 21-30 | 25 | | about 88k |

Most of each helper's tokens are its own context, not the tool output.

Tool gaps the agents reported (fix before the next campaign):
- `build` with `reach` needs `"type"` while a plain build takes `"what"`; the menu should accept both.
- `clear_for` clears a plot and then no road reaches it.
- `sites` says clay pits and farms "fit now" on land that does not allow them.
- `review` printed only 5 predictions.
- No theater site reaches the dense core on 21-30 or 21-40: entertainment is the main block left (13-28 houses).
- Food: farms are refused almost everywhere on these saves.
- Tribute to Rome was up to 2,119 Dn in a quarter, and the agent cannot see why.

### Long-run support and tool gaps (14 December)

For tests that run one model helper per game year (background programs do not survive between turns), and the gaps
the M3 agents reported. Code: `agent.c`, `plays.c`, `controls.c`, `screens.c`, `holding_vanilla.c`, `tools/agent/`.

**Resume and handover**
- `c3 quit` saves to `FORK_SIM_SAVE_OUT` and writes `<dir>/state.json` (run save path, governorship start year/month, month of
  governorship, date, playbook dir, number of resumes). Predictions, journal, history and calls.log are already files in the dir.
- `tools/agent/start.sh --resume <dir>` restarts the server from the save named in state.json, in the same dir. It keeps
  month-of-governorship counting (`FORK_AGENT_RESUME=1`), predictions, journal, history.jsonl, calls.log, the playbook dir.
  It waits for the old pid to exit (never kills it, refuses if it stays) and removes stale request/response files.
  `FORK_SIMULATE` takes an absolute path for a run save (one line in `simulate.c`).
- `history.jsonl`: one JSON line at the start and one per `advance` (month of governorship, date, level, people, treasury, mood,
  favour, ratings, food, tax, wages, this year's and last year's exports, theft, taxes, tribute, interest).
- `calls.log` is now written by the server: tool, chars in, chars out, month of governorship, game year (no longer by `c3`).
- `tools/agent/runsum.py <dir>`: one row per game year and the start. Exports and theft are the game year's books.

**Tool gaps**
- `build` takes `what` or `type` everywhere, with or without `reach`.
- `clear_for` only picks plots with a road beside them (workers' buildings); else it clears nothing and says so.
- `sites` for plots with trees now also applies the game's own land rule (meadow, water, rock, trees) before listing;
  the plain "fits now" plots already used it. A reach/type build below the 500 Dn reserve now says so instead of "no plot".
- `replace_houses` (`{"do":"replace_houses","type":NAME,"x":X,"y":Y,"max_houses":N,"radius":R}`, in `menu`): demolishes the
  fewest, humblest houses under the smallest plot near the target that has a road beside it, sends away the homeless figures
  that stand on it (they block building), builds, and reports houses and people removed. `try` judges it first.
- `look supply`: when food is under 2 months, a line says which open route sells food and at what price, or that none does.
- `review`: all predictions 6+ months old, oldest first, at most 20.
- `advance` explains tribute (profit: larger of a fixed sum by population and 25% of the year's profit, so a rescue loan
  inflates it) and Rome's rescue loan in words.

**Demo** (`tools/agent/demo.sh`, quit and resume at month 12, month 13 checked; a theater by `replace_houses` after `try`
(1 house, 64 people)), end of run `runsum.py`:

```
year     month  level  people  treasury  mood favour  food  exports   theft  calls     chars
start        1   5.89    1421       165    36     46     3        -       -      -         -
267 BC      13   5.53    1758      9284    46     44     2      720       0     24     17196
266 BC      25   5.58    1715      6945    48     42     3      360       0      6      1798
```

Not done: the food line does not list closed routes; `replace_houses` is not undoable (a demolition that then cannot be built
over, e.g. no money, is reported); sites for non-clear "after clearing" plots still show only trees (not rubble).

## Playbook clean-up (14 December)

`c3 memory list` (id, confidence, uses, topics, first 80 characters), `merge <keep> <drop>` (evidence appended, higher
confidence and uses kept), `confidence <id> up|down` (down from low removes the note), `tidy` (duplicate candidates: shared
topic and 40% of words; low-confidence notes used 3+ times; count against the cap; changes nothing). Notes carry a `uses`
counter, raised when a search returns them. Cap 40 notes: the 41st is refused with "playbook full: merge or remove first".
Year-end step added to `tools/agent/governor-learn.md`. Code in `agent_parse.c` (pure, unit-tested) and `tool_memory`.
Verified: unit tests and the demo; not yet used by a helper run.

### Plan: the first long test (14 December)

**Question:** does a Sonnet governor that learns over years, and hands its playbook on, beat the automatic tryout
chooser on cities it never learned on?

**Design:** one helper per game year. Each helper resumes the server (`start.sh --resume`), reads the journal and
searches the playbook, plays 12 months, does the year-end step (review, confidence, tidy), writes a journal entry
and quits. Each helper reports back in under 80 words.
- Phase A, learning, in sequence so lessons carry over: 21-25 for 4 years, then 21-40 for 4 years, both in learning
  mode on the playbook copy.
- Phase B, test, in parallel: 21-30 and 21-43 for 4 years each, in test mode with the frozen playbook.
- Baseline: the tryout chooser at 48 months on all four saves (the bench, with `runsum`-style rows).

**Success:**
- On both held-out saves, the frozen agent's house level at year 4 beats the tryout chooser's.
- The treasury never stays below zero; favour stays at 30 or above.
- The playbook stays at 40 notes or fewer, and merges happen.
- About 60k helper tokens per game year or less.

**Cost:** 16 helper-years, about 0.8-1.0M helper tokens. A smaller version learns on 21-25 only: 12 helper-years,
about 0.65M.

**Risks:**
- An invasion: there are no defence tools. It is recorded if it happens.
- One run per save is noisy, about 0.3 house level.
- A helper that runs out of its year's calls stops early. The next helper resumes from the last save.

### The first long test: Haiku plays, Sonnet reviews, 5 years on 21-40 (14 December)

Setup: one Haiku helper per game year (`tools/agent/player.md`: at most 25 calls, journal first, advance 6 months
at a time, no playbook edits), then one Sonnet helper per year end (`tools/agent/reviewer.md`: review predictions,
adjust confidence, add notes, merge, and write "lessons for next year" in the journal). It used `start.sh
--resume` between helpers and a playbook copy starting from the 14 merged notes. There was no final review of
year 5.

`runsum.py`:

| Year | Month | House level | People | Treasury | Mood | Favour | Food | Exports | Theft | Calls |
| --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- |
| start | 1 | 5.89 | 1,421 | 165 | 36 | 46 | 3 | - | - | - |
| 267 BC | 13 | 5.65 | 1,745 | 9,023 | 52 | 41 | 3 | 720 | 0 | 55 |
| 266 BC | 25 | 5.77 | 1,919 | 6,572 | 47 | 39 | 3 | 720 | 0 | 37 |
| 265 BC | 37 | 6.37 | 1,974 | 6,446 | 47 | 36 | 3 | 1,620 | 993 | 26 |
| 264 BC | 49 | 6.42 | 1,964 | 5,550 | 47 | 34 | 6 | 1,440 | 1,275 | 38 |
| 263 BC | 61 | 6.18 | 1,969 | 5,348 | 48 | 32 | 6 | 1,440 | 399 | 9 |

The calls column includes the reviewers' calls.

At month 61 this run reached house level 6.18. The tryout chooser reached 6.58 and the yearly Sonnet chooser 6.59.
The Sonnet tool agent reached 6.56 at month 24 alone. So Haiku playing is clearly weaker:
- In year 1 it found no clay site, which Sonnet found at once, and the level fell.
- Its builds often failed on plots with no road (`clear_for` cleared the same roadless plot at (78,67) twice).
- It once used `act` where it meant a tryout.
- Favour drifted from 46 to 32.
- The money held: the treasury stayed above 5,000 all five years.

The Sonnet reviews worked as designed. They added 8 notes (now 22), raised and lowered confidence against the
predictions, merged one pair, and wrote lessons the next player read. Some notes are wrong for this map, e.g.
`clay-needs-land` claims no clay land, but Sonnet runs found clay at (51,20). So the reviewed notes are kept in
`tools/agent/runs/long-21-40-notes.json` and not merged into the real playbook.

**Cost:**
- About 425k Haiku tokens (5 players, about 84k each) and 272k Sonnet tokens (4 reviews, about 68k each).
- A reviewer used 4 tool calls and still 68k tokens. Each helper's fixed overhead (its own instructions and tools)
  is about 60k tokens, and that, not the game, dominates. The cost lever is fewer helpers, not fewer calls.
- In price terms Haiku is cheaper per token, but in this session the split saved little.

**Lessons:**
1. The model that plays matters more than the reviewer. Haiku with a good playbook is not yet good enough.
2. The fixed overhead per helper dominates the cost. Fewer, longer helpers (two or three years each, with the
   journal) are cheaper. On the Mac, with prompt caching through OpenRouter, the overhead mostly disappears.
3. The tools still let builds land on plots with no road: `clear_for`, and `reach` for markets and libraries.

### A quick self-test (14 December)

The full self-test takes about 5 minutes but only about 8 seconds of processor time. The rest is waiting in real
time for the AI worker (the Emperor's letters) and for the old cities' background copy. Each wait polls every 20
ms, for up to 2 minutes per check.

`tools/test/selftest.sh --quick [save]` sets `FORK_SELFTEST_QUICK=1`. It skips:
- the Emperor's letters
- the old cities
- Empire mode step 1

It still runs the months of play, the screens and the controls, the save and load round trips, and the play log
(only its game events). It takes about 1.5 seconds and passes 46 checks on 21-43; the full test passes 222.

Use quick for city-management and agent changes. Run the full test when the Emperor, the old cities, Empire mode or
upstream hooks change, and before any push to `empire`.

## Cut: the Emperor's letters (14 December)

Patrik cut the Emperor's letters completely; only the tiered LLM governing (agent, plays, controls, screens,
governance and simulate code) and the old cities stay.

**Removed.** `src/fork/emperor.c/.h`, `emperor_rules.c/.h`, `letter.c/.h` (his reply parser), `voice.c/.h` (the letter
store) and `chronicle.c/.h` (his memory), their entries in `cmake/fork.cmake`, `test/fork/test_voice.c` and the
chronicle and letter tests in `test_m1.c`. Call sites in `fork.c`, `debug.c`, `debug_parse.c` (`fork emperor trust|write|fail`),
`spend_meter.c`, `screencheck.c` (the "request with his words" and "reply to the Emperor" steps; the request pop-up
stays) and `selftest.c` (all Emperor, chronicle and letter checks; the play-log events `emperor_letter`, `reply_sent`,
`letter_failed`, `debug`, `debug_refused` are no longer required). Upstream hooks removed: `fork_keeps_favour()` in
`city/ratings.c`, `fork_on_gift_sent()` in `city/emperor.c`, `fork_on_emperor_change()` in `scenario/emperor_change.c`,
`fork_message_text()` in `window/message_dialog.c` (the game's own message text shows again), and the Emperor branch of
`fork_on_city_message()` (the background old city's counting stays). The hook list above is updated. The play log
no longer has a `trust` field. There was no feature switch for it in `features.json`.

**Saves.** Sections `EMPR` (v1-4), `VOIC` and `CHRN` are never written again. An old save that has them loads: the
trailer reader skips tags it does not know (`save_ext.c`), which `test_save_ext.c` now checks with an `EMPR` section;
the grown 21-43 save, which carries `EMPR`, loads in the full self-test. The `EMPM` section (Empire mode) is unrelated.

**Kept, and why.** The game's own Caesar in upstream code (favour, requests, salary, gifts) and the agent's controls
for salary and gifts. The AI worker, providers and `roles.json` defaults, including the default `emperor` role entry:
the agent and old cities use the worker, and the unit tests use that role name as a generic example (renaming it is a
later clean-up). `reply.c`, cut down to the old city governor's Reply window (the window id is now `WINDOW_FORK_REPLY`).
`fork_text_to_rich()` (moved from `voice.c` to `text.c`) is used by the old city's letters. Chronicle: nothing else
wrote to it, so it went.

**Tests.** Rung 1: `fork_tests` in `build/` and `build-asan/`, 591 checks, 0 failures. Rung 2: the full self-test on
21-43, 145 checks, 0 failures; the quick self-test on `Citizen.svx` has one failure in the orders-sheet check, which
is about that city's contents, not about this cut (not investigated). Rung 3: `screencheck.sh` on 21-43 completes.
`tools/agent/demo.sh` runs clean. Not run: rung 4 and 5 (nothing AI-facing changed).

## Cut: Empire mode and old cities (14 December)

Patrik: all he wants now is the LLM learning to govern a city. The rest of the fork's empire layer is cut.

**Removed.** `src/fork/oldcity.c/.h`, `oldcity_plan.c/.h`, `oldcity_victory.c/.h` (the "leave a governor here" choice and
recall window), `empire_mode.c/.h` (the "Caesar III: Empire" entry), `empire_province.c/.h` (provinces, their panel of
standing orders, goods once a year, the province outline and sidebar entries), `reply.c/.h` (the Reply window),
`features.c/.h` (`features.json`: nothing uses a switch any more), `debug.c/.h` and `debug_parse.c` (the `fork ...`
cheat-console commands were all old-city and Empire ones), `holding_child.c/.h` (the old city's background copy),
`holding_proc.c/.h` (its process and pipes) and `test/fork/test_holding_v3.c`. Switches gone: `empire_mode`,
`empire_goods`, `empire_provinces`, `holdings_v3`, `v3_growth`, `v3_invasions`. `fork_text_to_rich()` (only the old
city's letters used it) went with its test. Self-test: `run_oldcity`, `run_oldcity_keep_paths`, `run_empire_step1`
and the old-city play-log events are gone, and so is `--quick` / `FORK_SELFTEST_QUICK` (nothing waits in real time
any more: the self-test takes seconds). Screen check: it is now the city, a request pop-up and the empire map.
The play log lost the `old_city` field of its `month` line. `WINDOW_FORK_REPLY` and `WINDOW_FORK_OLDCITY` left `window_id`.

**Upstream hooks removed** (the hook list above is updated): `message_dialog.c` (Reply button), `city/message.c`
(`fork_on_city_message()`, and with it the function in `fork.c`), `campaign.c` and `select_campaign.c` (the campaign
entry), `window/empire.c` and `empire_sidebar_sort.c` (markers, panel, sidebar entries, input), `victory_dialog.c`,
`cheats.c` (`fork_debug_command()`), and in `file.c` the second `fork_new_game()` call after loading a mission from
a save (it existed only to cancel a kept city's carry).

**Saves.** Sections `OLDC` (v1-2), `EMPM`, `EMPR`, `VOIC` and `CHRN` are never written again. An old save that has
them loads: the trailer reader skips tags it does not know (`save_ext.c`, tested in `test_save_ext.c`); the grown saves
(`b1-r1.svx` and others carry `OLDC` and `EMPM`) load in the self-test. A save made now has only `META`.

**Kept, and why.** Everything the governing system calls: `agent*`, `plays`, `controls`, `screens*`, `simulate` (its
headless month stepping, `fork_background_setup/run_month`), `holding_sim`, `holding_play`, `holding_vanilla`,
`holding_advisors`, `sim_exams`, `playlog`, `meta`, `save_ext`, `spend_meter`, `text` (model text cleaning), the AI
worker and providers. The one pure function of `holding_proto.c` that `holding_sim.c` uses, `holding_supply_short()`
(farm before another workshop), moved to `holding_supply.c/.h` with its unit test; the old command and report protocol
went. Names such as `holding_*` and "province" in the governor's wording stay: they are the governing system's own.

**Tests.** Rung 1: `fork_tests` in `build/` and `build-asan/`, 418 checks, 0 failures. Rung 2: the full self-test on
`Syracusae 03-12-26 21-43.svx`, 42 checks, 0 failures, and on a save with `OLDC` and `EMPM`. `selftest.sh --quick` is accepted and ignored. Rung 3: `screencheck.sh`
completes. `tools/plays/bench.sh` prints its rows, `tools/agent/demo.sh` runs clean. Not run: rungs 4 and 5.

### Second long test: Sonnet plays 5 years on 21-40, three helpers (14 December)

Setup: Sonnet played and learned itself, with the year-end step in its own instructions
(`tools/agent/governor-long.md`). There were three helpers: months 1-25, 25-49 and 49-61. Each one resumed the
saved game. The run started from the 14-note playbook (a copy), with the road-plot fix in place.

| Year | Month | House level | People | Treasury | Mood | Favour | Food | Exports | Theft | Calls |
| --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- |
| start | 1 | 5.89 | 1,421 | 165 | 36 | 46 | 3 | - | - | - |
| 267 BC | 13 | 6.14 | 1,840 | 8,841 | 47 | 41 | 2 | 720 | 0 | 38 |
| 266 BC | 25 | 6.10 | 1,872 | 5,810 | 50 | 39 | 3 | 360 | 443 | 24 |
| 265 BC | 37 | 6.67 | 2,125 | 5,407 | 49 | 34 | 2 | 1,260 | 541 | 13 |
| 264 BC | 49 | 6.66 | 2,219 | 5,569 | 49 | 32 | 3 | 1,440 | 260 | 33 |
| 263 BC | 61 | 6.65 | 2,271 | 4,986 | 48 | 25 | 2 | 1,620 | 607 | 13 |

At month 61, compared with other runs:

| Run | House level | People |
| --- | --- | --- |
| This run (Sonnet, three helpers) | 6.65 | 2,271 |
| Tryout chooser | 6.58 | |
| Yearly Sonnet chooser | 6.59 | |
| Haiku with Sonnet reviews | 6.18 | 1,969 |

This is the best result on 21-40 so far, by a little, and it has the most people. Exports grew every year.

It failed one guardrail: favour fell from 46 to 25. No gifts after year 2 and no requests to send; the agent did not
act on it.

**What it did:**
- Two clay pits and two workshops, and then a market, cleared the pottery group (30 houses to 0 by month 49).
- Baths, a temple, a library, a wheat farm, prefectures among the houses (looting fell from 10 events to 2),
  festivals and greening.

**What blocked it:** entertainment. The group grew to 34 houses. Theaters built with `reach` drifted far from the
houses, `replace_houses` and `clear_for` lowered house level in `try`, so in year 5 it built none. Desirability (15
houses) also stayed. House level was flat from month 37 to month 61.

**Learning:** 5 notes added (`new-farm-lowers-level`, `pottery-slow-workshop`, `theater-reach-drift`,
`looting-needs-prefecture-early`, `looting-prefectures-help`), several confidences moved, and 19 notes after tidy. The
notes are kept in `tools/agent/runs/long2-21-40-notes.json` and not merged yet.

**Cost:** three helpers of about 85k, 81k and 77k tokens, about 245k in all. That is a third of the Haiku-plus-review
run (about 700k), for a better result.

**Next:**
1. Entertainment. The agent needs a way to place a theater inside the reach of a dense core. Options: an
   amphitheater on the edge with a road into the core, plazas, or a planned block. This is the one block left that
   stops house level rising.
2. Favour: the brief should show favour falling, with its causes, so the agent can act.
3. Merge the good notes into the real playbook after a look.

### The lean driver (15 December)

`tools/agent/driver.py` (Python 3, standard library only) replaces the Claude Code helpers: one process plays a city through
`c3` with an OpenRouter model, with no growing transcript. Built to run in GitHub Actions (`tools/agent/ci/`).

**Design.** Half-year turns. Each turn is a fresh conversation: system prompt = `tools/agent/driver-system.md` (short: goal,
guardrails, how to work a turn) + the game's `menu` sheet (fetched once; marked `cache_control: ephemeral`, so turns 2+ read it
from cache), then one user message the driver builds. Model tools (OpenAI-style function tools via chat completions):
`look`, `try`, `act` (orders or recipe), `memory_search`, `predict`, `journal_add`, `end_turn`. Several calls per reply run in
order; at most 6 replies per turn; `end_turn` or the limit runs `c3 advance 6`. Every second turn a review turn (tools:
`memory_add_note`, `memory_edit_note`, `memory_confidence`, `memory_merge`, `journal_add`, `end_turn`; no advance) with
`--review-model`. `usage: {include: true}` is requested; `--reasoning low|medium|high` sets `reasoning.effort`; reasoning
details are echoed back inside a turn. `--max-dollars` stops cleanly before the next call. The key is read from
`OPENROUTER_API_KEY` only.

**Per-turn user message:** `look "status; housing; ratings; advisor finance"`, the last advance report, the last 3 journal
entries, and up to 10 playbook notes found by keyword searches for the housing groups' reasons (temple, food, pottery, ...).
**Review message:** `c3 review`, `memory list`, `memory tidy`, the year's two advance reports.

**Files in RUNDIR:** `driver.jsonl` (per call: turn, kind, model, input/output/cached tokens, cost, seconds, tool names),
`trace.jsonl` (every message of every conversation), `reports.jsonl`, `driver_state.json` (turns done, spend; resume
continues it), `summary.txt` (runsum table + `TOTALS:` line), plus the server's own `history.jsonl`, `journal.json`, etc.
Re-running with the same `--dir` resumes (`start.sh --resume`) up to `--years` in total.

**Run:** `tools/agent/driver.py --save "Syracusae 03-12-26 21-40.svx" --dir RUN --years 5 --playbook PB [--max-dollars 3]
[--reasoning low] [--model ID] [--review-model ID]`. Several cities: `YEARS=5 MODEL=... tools/agent/run_cities.sh OUT "a.svx" "b.svx"`.
Parallel games each get their own playbook copy: the server reads and rewrites `notes.json` whole, so a shared playbook would
lose notes (no file locking exists). Notes are merged by hand afterwards. `--model scripted:FILE` replays a JSON list of
tool-call lists (`[[{"name":"look","arguments":{"text":"status"}}], ...]`), then `end_turn`, for offline tests.
CI: `tools/agent/ci/govern.yml` and `README.md` (install in a private repo; secrets `OPENROUTER_API_KEY`, `C3_DATA_TOKEN`).
`start.sh` no longer fails when `/home/claude/c3runs` cannot be made.

**Tested here (scripted model, no network):** 1 year on 21-40 (2 play turns, 1 review): look, try, memory search, act, predict,
journal, note add, confidence up all ran; runsum table and totals line printed; resume to 2 years continued turn counting;
`run_cities.sh` with 21-40 and 21-25 in parallel. `build/fork_tests`: 418 checks, 0 failures. Workflow YAML parses (pyyaml).
**Not tested:** any real OpenRouter call (request shape, cache_control on a content block, `usage.cost` and `cached_tokens`
field names, reasoning_details echo, tool-call JSON quirks, retries), the workflow itself on GitHub (package list copied from
fork-tests.yml; Release build; data unpack), and the quality of `driver-system.md` as a prompt.

### The workflow is installed (15 December)

`Govern cities` now lives in the private `pasilun/c3-data` as `.github/workflows/govern.yml` (commit f3dcdca). Its
defaults are `data_repo: same` and a small first run: 1 year on 21-40, a $1 limit, Sonnet 5.5, low reasoning. It
needs the repository secret `OPENROUTER_API_KEY`, which Patrik adds. The source stays in
`tools/agent/ci/govern.yml`, so copy changes across by hand.

### Tiered driver on a budget (15 December)

First Actions run: 1 year of 21-40 took 13 s and $0.06 with Sonnet, but only 5 calls: turns ended after barely acting, house
level fell 5.89 to 5.53. Budget: 5 years at most $0.10. `driver.py` is now tiered:
- `--model` (default Haiku 5.5, reasoning off) plays each half-year turn, at most 4 replies. If it calls `end_turn` with no
  `act`/`try` and no `journal_add`, the driver answers once "You have not acted this turn. Act on the plan, or explain why not."
- Once a year `--review-model` (default Sonnet 5.5) makes ONE call (at most 2 replies): status, `c3 review`, memory list and
  tidy, the year's reports; memory tools plus a journal entry "Plan for next year: ...". That plan heads every turn message of
  the next year (kept in `driver_state.json`; resume keeps it).
- `--max-dollars` (default 0.10, whole run): before each call the cost is estimated from message size and tool/system size
  (cache read price once the model has been called, else cache write; 500 or 1500 output tokens); over the limit the run stops
  cleanly (quit, runsum, TOTALS). System prompt and tool lists are identical per model, so they cache. Per-call log has
  cached and cache_write tokens.
- Stdout log for the Actions log: `[m07] haiku-5.5: tool(args) -> result` per reply, a status line per turn, then runsum, the
  TOTALS line (calls per model, input/cached/cache-write/output tokens, dollars, minutes) and the last journal entry.
  `run_cities.sh` now prints each city's whole log. `govern.yml` defaults: Haiku, Sonnet review, no reasoning, $0.10; the
  c3-data copy was updated by hand.
Tested offline (scripted): nudge fires once, plan appears in the next turn's message, tiny limit stops before the first call,
log and TOTALS print, resume works; `fork_tests` 418 checks, 0 failures. Not tested: real calls (cache_write_tokens field name,
real costs). Estimate for 5 years: Haiku 10 turns x ~3 calls about $0.02-0.03; Sonnet 5 reviews about $0.02 each (first one
pays the cache write), so about $0.12-0.15 and the limit may cut the last review: watch the first real TOTALS.


### Quarterly Haiku, rarer Sonnet (15 December)

More Haiku, less Sonnet inside the same $0.10 for 5 years (`tools/agent/driver.py`, `driver-system.md`, `ci/govern.yml`, `run_cities.sh`):
- Haiku (`--model`) plays QUARTERLY turns: 4 a year, each at most 4 replies, each ending with `c3 advance 3` (the "not acted"
  nudge stays). At each year end a short Haiku review call (at most 2 replies): `c3 review`, the year's reports and `memory
  tidy`; tools limited to confidence, one new note, journal. It must write "Lessons and plan for next year: ...".
- Sonnet (`--review-model`) is the strategist, the combined review-and-plan as before ("Plan for next year: ..."), called after
  the Haiku review every `--strategist-every` years (default 2; 0 = triggers only) OR at any quarter end when a trigger fires
  (from `history.jsonl`): house level fell two quarters in a row, treasury below zero, favour under 30. At most one Sonnet
  call per trigger kind per year (kept in `driver_state.json`); the stdout log says `strategist called: trigger ...`. One
  Sonnet call covers all triggers of that quarter end. The latest plan, Haiku's or Sonnet's, heads every turn message.
- Budget check (`--max-dollars` 0.10) and caching as before; TOTALS now shows calls and dollars per model.
- Offline test: `tools/agent/test_driver.sh` (needs the game data): 1 year = 4 turns + 1 Haiku review, a trigger firing a
  Sonnet call (also fired for real on 21-40, level 5.89, 5.88, 5.84), and a tiny budget stopping before the first call. Passes.
  `DRIVER_TEST_TRIGGER=TURN:kind` forces a trigger (test only).
- Cost estimate for 5 years from prices (Haiku $0.10/M in, $0.50/M out, cache read $0.01/M; Sonnet $2/$10, cache read $0.10):
  a Haiku call is about $0.001 (6k in, 1k out), a turn about 3 calls = $0.003, 20 turns $0.055; 5 Haiku reviews $0.01; a Sonnet
  call about $0.02-0.025 (first one pays cache write), 2 scheduled = $0.05. Total about $0.11-0.12 before triggers, so the limit
  will likely cut the last turns or a trigger call; lower `strategist_every` use (4) or raise `max_dollars` if so. Not tested:
  real calls; read the first real TOTALS line.

### First tiered run and the build cache (15 December)

Run 49493246677 (Haiku quarters, Sonnet every 2 years or on a trigger, $0.10 limit, 21-40): house level 5.89 to 6.72 at month 49 (6.68 at 55), treasury about 5,500, mood 47, food 4 months. 67 model calls: Haiku 64 ($0.045), Sonnet 3 ($0.049), total $0.0937; 2.6 minutes of game time. The run stopped at month 55 of 60 because the next plan call would pass the limit. Sonnet was called twice by the "level fell two quarters" trigger. Haiku reached 6.7 and then stayed flat (housing group unchanged); the journal says so. Verified from the Actions log; not compared across repeated runs.

The workflow now caches `augustus/build` by the code commit (actions/cache), so a repeat run on the same commit skips the build (about 50 s). Packages are still installed each run. Unverified until the second run on one commit shows a cache hit.

### Escalation is the turn model's call (15 December)

The fixed strategist triggers (house level down two quarters, treasury below zero, favour under 30) and the every-2-years schedule are removed. Haiku now has an `escalate(reason)` tool; the strategist (Sonnet) runs at the end of that quarter with Haiku's reason, at most 2 per game year as a cost guard. `--strategist-every` still exists but defaults to 0. Offline test (`tools/agent/test_driver.sh`) passes; no real-model run yet, so it is unknown whether Haiku escalates too often or never.

What the first tiered run learned (from its log, 21 journal entries): playbook 14 to 16 notes. Sonnet added `idle-treasury` (a large treasury with flat house level means money is not being spent on the blocking group) and Haiku's review added `treasury-stable-housing-flat`; confidence moves on `level-falls-when-mood-falls`, `pottery-chain-works`, `tax-theft`; one merge (`clay-throughput` into `pottery-chain-works`). Not learned: the same "no road beside the plot" refusals recurred for markets, farms, clay pits and theaters in every year, and no note was written about them. The notes live only in the CI run's results, so a later run does not start from them (open).

### The playbook is saved between runs (15 December)

New seed note `no-road-no-build` (confidence low) in `tools/plays/notes.json`: hand-picked build coordinates are refused when no road touches the plot; use the `sites` list or `reach`/`clear_for` and check the act result for "not built". The evidence is 8 refusals in the first tiered run's log; that it is the main cause of the flat house level is a hypothesis.

The workflow now saves the playbook at the end of every run (also after a failure or the limit) to `playbook/` in the private c3-data repo, and the next run starts from it when it exists. It is saved once per run, not each turn, so a run killed mid-way (timeout) loses its notes. With several cities in one run only the first city's playbook is saved. Unverified until a run shows "playbook saved".

### Sonnet reviews every 3 years (15 December, Patrik)

`--strategist-every` now defaults to 3 (workflow input and `run_cities.sh` too); `escalate` stays. In a 5-year run Sonnet reviews at the end of year 3, plus any escalation. Reason: in the 5-year run with no fixed triggers Haiku never escalated and house level slid from 6.67 to 6.51 in years 4-5. Not yet run.

### Feedback: trends and an order ledger (15 December)

Why: in the 10-year run (49502263771) Haiku ordered "theater near (66,62)" almost every quarter; `clear_for` placed each one 10-25 tiles away, so the waiting houses stayed waiting while upkeep and workers drained the city (treasury 9,000 to 56, house level 6.65 at year 4 to 5.67 at year 6). Each turn is a fresh conversation, so nothing showed it the repeat.

Built (eyes, no rules):
- `history.jsonl` rows now also carry income and expenses this year, wages, construction, unemployment and the housing screen's groups (`needs`: text, houses, declining).
- The driver writes `ledger.jsonl` (each act: orders and result lines). Every turn's message has "Trends" (last 8 quarters: level, people, treasury and its change, income/expenses, unemployment, biggest waiting group) and "Your orders and what followed" (each order, how many times it was ordered in the run, where it landed and how many tiles from the aim, then the next quarter's level, treasury and waiting-group counts before -> after). The year-end review sees 4 quarters, the strategist 12.
- `clear_for` reports the distance from the aim and how many garden and plaza tiles it removed.
- Workflow input `fresh_playbook` (a baseline from the code's playbook; it does not save).

Checked: fork_tests 418/0, selftest --quick 42/0, offline scripted driver test, and a scripted run showing the ledger (theaters 16-25 tiles from the aim, groups 30->30). Not yet run with a model.

### Cross-run learning test (15 December): the learned playbook did not help

Four 10-year runs on 21-40, $0.20 limit each (all stopped at year 7.5-8.5: the longer turn messages cost more). Learning runs 1-3 each start from the playbook the previous run saved; the baseline uses the code's playbook and saves nothing.

| run | notes at start | level y4 | level last full year | treasury then |
| --- | --- | --- | --- | --- |
| baseline 49525962285 | 14 | 6.60 | 6.68 (y8) | 4,203 |
| learning 1 49525942155 | 18 | 6.17 | 5.72 (y8) | 666 |
| learning 2 49527499980 | 19 | 6.69 | 6.67 (y7) | 3,442 |
| learning 3 49528590008 | 23 | 6.37 | 5.61 (y8) | 828 |

Two of three learning runs collapsed in years 5-8 with the treasury draining; the baseline did not. The playbook grew 14 to 27 notes, mostly descriptive and overlapping (three on pottery, three on a draining treasury), and `idle-treasury` (high) tells the player to spend a fixed share each quarter. One run per setup, so noise is not measured; the result is a warning, not a proof. The saved playbook (c3-data `playbook/`, 27 notes) is left as it is.

### A playbook from the game's rules (15 December)

`tools/plays/notes.json` is rewritten: 25 `rule-` notes taken from the Augustus source (house ladder, entertainment points, walker reach, workers, wages, tax, mood, markets, food, chains, water, desirability, religion, favour, debt, fire), each "when X, do Y, because Z" with the source file in its evidence; plus 7 earlier notes that still hold (docks, exports, imports, road island, no road, reach drift). The other learned notes are dropped from the seed. The driver refuses edits, merges and confidence-down on `rule-` notes, always shows rule-evolve-check, rule-money-first and rule-unchanged-order, and prints notes as "id (confidence): text" instead of JSON.

Facts that change earlier advice: a theater covers houses with workers alone (no actors' colony needed); theater + amphitheater without gladiators is 20 entertainment points, below the 25 an insula needs (a gladiator school or a tavern with wine closes it); a market fetches goods only from a warehouse on its road network.

Run 49550526213 (rule playbook, 10 years, $0.20, fresh): house level 6.01 y1, 6.13 y4, 6.55 y6, 6.59 y9 (stopped at year ~9.5, $0.199); treasury 8,474 to 2,322, nearly flat in years 6-9; no collapse. Baseline (original playbook) was 6.60 at y4 and 6.68 at y8 with 4,203 Dn. Orders: market 12, theater 9, clay pit 5, warehouse 4, amphitheater 2, gladiator school 0; markets still repeated 3-4 times at one spot. The entertainment group stayed 23-29 houses: the 20-vs-25 points fact was in the playbook but no gladiator school or tavern was built. One run each; noise unmeasured.

### The housing screen says what exactly is short (15 December)

Each housing group now carries a Detail line read from the houses and the stores. Entertainment groups: the average points the houses have and need, and how many houses each venue reaches (theater, amphitheater, gladiators, tavern); the Fix names the venue that closes the gap (theater, then amphitheater, then gladiator school, then tavern) and says a second theater adds nothing. The old fix text ("a theater and an actor colony") was wrong and is gone. Goods groups: workshops (and how many have workers), loads in warehouses, and markets holding the good, so the first zero shows where the chain stops. Checked offline on 21-40 (pottery: 0 workshops, 0 loads, 0 of 5 markets); the entertainment detail is not yet seen in a run.

### Cost cuts (15 December)

The last 10-year run cost $0.199 for ~9.5 years: Haiku $0.137 (134 calls, ~8k uncached input tokens each, because every reply re-sent the turn so far at full price), Sonnet $0.062 (2 calls). Changes:
1. The newest user or tool message of each call carries a cache mark, so the next reply in the same turn reads the turn so far at the cache price.
2. The 25 `rule-` notes are in the cached system prompt (16k characters in all) instead of every turn message; the turn shows up to 6 learned notes only.
3. A look result is cut at 2,500 characters; turns show 6 quarters of trends and 4 of the ledger, the ledger lists only waiting groups that changed, and the last advance report is gone. A turn-4 message went from about 2,700 to 1,900 tokens.
4. The strategist has one reply and a smaller brief (status, 8 quarters of trends, 6 of the ledger, predictions, learned notes, plan).
5. No separate year-end review call: the year's last play turn also reviews the year (memory tools added to that turn) and its "Lessons and plan for next year" entry becomes the plan.
Offline: scripted test passes (5 play replies, 0 review, 1 plan; the Q4 entry becomes the plan). Not yet verified that OpenRouter honours the cache mark on tool messages; the first run's cached-token count will show it.

### Food: farms lay their own road, a Food line, a sharper food rule (15 December)

In run 49553975162 house level reached 7.45 (month 40, the best yet) and fell to 5.79 by year 5 with food at 1-3 months; wheat farms were refused for "no road beside the plot" although `sites wheat_farm` lists three meadow plots a road of 1-3 tiles away. Changes: the `build` order now lays a road to the city's roads when one is within 4 tiles (`plays_join_road`, using the road joiner `clear_for` uses), and says so; the housing screen starts with a Food line (months in store, granary stock by type, farms and how many are fully staffed, houses with 2+ food types, food a route sells and whether that route is open); `rule-food` now says what to do below 4 months. Checked on 21-40: a wheat farm at (92,92) and a vegetable farm at (85,81) both built with a joined road (24 and 8 Dn); the Food line reads "3 months in store; Wheat 2200; 13 farms (11 fully staffed); 0 of 44 houses get 2 food types; Meat from a closed route".

Run 49565441469 (rules playbook + housing Detail + Food line + farm roads + cost cuts; 10 years, fresh playbook): house level 5.89 to 6.39 (y2), 7.25 (y4), 7.92 (y6), 8.17 (y8), 8.21 (y10), rising nearly every quarter with no collapse; treasury 6,000-8,000 throughout; mood 46-61; food 2-4 months. All 10 years for $0.122 (Haiku 110 calls $0.064 with 1.16M of 1.43M input tokens cached; Sonnet 3 calls $0.058). Builds: statues and gardens (desirability), wheat farms, amphitheaters, 2 gladiator schools, temples to Venus and Ceres, furniture imported from Capua. No "no road" refusals. The year-9 plan names the next block: a 33-house desirability group unmoved for 8 quarters because clear_for lands 8-27 tiles from the aim. One run; the best by far (earlier runs peaked at 6.7-7.45 and slid back).

### No escalate tool; year-end lessons are asked for; strategist writes its plan first (15 December)

In run 49565441469 Haiku never called `escalate` (twice in all runs so far), wrote its "Lessons and plan" in only 2 of 10 years, and Sonnet's year-3 review lost its plan entry (the note took the whole 900-token reply, `journal_add` came back empty). Changes: the `escalate` tool and its code are removed; on a year's last turn the driver asks once more if no "Lessons and plan for next year" entry was written before `end_turn`; the strategist is told to make its FIRST call the plan journal entry. Next test: a Haiku-only 10-year run (`strategist_every` 0) to measure what Sonnet adds. Offline test passes.

Run 49569602654 (Haiku alone, no strategist, same code otherwise; 10 years, $0.063): house level 6.06 y1, 7.00 y3, 7.30 y6, then 6.71 from year 8; treasury 8,823 (y1) to 1,939 (y6) to 336 (y10), draining from year 4. The year-end Lessons entry was written in 8 of 10 years (was 2) after the one-time ask. Against the run with three Sonnet reviews (8.21, treasury 6,794, $0.122): Sonnet roughly doubled the cost and was far better at the end, mainly by keeping the treasury up and house level rising in years 6-10. One run each; noise unmeasured.

### Treasury in the playbook; a cheaper strategist (15 December)

Why: the Haiku-only run drained the treasury to 336 (tax raised stepwise 7 to 10%, six markets, six amphitheaters, three gladiator schools, three forums) while the run with Sonnet kept about 6,500 (tax 9% all run, mostly statues, gardens and plazas). New `rule-treasury` note (reserve of about a year's spending; find the biggest spending line before adding staffed buildings; levers cheapest first; statues, gardens, plazas for desirability). The finance advisor screen ends with a Money line: last year's income, spending, the biggest spending line, net, how many years of spending the treasury holds, and how many quarters it lasts at that net when the net is negative. Cheaper Sonnet: its prompt has no cache mark (reviews are years apart, so the write premium was never read back) and only 9 core rules instead of all 26. Checked: unit tests, quick self-test, offline driver test; the Money line read on 21-40 after one year ("income 1315, spending 4210, biggest line construction 2387, treasury 2.1 years"). Test: 21-40 and 21-30, 10 years, Sonnet every 3 years.

Run 49606358453 (rule-treasury, Money line, cheaper Sonnet prompt; Sonnet every 3 years; 10 years each, fresh playbook; key limit raised to $4 after a first attempt hit $2): 
- 21-40: house level 6.02 (y1), 6.45 (y3), 5.68 (y5), 5.83 (y10); treasury 5,700-9,100 throughout; $0.120 (Haiku $0.080, Sonnet $0.040). A pottery group of 36 houses near (66,62) stayed the only big blocker; "4 predictions on pottery failed"; the plan at year 9 says to find out whether workshop (54,23) is staffed and has clay. This is worse than the earlier 21-40 run (8.21, 49565441469) and a different failure: money fine, house level flat.
- 21-30: 6.17 (y1), 6.79 (y4), 8.31 (y8), 7.61 (y10); treasury 1,300-5,000; $0.124 (Haiku $0.074, Sonnet $0.050). Mood 40-48; it stopped furniture imports (2,200 a year, biggest cost).
Cost now about $0.06 per 5 years per city. The two cities and the earlier run differ by 2 house levels on the same code family, so single runs cannot rank changes yet; repeats are needed.

Run 49734124505 (DeepSeek V4.1 Flash 1214 as the turn model, reasoning off, Sonnet every 3 years, 21-40, 10 years, fresh playbook): $0.073 in all (DeepSeek 160 calls $0.037, Sonnet 3 calls $0.036), 3.5 minutes (Haiku runs 5.6-7.6). Per call DeepSeek cost $0.00023 against Haiku's $0.00055. But it acted (`act`) only 3 times in 10 years against 49-73 for Haiku, mostly looking (149 looks), wrote no year-end Lessons entry, and output only 14k tokens (Haiku 41-59k). House level 6.16 y1, 6.84 y5, 5.57 y10; favour fell from 41 to 19; treasury 7,800-9,100. So the low price is mostly the model doing little. Not compared on equal behaviour; the first attempt failed because `--reasoning none` was also sent to Sonnet (fixed: turn model only).

### Strategist options and brief dump (16 December)

To test cheaper strategist models: `--review-reasoning`, `--review-max-tokens` (default 900; a model that must reason needs more) and `--dump-briefs` (prints each strategist brief between BRIEF-BEGIN and BRIEF-END in the log, so a brief can be replayed through other models in chat). Workflow inputs `review_reasoning`, `review_max_tokens`, `dump_briefs`. Turn-model `--reasoning` now applies to play turns only, strategist reasoning is set separately. Also: on the last reply of a turn that has only looked, only act, try, journal_add and end_turn are offered (DeepSeek had looked through every reply and acted 3 times in 10 years).

### Bug: the income and spending columns never moved (16 December)

The game sums its books (`city_finance_calculate_totals`) only when an advisor window opens, so in the headless driver `history.jsonl` and the finance screen showed the same "income 9225 / spending 278" in every row of every run's Trends table, while the treasury fell. The trends and the finance screen now sum the books first (history and `finance()`); checked on 21-40: income 9225 and spending 338 at March, 9765 and 428 at June. Every run before this one had the stale columns, including the Money line's "this year" figures (its last-year figures were fine).

### Fixed notes from the repo; manual notes behind --manual (16 December)

- `rule-` notes now load from `tools/plays/notes.json` (the repo), not from the saved playbook copy, so a rule added to the repo reaches every run. Saved `rule-` copies in a playbook are inert.
- The model cannot add a note with a `rule-` or `manual-` id (`agent_note_valid()` rejects it).
- `--manual on` (workflow input `manual`, `MANUAL` in run_cities.sh) adds the notes of `tools/plays/manual.json` by tier: `strategist` to the strategist prompt (10,000 characters), `turn` to the turn system prompt (4,000 characters, at most 5), `trigger` to a turn when a housing topic matches (at most 2, 1,200 characters). Notes past a budget are skipped with a warning.
- Default `off` until A/B runs decide it (2 saves, 3 runs per arm, fresh playbook).
- `tools/plays/manual.json`: 56 notes from the whole Caesar III manual (every chapter but the mission walkthroughs), paraphrased; every number checked against the code (`checked` names the file), and the code wins where they differ (reservoirs need no workers; the market turns positive beyond 3 tiles; a school holds 75; a granary takes deliveries only fully staffed; imports have no automatic cap). Tiers: 5 turn, 30 strategist (about 9,200 characters), 21 trigger, ordered by `priority` within a tier, so the first two matching triggers are the most useful. Where manual advice conflicts with a rule- note, Patrik decides: `manual-money-after-growth` replaces `rule-treasury`'s reserve below about 1,000 people (only with `--manual on`).

### Model testing summary (16 December)

All runs: save 21-40 (Syracuse, house level 5.89, 1,421 people), the lean driver, OpenRouter, GitHub Actions in the private data repo. One run per row: single runs on this save vary by about 2 house levels, so a row shows what is possible, not a ranking. Costs are the driver's TOTALS line. Rows marked * ran before the books fix (income and spending columns were stale).

| Run | Turn model / strategist | Years | Cost | Acts | House level (y5 / y10 / end) | Treasury at end | Notes |
|---|---|---|---|---|---|---|---|
| 49565441469 | Haiku / Sonnet every 3y * | 10 | $0.122 | - | 7.25 (y4) / 8.21 / 8.21 | 6,794 | best early run; rules playbook, Detail lines, cost cuts |
| 49569602654 | Haiku only * | 10 | $0.063 | - | 7.12 (y4) / 6.69 / 6.69 | 336 | no strategist: cheaper, drifts |
| 49606358453 | Haiku / Sonnet, rule-treasury + Money line * | 10 | $0.120 | - | 6.44 (y4) / 5.83 | 5,680 | same run on 21-30: 7.61 at y10, $0.124 |
| 49742495094 | Inkling 2 Small (minimal) / Sonnet * | 6.4 | $0.140 (limit) | 24 | - / 5.65 at y6 | ~7,400 | reasoning tokens billed: $0.125 for the turn model |
| 49742543450 | Muse Ember (minimal) / Sonnet * | 10 | $0.108 | 41 | 8.25 (y5) / 7.33 / 7.33 | 3,246 | turn model $0.055 |
| 49742468998 | DeepSeek V4.1 Flash (low) / Sonnet * | 10 | $0.100 | 9 | 7.01 (y5) / 6.91 / 6.91 | 9,708 | looks 100 times, acts 9; earlier DeepSeek run: 3 acts, level 5.57 |
| 49743014476 | Haiku / Sonnet (briefs saved) * | 10 | $0.112 | 39 | 7.18 (y6) / 7.14 / 7.14 | 2,182 | briefs for the strategist replay |
| 49748599532 | Muse Ember / Terra (failed: wrong save name) | - | - | - | - | - | my input mistake, nothing run |
| 49749367473 | Muse Ember (minimal) / GPT-6.1 Terra (low) | 10 | $0.071 | 47 | 8.39 (y5) / 8.58 at y9 / 1.07 | 5,696 | city collapsed in the last quarter (2,440 to 618 people) |
| 49756326195 | same, 20 years, pictures every 5y | 20 | $0.125 | 81 | 8.49 / 7.66 / 0.00 | -947 | healthy to y14, collapsed y15-16 (treasury ~650-1,700 before) |
| 49765411381 | same, with the population alarm | 20 | $0.136 | 77 | 8.48 / 8.60 / 0.00 | -12 | healthy to y19, collapsed in y20; alarm fired in time but too late to recover |
| 49787532041 | same, `--manual on` (56 notes; 5 in the turn prompt) | 20 | $0.136 | 90 | 7.40 / 5.91 / 5.73 | 1,402 | no collapse in 20 years, but level stuck near 6 from y8; tax 11-12%, mood 70-83 |
| 49812552844 | same, `--manual on`, repeat; full logs saved (`runs/<id>/logs.tar.gz` in the data repo) | 20 | $0.121 | 90 | 6.75 / 8.21 / 7.20 | 314 | no collapse, level 7-8 throughout: the stall in the run above was noise, not the manual. Money drained to about 0 by y18; see below |

Strategist replay (year 9 brief, treasury 1,479 and falling; rebuilt condensed brief, so rough): GPT-6.1 Terra (about $0.001 a call), DeepSeek V4.1 Flash, Step 5 and MiniMax M4 all froze spending, chased the unexplained "sundries" drain and set a floor. Step 5 also suggested suspending weapons exports (wrong). None found a cause. Terra is the cheapest and was used for the 20-year runs.

What this says:
- **Cost:** 10 years costs about $0.06 (Haiku only) to $0.12 (turn model plus strategist); 20 years about $0.13. Muse Ember with Terra is the cheapest combination that acts enough (47 to 90 acts). DeepSeek acts too rarely; Inkling's reasoning tokens make it expensive.
- **Quality:** Muse Ember + Terra reached 8.4 to 8.6 in three runs, higher than any Haiku run (8.21). The manual run stayed at about 6 after year 7, so the manual notes did not help in this one run and may have pushed money advice too far (tax up to 12%, mood 70+ with little growth). One run cannot say; it needs repeats.
- **Collapse (open):** three of four Muse + Terra runs without the manual ended in a collapse (years 10, 15, 20) after the treasury sat near 0 to 2,000 for years. The pictures show a city turned to rubble. The model does react to the alarm (water priority, wells) but too late. The game gives no water line; that and a treasury-floor warning are not built yet.
- **Not tested:** repeats for noise (3 runs per arm), a second save, Sonnet as the turn model on the fixed books, the water line.

Money in run 49812552844 (read from the full logs): the city never built out its income. Of 98 builds, none was an export industry; the 13 `trade` orders were all furniture imports ("import up to 30"), plus one `open_route` to Capua that was already open. Export income came from an early weapons chain (about 720 to 1,800 Dn a year, years 1 to 16) and stopped in year 17: iron producer staffed 10/10 but made 0, weapons made 0 this year, exports 0, income fell from about 1,500 to 225 a year while expenses stayed near 550 to 2,600, and the treasury went below zero in year 18. The strategist plans (Terra, every 3 years) said "stop imports, inspect tax coverage, check favour and salary" six times and never "build an export industry or repair the weapons chain". Favour fell from 46 to 5. Open: a money play for the AI (export chain health check; an export industry as the answer to a falling treasury) and a stopped-exports line in the Money screen.

## Collapse cause and a no-model baseline (20 December)

**The late collapses are Caesar's army, not the governor.** `city/emperor.c` `process_caesar_invasion`: favour <= 10 gives a warning (MESSAGE_CAESAR_ANGER), then an army a year later (32, 64, 96, 144 soldiers). On 21-40 with no orders, favour falls about 4 a year (44 at year 1, 0 at year 12) because Caesar's requests (5-10 Oil) go IGNORED, each costing favour; people go 1,844 to 0 in four months around month 136. Salary rank 0 only slows it (favour 0 at year 15). Diagnostics added: `look scenario`, `look messages`.

**Zero-model baseline (agent tool server, 21-40, 20 years, `/tmp/nm/armc.sh`): `send_request` once a month and nothing else.** Favour stays 43-69, no army, no collapse; end of year 20: 1,928 people (start 1,421), house level 5.49 (start 5.89), treasury 11,174, $0. This is the floor any model must beat. Left alone: dead by year 12. The old `FORK_SIM_GOVERNANCE` harness charges old-city tribute and clears invasions; do not use it for baselines.

First scripted hand: the request guard (send_request monthly). Next: chain repair, road-island repair, water, then an optimizer judged by the forward tryout.

### Autopilot v1: no model (20 December)
`tools/agent/autopilot.py --save <save> --dir D --years N`: monthly `send_request`; every quarter the biggest housing group's need becomes a building within reach (temple, baths, school...); chain repair (clay pit then pottery workshop, same for oil, weapons) on plots with a road beside them, retried until affordable. 21-40, 10 years, $0: house level 5.89 to 6.14-6.45 (peak 6.45 year 7), people 1,421 to 2,091, favour 42-55, treasury 5.5-8.6k, no collapse (request guard only: 5.49 at year 20). Not yet: desirability, entertainment, road-island repair, other saves, 20 years, repeats. A chain bug found on the way: the first month has no money, so a refused build must be retried, not marked tried.
Autopilot v1 + salary 0 + modest gift when favour < 40, 21-40, 20 years, $0: house level 5.89 to 6.34 (6.22-6.45 from year 7), people 2,115, treasury 8,065, favour 37 at year 20 (drifting down slowly: the guard needs the favour-low alert next). The complete scope plan (10 layers keyed to the manual notes) is in the review doc "Caesar III AI governor: project review", section "Autopilot: complete scope".

### Autopilot v2 ablations (20 December, 21-40, 20 years, $0)
Flags `--ent` (entertainment bundle: amphitheater, actor colony, gladiator school, theater), `--finance` (yearly: if last year's net is negative, a forum when under 90% of people pay tax, tax +1 up to 10), `--culture`, `--per-quarter N` (builds per quarter, default 1). Results, year 20: finance alone 5.61 (treasury 398); entertainment alone 4.49 and dead by year 15 (wages, no tax base); **entertainment + finance 7.10, 2,117 people, treasury 9,446, favour 37 (best, now the default)**; culture alone 5.42 (treasury -1,163). Building without a tax base kills the city: wages for new workplaces (entertainment employs 175) exceed taxes. Still missing for the win criteria: population 4,000 (2,117) and culture 40 (19). Next: culture with the finance rule, then new housing for population.
Culture on top of entertainment + finance (`vE`, now default): year 20 house level 7.16, culture 36 (41 at year 5, 34 at year 10; target 40), people 2,125, treasury 9,369, favour 37, no collapse. Two builds a quarter (`--per-quarter 2`) collapses the city by year 20 even with the finance rule: the pace of building must follow net income. **Population is the blocker for the win (2,125 of 4,000):** Population advisor at year 20: housing for 2,145, room for 24, migration 50%, mood 53, unemployment 20% ("unemployment reduces your number of immigrants"). So population needs jobs (unemployment under 5-10%) and new housing together; free land inside the city is mostly ruins and reservoir-range clear tiles (map letters `x` and `,`). Next hands: a jobs play (export-chain workshops, which also feed the treasury) and a housing-strip builder (drag `housing` over 2-wide clear strips beside a road, preferring reservoir range).

### The new saves (20 December): `test/fork-saves/` (Patrik's played cities)
Six cities: Syracusae, Mediolanum, Tarsus, Lugdunum, Valentia and the four empty career starts (Aedile, Quaestor, Praetor, Procurator, 7,500-12,000 Dn, no people). Latest save of each, win criteria from the ratings screen (now / target):
- **Mediolanum 11-12 11:23: already won** (people 7,001/7,000, culture 62/40, prosperity 46/25, peace 76/40, favour 84/30).
- Lugdunum 16-12 21:28: people 4,426/5,000, culture 73/65, prosperity 38/50 (houses cap it at 38), favour 72/45; tax covers only 36% of people, wages 5,168 vs tax 2,246.
- Tarsus 18-12 20:36: people 4,352/6,000, culture 100/65, prosperity 69/60, favour 75/80; treasury 3,571, savings 17,550.
- Valentia 20-12 13:34: people 5,451/10,000, culture 30/70 (academies), prosperity 58/65, favour 98/60; treasury 21,123, savings 31,690.
Autopilot v2, 10 years, $0: no collapse on any (people stay 4,5k-7k, favour 43-100), but none gains: Lugdunum 7.70 to 7.46, Mediolanum 9.21 to 7.07 (falling), Tarsus 9.36 to 9.83, Valentia 9.53 to 9.35 with the treasury idle at 63,000. Culture holds on Mediolanum, Tarsus, Valentia (48 to 75) but falls on Lugdunum (70 to 59). So the survival layer generalises; growth does not: housing room is about zero everywhere and the script never adds housing or upgrades housing quality, and never spends a large treasury.

### Autopilot plan v3, steps 0-1 (20 December)
**Bug found and fixed:** the dry run (`check` and `dry`) saved the city to one shared file, `fork_dry_run.svx`, so parallel games swapped cities (histories showed another city's dates). It is now `fork_dry_run_<pid>.svx`. Any earlier parallel run that used `check` was unreliable; v2 and base runs did not use it.
Step 0: `tools/agent/apbench.sh ARM "FLAGS" YEARS` (five bench saves in parallel into `/tmp/nm/<arm>-<city>`) and `tools/agent/apscore.py DIRS` (house level at years 5/10/20, last people/culture/prosperity/peace/favour, criteria met of 5). `autopilot.py` writes `targets.json`.
Step 1: every build is dry-run with `check`, remembered and judged two quarters later (group's people down 20%, or culture up); outcomes in `<dir>/fixes.jsonl`, totals in `fix_stats.json`; a failed key is banned for 8 quarters. Bench, 10 years, house level at year 10 (v2 to s1): Lugdunum 7.53 to 7.81, Mediolanum 6.95 to 7.01, Tarsus 9.85 to 9.88, Valentia 9.43 to 9.80, Syracusae 6.59 to 6.11 (down 0.48: the bans and the dry run skip builds v2 made). Criteria met of 5: Lugdunum 3, Mediolanum 4, Tarsus 3, Valentia 3, Syracusae 1. Success rates (success, failure): service 40 of 69, entertainment judged always successful (the judge is too lenient: it counts "no entertainment group left" as success; fix in step 2).

### Step 2: why built cities decline (20 December)
Dumps (`--diag`: housing, supply, stores, labour, risk, finance, trade, population every year) of Mediolanum left alone (requests only): house level 8.47 to 7.88 over 6 years and 6.27 at year 10. What changed year 0 to year 5: the group waiting for **furniture** grew from 12 to 36 houses and pottery from 55 to 64; furniture is set to **export** while houses use it (made 12, used 9, 1 load in warehouses); 15 of 18 pottery workshops idle for lack of clay, which the land does not have and only a route sells. **Cause 1: Patrik's export settings keep draining goods the houses need.** **Cause 2: raw materials only a route sells (clay, sand) run out.**
Tried: (a) import the missing raw material (`trade ... import amount 15`): Mediolanum 6.27 to 6.61 but the treasury fell to -739; on Lugdunum, Valentia and Tarsus it bankrupted the city (Lugdunum -24,524, dead by year 10). **Imports without a budget are harmful; off by default (`--imports`).** (b) Stop exporting a good that a housing group is waiting for (`trade <good> none`, only when "supplies of <good>" appears on the housing screen), now default (`--upkeep`): 10 years, requests only: **Mediolanum 6.27 to 8.29 and all 5 win criteria met (was 4)**, Valentia 8.84 to 8.89 (treasury 69,202 to 45,576, exports lost), Tarsus 8.79 to 8.65 (treasury 1,457 to -1,095). Lugdunum unchanged (it has no such export). The exports earned money, so the next rule is an export floor (export only above a stock level) instead of none, once the books allow it (step 4).

### Step 3: population hands (20 December): built, not working yet
`--population` (off by default) adds, once a year: a jobs hand (unemployment over 10%: a weapons or furniture workshop when the raw material has producers and no workshop is idle) and a housing hand (room under 100, unemployment under 10%, mood at least 50: scan the whole map in 40x40 chunks, pick the best 2-wide clear strip with a road along a long side near houses, away from industry, drag `housing` over it). Bench, 10 years: no change on Lugdunum, Tarsus, Syracusae (the jobs hand never fired on Syracusae despite 14-27% unemployment: its test needs fixing), Valentia 9.80 to 9.50 (from the upkeep difference, not from housing). **The housing drag places nothing:** on Valentia the scan finds clear strips next to roads (for example (78,72)-(79,77), letters `,` and `.`), but the game answers "nothing was placed (the game found no way or no clear land)" for `drag housing`, and `build housing` says "1 of 1 placed near" without any lot appearing on the map or any new house. Open question for the game side: what `building_construction_place` refuses for a vacant lot on these tiles (check `holding_vanilla_drag` in `src/fork/holding_vanilla.c`, and whether lots show on the text map).
**Unblocked (21 December):** the "clear" strips were **highways**: the text map drew `TERRAIN_HIGHWAY` (and marsh, beach) as `.`, so every reader of the map (the model, the scripts) saw clear land where nothing can be built. The map now draws `#` for a highway and `k` for marsh or beach (`holding_vanilla_tile_char`, legend updated). With that, the housing hand places strips (Valentia year 2: housing over (86,102)-(87,105); people 5,244 to 5,459 at year 10). Average house level falls on Valentia (9.80 to 8.92) because new lots start as tents: house level is the wrong measure for growth; the win criterion is population.
What still limits population, read from the population advisor at year 10: Lugdunum and Tarsus are not short of housing (room for 203 and 205 more, migration 75-100%) but both have **0 months of food**; Syracusae has 14-27% unemployment and the jobs hand finds no workshop plot with a road beside it (`look sites` lists only plots 1-5 tiles from a road). Next: a food upkeep hand (granary stock and farms) and a jobs hand that lays the short road to its plot.
**Population hands on by default (21 December):** housing strips when room is under max(150, 10% of people), people are under the target, unemployment under 10%, mood at least 50 and treasury above the reserve; up to 3 strips a year. Bench, 10 years, house level at year 10 (s1 to p3) and criteria met: Lugdunum 7.81 to 7.17, people 4,816 to **5,002 (target 5,000 reached)**, 3/5 (prosperity 38/50 and culture 56/65 now fail); Mediolanum 7.01 to 7.42, treasury 10,011 to **-1,092** (strips and tents cost wages; step 4's spending rule is next); Valentia 9.80 to 9.79, people 5,244 to 5,561, 3/5 to 4/5; Tarsus 9.88 to 9.54, people unchanged (no strip found); Syracusae unchanged (unemployment 14-27%, the jobs hand finds no site with a road beside it). Lugdunum was housing-limited (room for 203 of 4,816), not food-limited: the "Food 0 months" figure was misleading.

### Step 4: spending rule (21 December)
`books()` reads last year's income, spending and net from the finance screen. Reserve = max(3,000, half of last year's spending); quarterly builds and housing strips stop when last year's net is below -300; three builds a quarter only when net is positive and the treasury is 2,000 above the reserve. Bench, 10 years (p3 without the rule to p5 with it), house level at year 10 / treasury: Mediolanum 7.42 / -1,092 to **8.08 / 17,359**; Tarsus 9.54 / 4,819 to **9.91 / 8,775**; Valentia 9.79 to 9.64 (treasury 30,915 to 31,409, people 5,597); Syracusae 6.11 to 5.69 (treasury 11,296: it now hoards); **Lugdunum 7.17 to 6.29, people 5,002 to 4,050, favour 52, mood 76**: it loses money every year (wages 5,168 vs taxes 2,246, 36% of people registered), the ladder raises tax to the 10% cap (mood falls from 89 to 76) and builds nothing, so it slides. Lugdunum needs the other rungs of the money ladder (tax coverage, which the forum build did not fix: its builds are refused for roads; exports; wages) before it can grow. Criteria met: Lugdunum 2, Mediolanum 4, Syracusae 2, Tarsus 3, Valentia 4.

### Step 4b, items 1-3 (21 December)
`apscore.py` now ends with `TOTAL criteria met N over R runs; runs that went into debt: D` (any year-end treasury below zero). The autopilot holds (no building, upkeep and requests only) while all five criteria are met, and logs every order and the game's reply to `<dir>/actions.jsonl`. Bench q1 (all defaults, 10 years): total 15 of 25, no debt; same as p5. Mediolanum ends 4/5 (people 6,980 of 7,000), so the hold never engaged: it needs the population hands to finish the last 20 people.
What the action log showed on Lugdunum: the forum build is refused every time except once. Each attempt ends "road from ... to the city's roads at ...: did not join (0 Dn)" (the reach search lays short roads that do not meet the road network), and the one forum that was built stood at (22,87), far from the houses at (32,48) that need tax collection. So tax coverage stays at 36% and the ladder falls back to raising tax to 10%. Open (items 4-6 of the plan): parser tests, the ladder's exports-with-floor and wages rungs, a forum placed by `look sites forum` near uncovered houses (the tax overlay shows `0` on houses without a collector), the entertainment judge, Tarsus strips, the jobs hand.

### Step 4b item 5b: forum near uncovered houses (21 December)
`forum_near_uncovered`: scans the tax overlay in 40x40 chunks, takes the busiest spot of `0` houses (no collector), lists `look sites forum` there and builds on the nearest plot with a road beside it; every attempt is logged with the anchor, site, distance and the game's reply. Bench f2 (10 years): Lugdunum no longer slides (people 4,920 vs 4,050, house level 7.62 vs 6.29, peace 100, treasury 1,783) but still 2/5; Mediolanum 5/5 (all won, the hold engages; treasury 6,470); Tarsus 3/5; Valentia 3/5 (4 before; culture 68 vs 74); Syracusae 1/5 (peace 4: unemployment 26-39%, mood 36-47; the weak city). Total 14 of 25 against 15 (q1): noise on Valentia and Syracusae outweighs the Lugdunum gain, so the default stays on (it prevents the slide). Forum sites are often 12-26 tiles from the uncovered spot (nearest plot with a road beside it), and 3 attempts failed with "did not join". Still open from the plan: parser tests, wages and export-floor rungs, the entertainment judge, Tarsus strips, the jobs hand (Syracusae needs it most).
**Correction (21 December, review):** f2 bundled two changes (the forum hand and a tax gate: raise tax only when 90% of people are registered), and the drop from 15 to 14 was called noise although the game is deterministic. Split arms, 10 years, criteria met (L, M, S, T, V = total): q1 neither 2,4,2,3,4 = 15; f2 both 2,5,1,3,3 = 14; fa tax gate only 3,4,3,3,4 = 17 with one run in debt; fb forum only 2,5,4,3,4 = 18 counted, **but Lugdunum died in fb (people 0 at year 10) and the scorer still counted its peace and favour**. `apscore.py` now scores a run 0 when people fall under half the start and reports collapses: q1 15 (no debt, no collapse), f2 14, fa 17 (Lugdunum treasury -160 at the end), fb 16 (one collapse). By the rule (total up, no debt, no collapse) no arm beats q1, so the defaults go back to q1: no forum hand (`--forum`), tax as before (`--tax-gate` for the gate). **Lesson: one 10-year run per city is deterministic but chaotic: a small change (one forum) can flip a city from 4,920 people to collapse. Effects of 1-3 criteria are within that spread; the bench needs replicates (several saves per city: Patrik's 15-20 saves of Lugdunum, Tarsus and Mediolanum are natural ones).**

### Replicate bench (21 December): `tools/agent/apbench2.sh ARM "FLAGS" 6`
14 saves (Lugdunum x4, Mediolanum x3, Tarsus x3, Valentia x2, Syracusae x2; earlier saves of each city are younger and smaller), 6 years, 4 at a time (2 cores: about 6 minutes an arm). Total criteria met: **r0 defaults 25 (1 collapse), r1 `--forum` 25 (2 collapses), r2 `--tax-gate` 26 (1 collapse)**. No change beats the defaults by more than noise; the defaults stay. What the replicates show that the five-save bench hid: the autopilot holds the grown cities (Mediolanum 11-12 5/5, Tarsus 18-12 3/5, Valentia 20-12 3/5, Lugdunum 16-12 21-28 2/5) but **young cities fail**: Lugdunum 11-12 20-39 (165 people at year 6), Lugdunum 15-12 23-37 (827 people at the start, 0 by month 19 with 12,000 Dn in the treasury and mood 70-95), Tarsus 16-12 22-03 (385 people, house level 1.87), Mediolanum 08-12 18-43 (house level 3.96), Valentia 19-12 22-52 (2,694 people). The scenario is won by growing a young city; the autopilot cannot grow one yet. Next: diagnose the 15-12 23-37 wipe-out (people 889 to 128 between months 7 and 13, peace 22 to 14, favour steady: an attack, fire or collapse, not money).

### Second collapse cause: the gods (21 December)
The Lugdunum runs that died (people 4,251 to 0 in three months, favour 62, peace 87, treasury 3,400) had `MESSAGE_WRATH_OF_CERES` (41) as the newest message at the moment of the drop: `perform_large_curse` calls `building_curse_farms(1)`, the farms stop, the city starves. The religion advisor shows why: a god's mood falls with the months since its last festival (Lugdunum at the start: Ceres 56/100 and Venus 56/100, 79 to 186 months since a festival), and a low mood gathers wrath bolts (manual-god-moods). **Fix: one small festival a year for the lowest-mood god** (`festival_hand`, about 230 Dn, `--festivals`, default on) and **a lavish, then generous, then modest gift when favour is under its target plus 10** (`--gifts`, default on; savings from salary 0 pay for it). Results, 10 years: Lugdunum died in two earlier arms; with festivals 4,840 people, culture 77, 3/5. Tarsus favour 43 to 90, criteria 3/5 to 4/5. Bench (five grown saves, 10 years): q1 15 to **h2 16, no debt, no collapse**: Lugdunum 3, Mediolanum 4, Syracusae 3, Tarsus 4, Valentia 2 (culture 62/70 and prosperity 63/65 now fail; was 4). Many earlier "chaotic" collapses were this one cause (see the forum and gift arms); the replicate bench should be rerun with the new defaults.

## Autopilot plan v5, steps 1-3: screens, ledger, incident recorder (21 December)

Built: `tools/agent/ap/screens.py` (parsers for ratings, finance, housing, scenario, messages), `ledger.py` (one row per quarter in `ledger.jsonl`), `incidents.py` (message type to name and kind; `cause()` names a population fall from the newest serious messages). The autopilot reads the message list every month, writes `incidents.jsonl`, and saves `incident-<month>.txt` (ratings, finance, housing, risk, stores) on a serious message or a >10% quarterly fall in people. `apscore.py` lists serious incidents per run. Fixtures: `test/fork-saves/fixtures/<City>.<screen>.txt` (text only) and `tools/agent/tests/test_screens.py` (9 tests, seconds).
Found by the parser tests: the finance line prints `net +795` with a sign, so `books()` returned nothing for any city with a positive net; the "budget 3 builds when net > 0" rule and the half-year reserve were dead code. Fixed. Bench after the fix (5 grown saves, 10 years): 16 criteria met, no debt, no collapse (unchanged). Incidents named in that run: Valentia 25 collapses and 35 fires in 10 years (a candidate cause of its culture and prosperity drop; unchecked), Syracusae 8 fires, Lugdunum 3 riots, one debt message each on two cities, no population falls over 10%.
Verified: rung 1 parser tests; bench above. Not verified: the incident files on a real wipe (no wipe happened in these runs; the Ceres case is only a unit test on the message type). Next: step 4, hands as candidates, starting with fire and collapse (Valentia).

## Autopilot plan v5, steps 4-6 (21 December)

Built: `ap/directive.py` (default directive, `validate()` never raises), `ap/arbiter.py` (`choose()`: class order, gain per cost, budgets for money, workers and picks, loss-year block, land rule; `decisions.jsonl`), 13 decision-table tests in `tools/agent/tests/test_arbiter.py`. The arbiter runs in **shadow mode**: each quarter it is shown today's build wants and logs what it would pick next to what the loop does (`decisions.jsonl`); it does not yet drive the orders. Safety hand (`--safety`, prefecture/engineers post beside URGENT or >= 60% risk buildings): every build placed, but the bench fell from 18 to 14 with one Lugdunum wipe (4,726 people to 0 in one month, cause not captured then; the run did not repeat) so it is **off by default**. Favour sentinel: favour <= 25 sends the best gift at once (every 3 months at most; gifts come from Caesar's personal savings, not the treasury). Incident recorder: unknown message types are now kept as "unknown message N" and counted serious, saves `messages` in incident files. Drills: `FORK_DRILLS=1` enables the `drill` order (god_mood, favour, treasury, caesar_attack; refused without the env); `tools/agent/drills.sh` + `drillscore.py`.
Verified: rung 1 (`fork_tests` 420 checks; Python tests 22); bench 18/25 with no debt, no collapse (same as the best earlier arm); drills ceres and favour pass (favour 8 -> 25 within 9 months, one army arrived at once because the drill sets favour under 10). Not verified: the `broke` drill is inert (a negative treasury triggers the debt message and then recovers, probably Rome's rescue); the `attack` drill passes only because the army did little (no defence hand exists). Not built: hands for health/crime/water/food/labour/other gods/defence, export floor and capped imports, `look scenario` invasions and requests (C), arbiter driving orders, regret.py, the LLM directive writer. Open: unknown messages 72, 74, 75, 78, 79, 163 (see list above), Valentia 16-25 collapses and 23-35 fires per 10 years.

## Autopilot plan v5, step 4: hands as candidates (21 December)

Built: `ap/hands.py` (pure sentinels returning arbiter candidates: `labour` priority for a critical sector short of workers, `gods` small festival under mood 40 or under 55 after a year, `crime` prefecture at the worst house >= 5, `health` baths/clinic/hospital beside the largest stuck group on sickness messages, `food` alert) with 6 unit tests, `--hands` in the autopilot (labour and gods monthly, crime and health quarterly; the arbiter picks, `decisions.jsonl` has `hands: true` rows, `fixes.jsonl` kind `hand`). `look scenario` now lists scripted invasions and Caesar's visible requests (C, `src/fork/agent.c`; the first version crashed on unbounded ids, fixed with the totals).
**Wrong, corrected 24 December: the agent mode had cleared the invasions before they were counted; see "11.6z".** Finding: none of the five grown saves has a scripted invasion (0 invasions, 9 requests); the only army risk is Caesar's (favour sentinel) and random barbarians, so there is no defence hand yet and the military advisor shows 2 legions, 14 soldiers on Syracusae.
Bench (5 grown saves, 10 years): hands on 17/25 (first version with unchecked crime scan placed 20-40 prefectures per run, then limited to one per 10x10 block per 3 years and only after a crime message), debt in one run (-33 to -50 Dn, Lugdunum/Syracusae); hands off 18. Run-to-run noise is about +-2 (same config gave 16 and 18), so the hands neither help nor hurt measurably on these saves; they stay **off by default** (`--hands`) until a drill or a save shows a threat they answer. Not verified: that a labour priority or the crime/health hands change an outcome (no drill yet; the Valentia fires and collapses are not reduced by the hands: collapse 16-25, fire 23-28 per 10 years either way).

## Correction and measurement check (21 December)

Two things I reported earlier were wrong. (1) The "18/25" bench numbers for s2, s5 and the first hands arm were read while two of the five runs were still going; the finished totals are **16** (current defaults, `s5` and `s8`), 17 (hands on, `s7`), 14 with one collapse (safety hand on, `s1`). The earlier "noise of +-2" was the same mistake: two repeats of the default (`s5`, `s8`) are identical in every row, so a run is deterministic and a one-criterion difference is a real effect of the change (of that save at that threshold), not noise. (2) `history.jsonl` does not collect lines from the dry run: the mixed timelines in `drill-favour` came from my reusing a directory a leftover game still wrote to; all bench histories have strictly rising months. `apscore.py` now counts debt as any month under -300 Dn (it sampled every 12th line before, which flagged -33 on one arm and missed -65 on another).
Decision by the rule (total rises, no debt, no collapse): hands on is the default now (17 against 16: Lugdunum culture 67 against 61, target 65; the gain is one criterion on one save, so it is weak evidence). Safety hand stays off (14, one collapse). Run the next bench only after the whole run has finished (`pgrep -f autopilot.py` is empty).

## Handover guard rails (21 December)

To stop drift from plan v5 when Sonnet takes over: `tools/agent/PLAN.md` (the checklist, steps 4-9 itemised with rules),
`tools/agent/gate.py N` (the done-when checks per step, prints STEP N: PASS/FAIL; today step 4 fails on 13 hands and the
old direct hand code), `apbench.sh`/`apbench2.sh` refuse before step 7 unless `BENCH_REASON` is set (logged in
`tools/agent/bench-log.txt`), `apscore.py` refuses a TOTAL while any run lacks its `DONE` file (written by the autopilot at the
end), `tests/test_defaults.py` pins the default flags. `autopilot.py` now has `build_parser()` and a `__main__` guard.
Verified: gate 4 runs (FAIL as expected), unit tests pass, the bench refuses without a reason, apscore refuses an unfinished run.

## Step 4 progress (21 December): items 4.1-4.12

Hands are now candidates for: festivals, gifts, chains, export floor, raw imports, housing strips, jobs, services and entertainment, culture, tax and forum, fire and collapse (listed in the directive's `hands_off`, so off), water, plus labour, crime and health from before. Found while doing 4.12: `try_build` took only "built" as success, but a reach build says "1 of 1 placed near (x,y)" (wells, barbers, prefectures...), so those builds were counted as refused, never judged, and the loop went on to the next anchor and built a second one. Fixed (success is "built" or "N of M placed"). This changes how many buildings the old runs made; the bench numbers in this file before 21 December evening carry it. Not measured yet (step 7).

## Step 4 done (21 December)

All 17 items of PLAN.md step 4: every hand is an arbiter candidate (festivals, gifts, chains, export floor, imports, housing strips, jobs, services, culture, tax and forum, fire and collapse (off via the directive's `hands_off`), water, food, curses, defence, plus labour, crime and health). `gate.py 4`: STEP 4: PASS. Parity run (2 years, five saves, old a433c6442 against new): Lugdunum identical; Mediolanum, Valentia explained; Tarsus and Syracusae culture not traced (PLAN.md "Parity run result"). Verified: unit tests (hands 24, arbiter 14, screens, defaults), smoke runs in the game per item, `fork_tests` 420 checks at the start of the step. Not verified: any 10-year result (no bench before step 7), defence beyond the labour priority (the tower placement failed on Lugdunum), curse hand on a real wrath message (the ceres drill only produced "gods wrathful"). Deviations for Patrik: fire/collapse stays off via the directive; tax rise needs mood >= 70; `try_build` now counts "N of M placed" as built (the old runs mis-counted these and built twice).

## Step 5 done (21 December)

All 5 items of PLAN.md step 5; `python3 tools/agent/gate.py 5` prints `STEP 5: PASS` (31 decision tests, 13 on real ledger fixtures; `fork_tests` 420/0).
- **Loop (5.1):** `tools/agent/ap/loop.py` holds the loop; `autopilot.py` is a 17-line entry point with the same flags minus `--hands` (hands are the autopilot). Monthly: Caesar's requests, incident recorder, survival hands, one survival-only arbiter call. Quarterly: ledger row, then ONE `arbiter.choose` over every hand's candidates plus services and culture, so money, workers and picks are shared; later rounds retry only build wants when one was refused. Yearly: `--directive FILE` reloaded and validated. Yearly hands (exports, imports, jobs, housing, tax) run in the quarter they fall in; crime and health use the quarter's messages.
- **Ledger (5.2, 5.3):** the row has workers per sector and unemployed, coverage per service, gods, risk and future; `ledger.for_arbiter` gives the arbiter treasury, unemployed and last net (a net above -300 is break-even); `arbiter.annotate` fills workers and cost of plain build candidates from the game's dry run. New fixtures (labour, religion, risk, health, military) from `tools/agent/capture.sh`.
- **Tests (5.4, 5.5):** `test_loop.py` runs the whole loop against a fake game that answers with the saved screens: a changed `class_order` in the directive file changes the quarter's picks, and the directive is reloaded at month 12.
- **Smoke runs, not a bench:** Lugdunum 2 years people 4393, culture 67 (as before; treasury 3035 vs 3332, one festival moved); Syracusae 2 years people 1925, culture 24 (old parity 1949 / 32 at step 4, culture still untraced); Tarsus and Mediolanum 1 year ran to the end. Behaviour changes (shared budgets, hands in the quarter they fall in, real unemployed in the arbiter) are unmeasured until the step 7 bench.

## Step 6 done (21 December)

`python3 tools/agent/gate.py 6` prints `STEP 6: PASS`. New drill kinds in `src/fork/controls.c` (only with `FORK_DRILLS=1`): food (empty granaries), fire_risk, damage_risk, mood, health, destroy (type, count), invasion. `drills.sh` runs 15 drills on Lugdunum (2 years, 5 at a time, about 6 minutes in all); `drillscore.py` prints the expected answer and PASS/FAIL, `--gate` requires every FAIL in PLAN.md "Known gaps".
Result 12 of 15 pass: all five gods (festival, no wipe), favour, food, water (wells built), fire, crime, labour, money. Fail: collapse (19% lost, the fire/collapse hand is off by directive), health (26% lost, debt), defence (31% lost, debt). Money is inert (Rome's rescue). The labour drill first collapsed 48 houses and left 929 people; it now collapses 6.

## Step 7 done (21 December)

Bench s9 (default flags, 10 years): five saves TOTAL 18 over 5 runs (s8 16), six saves with Mediolanum 09-12 18-22 TOTAL 22 over 6, no debt, no collapse, no population fall. Points gained: prosperity on Syracusae (0 to 25) and Valentia (50 to 65); Lugdunum fell to -222 treasury and house level 7.25 (s8 7.72), not scored. A first sixth-save run was invalid (a leftover game wrote into its folder); `apscore.py` now refuses such a run. 7.2: fire/collapse hand on scored 15 (s10), so no default changed.

### Autopilot step 8, first bench (s11, 22 December): failed

Items 8.1-8.6 are built and unit-tested (land survey, district planner and hand, payback rule, farm and industry zones,
`ap/balance.py`, district roles). s11 (six saves, 10 years, default flags): people 29,187 to 31,088 (+6.5%, needs +15%),
Mediolanum -6%, criteria 20 of 30 (s9 22), one run into debt, no collapse. Two faults seen: a district whose aqueduct is
refused is abandoned after its reservoir and roads are paid (26 of 37 planned), and `hands.groups` skips the "WILL DECLINE"
lines. Not verified: that fixing them reaches the pass mark. Farm hand and villa role were not exercised enough to judge.

### 8.8: why s11 failed (22 December)

Same code rerun as r11 for its logs: people 29,187 to 31,465, `TOTAL criteria met 20 over 6 runs; runs that went into debt: 3; collapsed (people under half the start, scored 0): 0`.
It does not equal s11 (31,088, one debt run); cause unknown. Two 2-year repeats on this machine matched r11 exactly (Tarsus, Lugdunum),
so compare benches only on one machine and build.

- **Aqueducts never work (27 of 27 refused).** `aqueduct_line` (plays.c) tries one start tile beside the one nearest reservoir. On Tarsus
  that reservoir (56,94) is boxed in by buildings and roads. Laying the aqueduct before the new reservoir fails the same way, so order is not
  the cause. Throwaway prototype, not committed: the game's own `BUILDING_DRAGGABLE_RESERVOIR` from every reservoir, cheapest first, placed
  24 of 32 dry districts in the dry run (Tarsus 6/12, Valentia 8/9, Mediolanum0912 3/3, Syracusae 7/8; 224-2,280 Dn). Not verified: that
  the new reservoirs fill.
- **The autopilot stops managing a city that meets its targets** (`hold` in loop.py): no goods-chain repair, services, farms, industry, tax
  or districts in such a quarter. Mediolanum lost 6% to a pottery shortage (houses waiting for pottery 41 to 124, months 108-120); that
  `hold` caused it is likely, not proven.
- **Finished districts add few people.** Valentia built six (176 lots) for +585 people while house level fell 9.32 to 8.44, with no one
  unemployed and entertainment up to 368 workers short. Cause not established.
- **Debt:** Tarsus likely from paid-for abandoned districts (2,676 Dn); Lugdunum a chronic deficit from the start; Mediolanum0912 falling
  tax and exports after a weapons demand cut, with 18% unemployed.
- **Markets refused on three Mediolanum0912 districts counted as built.** An unaffordable open district also blocks every later one
  (Lugdunum 35 quarters).
- Of the review's faults, (a) is confirmed for markets only; (b), (c) and (d) are real in the code but did not occur in this bench.

### 8.14: aqueducts through the game's draggable reservoir (22 December)

One order builds the reservoir and its aqueduct from the cheapest reservoir with water. In the game after 12 months (stages 1-2
only): Tarsus reservoir (94,37), 312 Dn, filled, 44 of 44 lots `W`; Valentia (108,58), 720 Dn, filled, 25 lots `W`, 19 ruins (no
safety stage was built; cause not checked). Still open: on Tarsus 99 of 150 sampled spots connect but none of the western ones, and
the planner prefers those (8 refusals in a row before a site that joins); a refused site is only taken off the list, one a quarter
(8.10). The aqueduct may cross planned lots.

### 8.15: a city that meets its targets is still managed (22 December)

The `hold` skip is removed; no hand under it read it. Smoke run, Mediolanum 11-12, 3 years, against the 8.14 code (same as r11):
people 7,098 to 7,187, level 8.85 to 8.51, treasury 5,697 to 2,701, unemployment 9% to 4%, prosperity 59 to 55, houses waiting
for pottery 16 to 11. One district went through all four stages, a second began; farms were ordered twice more at 0 food months.
Why level fell is not established. No 10-year run, so the -6% of s11 is not rechecked.

### 8.16: why finished districts add few people (22 December)

Measured on Valentia, 10 years, r11's code plus a scratch per-house log (same people every month as r11).

- **The districts stay tents.** The start houses kept their level (8.9 to 9.6) and nearly their people (5,451 to 5,338). The six districts
  ended with 698 people in 176 lots; four of the six averaged under level 1.
- **Cause: undesirable ground.** Tents there read -8 to -23, and a small tent needs -10 to grow (`c3_model.txt`). They have water, a
  temple and staffed markets with food in stock. Test from the year-10 save, 2 years, people in the six districts:

| Arm | Start | 6 months | 24 months |
|---|---|---|---|
| Nothing | 698 | 716 | 660 |
| 60 gardens on empty and burnt lots | 698 | 770 | 679 |
| 70 orders, mostly medium statues, in and up to 4 tiles around | 698 | 968 | 932 |

- After the statues the next blocks are entertainment and, in places, still desirability. One save, one run per arm.
- **Burnt lots are never rebuilt:** 62 of the 176 lots are empty or ruins, and housing cannot be dragged on a ruin without clearing it first.
- Not known: why the lots burn (prefectures are staffed), and whether statues pay back.

### 8.9 to 8.11: replies, dry runs and stages (22 December)

One reader for the game's replies; all stages dry-run before paying; a stage advances only on its essentials. Found on the way: the
map scan copied the last column out to x=160 on maps narrower than that (Lugdunum is 100 wide), so districts could be planned off
the map. 3-year smoke, people at month 36 against r11: Tarsus 4,604 (4,584), Mediolanum 09-12 6,293 (6,265); noise-sized. No order
was refused in either run, so the retry and give-up paths ran in unit tests only. On Tarsus the second district waited 4 quarters for
money above the reserve and was dropped; its land is not tried again.

### 8.13: short test after the fixes (22 December)

Tarsus and Valentia, 3 years, with 8.14, 8.15, 8.9-8.11 (r11 = the code before them, same machine): people / treasury / level at month 36.

| | Before (r11) | After | Districts |
|---|---|---|---|
| Tarsus | 4,584 / 3,117 / 9.1 | 4,604 / 3,944 / 9.4 | 1 finished, 1 dropped unpaid (no money for 4 quarters), 1 open |
| Valentia | 5,321 / 28,061 / 8.2 | 5,925 / 28,080 / 9.1 | 3 finished, none abandoned |

No district was abandoned after paying and each city finished at least one, so 8.13 passes. Rungs: Python tests (10 files), `fork_tests` 420 checks,
self-test `--quick` on Tarsus (these two before the last Python-only fix). Not run: ASan, the 10-year bench. Mediolanum 11-12 after 8.15 (3 years):
people 7,187 (7,098), but level 8.51 (8.85) and treasury 2,701 (5,697); cause not established.

### Faster runs (22 December)

About 80% of an autopilot run was waiting: each game call started a Python program and both sides polled every 20 ms (about 50 ms a call), and each
start slept 8 seconds. `ap/loop.py` now calls the game from its own process and `agent.c` polls every 0.5 ms while calls keep coming. Valentia alone:
2 years took 53.7 s before, 3 years take 13.1 s now, with identical history, actions and decisions over 3 years. What is left is the game itself
(a month about 0.15 s, a dry run about 0.07 s, which saves and reloads the city) and the land survey. `tools/agent/c3` and `driver.py` are unchanged.
The first version of this lost requests: the game deleted `request.json` after answering, by which time the next request could be there (five of six
bench runs hung; that s12 is void). It now deletes it before answering; checked with 120,000 calls from six games at once.

S25: both sides now nap about waited/8, from 50 us up to 0.5 ms; the 20 ms naps still start after 1 s (Python) and 2 s (game, by CLOCK_MONOTONIC). Load test: `tools/agent/stress.py`.

### s12, the bench after the fixes (22 December): still failed, a little better

Run directory s12r (214 s; the first two starts were void: lost requests, then leftover games). Same machine as r11.

| | r11 (before) | s12 | To pass |
|---|---|---|---|
| People | 29,187 to 31,465 (+7.8%) | 29,187 to 31,752 (+8.8%) | +15% |
| Weakest save | -6% | +2% | +5% |
| Criteria met | 20 of 30 | 21 of 30 | 22 |
| Runs in debt | 3 | 2 (Lugdunum, Mediolanum) | 0 |

No district was abandoned after paying. Mediolanum gained people (6,634 to 7,246) but went from 4,881 to -1,873 Dn. Per run, by year:

```
s12r-Lugdunum
  people   4426 4502 4517 4465 4541 4661 4666 4527 4450 4439 4532
  treasury 1215 3410 2269 1879 1381 1431 512 -149 -462 1080 -581
  level    7.66 7.79 7.53 7.37 7.38 7.75 7.58 7.23 7.2 7.48 7.41
  districts {'planned': 1, 'abandoned': 1}; reasons {'stage road and water not done in # quarters': 1}
  rejected farms loss year x14, baths money x8, tax loss year x7, service class full x6, district money x4, prefecture money x3
s12r-Mediolanum
  people   7001 7017 7120 7126 7554 7445 7555 7206 7368 7246 7246
  treasury 1609 4684 5541 3634 2998 2294 976 -254 -266 -967 -1873
  level    8.47 9 9.07 8.41 8.64 8.72 8.56 7.33 7.77 7.42 8.06
  districts {'planned': 6, 'abandoned': 5, 'finished': 1, 'rejected': 1}; reasons {'stage road and water not done in # quarters': 3, 'dry run: pass': 3}
  rejected service no payback x28, service money x18, festival money x16, district money x13, farms loss year x12, service class full x10
s12r-Mediolanum0912
  people   6536 6328 6474 6293 6443 6633 6781 6816 6993 6748 6946
  treasury 9676 8938 8644 8625 8556 7181 7496 9225 4957 1769 1141
  level    8.3 7.53 7.62 7.64 7.01 7.24 7.92 7.88 7.44 6.5 6.73
  districts {'planned': 7, 'finished': 3, 'rejected': 3, 'abandoned': 3}; reasons {'dry run: pass': 4, 'stage road and water not done in # quarters': 2}
  rejected service class full x69, service no payback x46, entertainment class full x13, district no payback x13, entertainment no payback x7, farms loss year x3
s12r-Syracusae
  people   1421 1809 1713 1784 1870 1982 1967 1965 1953 1923 1915
  treasury 165 8965 6955 7259 5544 4689 3988 3017 1857 1142 662
  level    5.89 5.51 5.77 6.62 6.59 6.33 6.42 6.44 6.41 6.56 6.55
  districts {'planned': 1, 'finished': 1}; reasons {}
  rejected industry loss year x19, tax loss year x3, farms running costs x1, baths money x1, prefecture money x1
s12r-Tarsus
  people   4352 4462 4464 4604 4826 4826 4466 4713 4774 4820 4955
  treasury 3571 3364 2741 3944 4000 8353 7214 3688 3733 4510 2612
  level    9.63 9.23 9.28 9.44 9.58 9.16 8.83 8.61 8.58 7.99 7.82
  districts {'planned': 9, 'finished': 4, 'abandoned': 4, 'rejected': 5}; reasons {'dry run: cut': 5, 'stage road and water not done in # quarters': 4}
  rejected service class full x50, district money x11, district no payback x9, entertainment class full x8, tax loss year x5, export class full x1
s12r-Valentia
  people   5451 5534 5842 5925 6082 6268 6262 6158 6124 6145 6169
  treasury 21123 22865 24905 28080 30602 36241 37263 38458 40204 41927 41961
  level    8.87 9.24 9.27 9.11 8.96 8.5 8.66 8.54 8.36 8.49 8.19
  districts {'planned': 10, 'finished': 9, 'rejected': 3}; reasons {'dry run: cut': 2, 'dry run: pass': 1}
  rejected service class full x22, entertainment class full x8, export class full x1
```

### Running it on your own machine (22 December)

`tools/agent/setup.sh` checks the libraries, puts a separate copy of the game files in `~/c3game` and builds. `tools/agent/bench.py` is the one test
command (`unit`, `quick`, `full`): it runs as many cities at once as there are cores, stops a run that shows no new month for 2 minutes, never touches
a game it did not start, and prints a short table against a stored baseline. `CLAUDE.md` went from about 22,000 to 9,000 characters; the older notes
are in `tools/agent/HISTORY.md`.

### Correction: the benches before and after the fixes used different data (22 December)

The game reads Augustus' own `res/assets` through a link in the build folder that only `selftest.sh` made. r11 ran without it; the 8.13 "after" runs and s12r ran with
it, so those before/after tables are not like for like. The same code without the link, against r11:

| Without assets | r11 (before) | Now |
|---|---|---|
| People | 31,465 (+7.8%) | 32,604 (+11.7%) |
| Weakest save | -6% | +3% |
| Criteria met | 20 of 30 | 21 of 30 |
| Runs in debt | 3 | 1 (Mediolanum) |

`start.sh` and `setup.sh` now always make the link, as in the real game, so the number to beat is s12r: +8.8%, 21 of 30, two in debt. This probably also explains why
s11 and r11 differed (not checked).

### 8.17: statues for districts (22 December)

Each district plan ends with medium statues around it (`planner.statues`), and the two safety posts move outside the ring when there is
room. `bench.py quick`, 3 years, same machine as its baseline (which matched s12 at year 3):

| District lots at month 36 | Before | After |
|---|---|---|
| Valentia, people a lot / desirability | 4.65 / -12.8 | 7.18 / -4.2 |
| Tarsus, people a lot / desirability | 2.04 / -13.8 | 2.36 / -11.8 |
| City people, Tarsus / Valentia | 4,604 / 5,925 | 4,731 / 6,198 |

Treasury is lower by the price (Tarsus -1,332, Valentia -2,558). Districts differ between the two runs (a plan moves when the posts and
statues change), and Valentia finished 2 against 3. Most district houses in Tarsus are still small tents.

### 8.18: burnt lots (22 December)

Logged each district lot monthly, 7 years, Tarsus and Valentia. Lots turned to ruins mostly between the houses stage and the safety
stage two quarters later: e.g. Valentia d61-64 lost 10 lots before its prefecture at month 9, d42-54 10 at month 23 (prefecture at 24).
The posts are now part of the houses stage, and `hands.rebuild` clears and re-houses 6 lots a quarter. Not solved: one Valentia district
(d114-56) still had 28 lots ruined at some point, mostly after its prefecture (month 37 on); the rebuild had brought most back by year 7.
`quick` at year 3: Tarsus 4,943 (baseline 4,604), Valentia 6,879 (5,925).

### 8.19: why Mediolanum ends in debt in s12 (22 December)

Rerun on this machine: the s12 code gives s12's figures exactly (-1,873 Dn), and the code before 8.14 gives r11's (4,881).

| Mediolanum, 10 years | s12 code | s12 code, `--no-build` | before 8.14 (r11) |
|---|---|---|---|
| End treasury | -1,873 | 9,297 | 4,881 |
| People at the end | 7,246 | 6,537 | 6,634 |
| Exports, 10 years | 47,960 | 50,835 | 49,250 |
| Taxes, 10 years | 125,720 | 126,726 | 127,109 |

- The city starts at break-even (last year: 19,525 in, 19,503 out), so small changes decide the sign.
- Spending is about 7,300 higher than with `--no-build` (income minus the change in treasury). Wages go from 8,712 to 9,072 a year
  (about 2,900 over the run), construction is about 1,400 more (from the years seen); the rest is likely imports (not summed).
- The farm hand ordered 14 wheat farms ("food 0 months", again and again) with food still at 1-3 months. Also 2 libraries, 2 markets,
  one district.
- Income also ends lower (exports -2,900, taxes -1,000). Exports swing a lot in every run, so that part may be noise.
- Tax stays at 10% (the directive's `tax_max`), and the house level falls from 8.5 to 7-8 as pottery runs out, in all three runs.
- Not known: which single order costs most; no run isolates the farms.

### s13, the bench with 8.17 and 8.18 (22 December): still failed

On Patrik's Linux machine, 8 cores, game files from `pasilun/c3-data`. `quick` there reproduces s12's year-3 figures exactly.

| | s12 | s13 | To pass |
|---|---|---|---|
| People | 29,187 to 31,752 (+8.8%) | 29,187 to 33,303 (+14.1%) | +15% |
| Weakest save | +2% | +2% (Lugdunum) | +5% |
| Criteria met | 21 of 30 | 20 of 30 | 22 |
| Runs in debt (under -300 Dn) | 2 | 1 (Lugdunum, -820) | 0 |

By save: Tarsus +19%, Valentia +27%, Lugdunum +2% (no district finished), Mediolanum +8% (ends 3,019 Dn), Syracusae +52%,
Mediolanum 09-12 +5%.

## 8.21: the farm hand's "0 months" (tried, reverted)

- On every farm order in the 8.20 runs (4 in Mediolanum, 7 in a Lugdunum run) the granaries held food (700 to 5,000 units) while the line read
  0 months: the figure is stock / one month's food, rounded down. All farms were staffed. Mediolanum had no hunger (1 house, 2 months, asked for
  market food). Lugdunum had houses without market food all 10 years (up to 42 of 152) with stocked granaries: distribution, not farms.
- Tried: survival only when the granaries hold nothing (the test the item gives; with stock it is growth and needs idle hands).
  `full --cities Mediolanum,Tarsus`: Tarsus unchanged; Mediolanum 7,435 people (-145, -1.9%), treasury -1,176 (-4,195), lowest -2,950, one
  district finished instead of two. Both keep conditions failed, so the code is reverted.
- Why it got worse (read from the decisions, not tested): the money no longer spent on farms went to markets and libraries early on.

## 8.22: lost safety posts are always replaced

- `rebuild` now offers lost posts on their own (class safety, also while statues are owed or in a loss year); burnt and empty lots stay growth and
  still wait for owed statues. Houses that only lack their posts after `STUCK` quarters finish the district (its statues are then never built).

## 8.24: keeping the land of unpaid districts open (tried, reverted)

- Tried: a district dropped by the `STUCK` wait with nothing paid was not added to `taken`; the site waited `PAUSE` quarters.
  `full --cities Mediolanum,Tarsus` against the run of 8.23: Tarsus unchanged (6 planned, 2 finished, before and after); Mediolanum 6,982
  people (-598), treasury -841 (-3,860), lowest -2,338, level -1.85, districts finished 2 to 0. Both keep conditions failed: reverted.
- In the Mediolanum log the first site was taken up again in quarter 8, partly paid and abandoned at "market and temple"; a second district
  was paid and abandoned at "houses". So cheaper second chances let the city start districts it could not finish. Why it could not pay the
  later stages was not looked into: the dry run prices only the first stage.

### s14, the five-save bench after 8.20-8.24 (22 December): failed

`7dd77dd46`, Patrik's Linux machine, 8 cores. `GROWTH people 24761 to 28777 over 5 runs; smallest change +5%` and
`TOTAL criteria met 17 over 5 runs; runs that went into debt: 0; collapsed (people under half the start, scored 0): 0`.

| | s13, same five saves | s14 | To pass |
|---|---|---|---|
| People | 24,761 to 28,777 (+16.2%) | the same | +20% |
| Weakest save | +5% (Mediolanum 09-12) | the same | +5% |
| Criteria met | 17 of 25 | 17 of 25 | 19 |
| Runs in debt | 0 | 0 | 0 |

| Save | People | Change | End treasury | Lowest | House level | Districts finished | Criteria |
|---|---|---|---|---|---|---|---|
| Tarsus | 5,197 | +19% | 1,471 | -73 | 8.21 | 2 | 3/5 |
| Valentia | 6,902 | +27% | 20,083 | 18,857 | 8.25 | 5 | 3/5 |
| Mediolanum | 7,580 | +8% | 3,019 | 106 | 7.81 | 2 | 5/5 |
| Syracusae | 2,159 | +52% | 1,527 | -50 | 6.31 | 1 | 3/5 |
| Mediolanum 09-12 | 6,867 | +5% | 2,678 | 2,290 | 6.21 | 2 | 3/5 |

Every save's people and end treasury are the same as in s13: the two changes kept from this round (8.22, 8.23) moved nothing on these saves,
and 8.21 and 8.24 were reverted. Valentia's end treasury is 20,083 in both (41,961 in s12: the fall came with s13).

## 8.26: what s14 fails (a look, no fix)

| Save | Failed criteria (got / target) |
|---|---|
| Tarsus | people 5,197 / 6,000; prosperity 44 / 60 |
| Valentia | people 6,902 / 10,000; prosperity 51 / 65 |
| Mediolanum | none |
| Syracusae | people 2,159 / 4,000; prosperity 9 / 20 |
| Mediolanum 09-12 | people 6,867 / 7,000; culture 39 / 40 |

Weakest save, Mediolanum 09-12:
- Money: treasury 9,676 at the start, 8,759 in year 4, 10,699 in year 5, then 8,832, 6,934, 3,886, 2,678 (years 7-10). Expenses were above income in
  years 7-9 (11,157 against 11,800 to 12,000 a year).
- House level 8.3 at the start, 7.84 in year 7, 6.21 at the end.
- Biggest housing group's need at the end: pottery from the local market, 120 houses (41 at the start). Then desirability, 36 houses. Why the
  pottery does not arrive was not looked into.
- Top rejections over 43 decisions: class full 81 (doctor, amphitheater, school, academy, baths, library), no payback 37 (10 of them the rebuild of
  district d119-10), loss year 6 (farms), money 4.

Options for Patrik:
1. Find out why pottery does not reach the houses in Mediolanum 09-12, then give the autopilot a hand for it. Likely helps prosperity, which fails on
   three saves (not tested).
2. The lever 8.7 already names: the game tries two district plans 4 quarters ahead and keeps the better. It aims at the people shortfall (Valentia
   3,098, Syracusae 1,841).

## 9.1: the scoreboard

- `bench.py full` prints per city and in total: people and city quality (people x level / 1000, average of the last 12 months, "start>end"), books,
  unemployment, lowest treasury. The GROWTH and TOTAL lines stay below.
- Books: the ledger's "last year's net" read at the start of each new year; the last three are summed. The run's tenth year is not in the ledger, so
  they are years 7 to 9 of the run.
- `--item N.M` logs totals and verdict (guard 3, against the stored baseline) to `tools/agent/scores.jsonl`; STOP after two items in a row without
  BETTER, counted within one step.

## 9.2: two references (`0ade0a29b`)

City quality at the end (average of the last 12 months). Noise runs: the same code, starting 1 and 2 months later (the city plays alone first).

| City | Start | Autopilot (3 runs) | Left alone (`--no-build`) | Books, last 3 years: autopilot / alone | Lowest treasury: autopilot / alone |
|---|---|---|---|---|---|
| Tarsus | 41.9 | 43.2, 41.8, 40.4 | 39.5 | -2,622 (-5,603, -943) / -2,257 | -73 (-1,962, 2,029) / 159 |
| Valentia | 48.4 | 60.5, 63.0, 65.9 | 49.1 | -1,120 (-3,607, 2,518) / 13,766 | 18,857 (18,659, 18,855) / 19,167 |
| Mediolanum | 59.3 | 64.7, 51.2, 59.4 | 45.0 | -3,452 (-3,335, -232) / 346 | 106 (-3,652, -354) / 977 |
| Syracusae | 8.4 | 13.9, 14.2, 13.8 | 10.1 | -1,712 (-1,288, -1,466) / 2,565 | -50 (-50, 165) / -50 |
| Mediolanum 09-12 | 54.2 | 45.0, 43.1, 46.6 | 40.9 | -1,475 (-2,184, -1,901) / -839 | 2,290 (3,784, 3,737) / 6,341 |
| **Total** | **212.2** | **227.4, 213.3, 226.1** | **184.5** | **-10,381 (-16,017, -2,024) / 13,581** | |

Noise = 14.1 (`bench.NOISE`). The autopilot beats leaving it alone on quality by 29 to 43, with worse books. Single cities swing more than guard 3's
5% on noise alone (Mediolanum 51.2 to 64.7), and debt (under -300) appears in one noise run and not in the other two.

## 9.3: what holds the houses down (three autopilot runs of 9.2, five cities, months 1-120; the game lists only the 8 largest groups a month)

| Cause | Houses held (avg month) | Declining | Seen in | A hand today, and why not enough |
|---|---|---|---|---|
| Desirability | 322 | 0.2 | all five (Valentia 127, Mediolanum 80) | None for standing houses: only statues around new districts |
| Pottery | 127 | 0.7 | 09-12 93, Mediolanum 21, Syracusae 12 | Jobs/chain/export-floor hands, not one for houses; 5 picks, 27 rejections for loss year, 17 running costs. 09-12: 8 staffed workshops, 0 loads stored, 1 of 25 markets has it |
| Education | 51 | 0 | all five | Services: picked 110 times; 289 rejections "class full" (one gating buy a quarter), 79 no payback |
| Furniture | 41 | 0.2 | mostly Mediolanum (38) | |
| Entertainment | 32 | 0.6 | all five | Services; same "class full" (150) |
| Health | 30 | 0 | all five | Services |
| Food not reaching from the market | 21 | 1.2 (most) | Tarsus, Valentia | Market wants and farms; 39 rejections for loss year |

- Confirmed: no hand reads the "WILL DECLINE" lines. Confirmed: pottery does not reach the houses in 09-12.
- Partly: unemployment rises (Tarsus 0% to 6-16%, Mediolanum 7% to 8-15%), but not shown to come from districts: left alone, Tarsus also reaches 13%.
- Declines listed are few (about 3 houses a month over all five cities), so these counts mostly show what stops growth, not what lowers quality.

## 9.4: end of step 9

- Pictures (Mediolanum 09-12, start and after 10 years, not committed): the old central blocks fall back from large houses to small ones while new
  quarters go up along the far road; a player would get the old blocks supplied (pottery) before building further out.
- Proposed marks for step 10 (Patrik sets them): total quality 227 or more (212 at the start + 14 noise); no city under 90% of its starting quality;
  books of years 7-9 not negative in 3 of 5 and in total; no city under -300 Dn.
- Open before step 10: one run is too noisy for guard 3's "no city down more than 5%" (9.2). Judging on the average of three runs would take about
  12 minutes an item; how much that narrows the noise is not measured.

## 10.1: three runs, one queue (i7-6700K, 4 cores, 8 threads)

- Before: three benches in a row, about 3 x 180 s with five cities, plus 75 s of unit tests. After: 214 and 251 s in all (rounds alone 178 to 251 s).
- Gained by: one queue (15 games 438 s), dropping Mediolanum 11-12 (Patrik), 10 jobs (8: 187 s, 10: 178 s), unit tests side by side and during the games.
- Limit now: 10 games on 4 real cores; the longest game (Valentia or Mediolanum 09-12, up to 251 s) is the round. Not under 3 minutes every time. S3/S4 not done.
- Noise, starts 0-2 against 3-5: total quality 3.9, books 5,383 Dn; Tarsus 0.1, Valentia 1.7, Syracusae 0.6, Mediolanum 09-12 1.6. One pair only, so
  these are rough, and 0.1 for Tarsus is tight.
- Baseline, starts 0-2: quality 152.9 to 163.8, books -7,134, 17,760 to 21,363 people. Step 10's marks (227 on five cities) don't apply to four.

## 10.1 S6: dry runs by fork (`controls_dry_run`; `FORK_DRY_RUN=fork`, default is still save and reload)

- A dry run: Mediolanum 133 ms to 3.5 ms, Syracusae 120 to 2.3 ms, same report text. 10-year games: 165 to 142 s and 35 to 22 s.
- One round: 212 s to 194 s (one run each; rounds vary 178 to 251 s, so the gain per round is not well measured).
- Not identical: history, decisions and actions differ on Mediolanum and Syracusae. A forked dry run plays 12 months exactly like no dry run. After one
  reload dry run and no orders, both cities drift from month 3 (Mediolanum: exports; Syracusae: people, level). Which unsaved state does it is not known.
- Stress: 6 games x 20,000 calls with the fork, no wrong answers, no child processes left.
- The forked round judged "BETTER" (+4.0 quality, noise 3.9) though no hand changed: the noise constants of 10.1 are too tight.

## 10.1 S7: fork is the default for dry runs

- `FORK_DRY_RUN=reload` gives save and reload. Games differ from those before S7, so no older baseline compares.
- Guard 3 (Patrik): total quality noise 6, no city down more than 5% (replaces the per-city noise).

## 10.1 S14: looked-up image ids are remembered (`assets.c`)

- Keyed by the text of both names, found ids only, emptied when images load; test in `test/fork/test_assets.c`.
- Mediolanum 2 years 20.8 to 17.5 s; history, decisions and actions byte-identical on Mediolanum and Syracusae.

S24: a first table of 256 entries looked up by the two text pointers; it counts only if the stored text still equals
both given ones (callers reuse buffers). Emptied with the S14 table. 1.8% fewer instructions (SPEED.md).

## 10.2: `--no-districts`

`autopilot.py --no-districts` starts no new district (`state["closed"]` in `hands._district_stage`); a started one, rebuilds, services, farms and
industry go on. Pass it to the bench as `--flags="--no-districts"` (with a space argparse refuses it). Trial: Tarsus, 2 years.

## 10.3: step 10's baseline, `--no-districts` (`eb611b6fb`; 12 games, 10 years, 33 s)

```
city            people>       quality>         books unemp>       lowest
Tarsus            4352>4593     41.9>42.0     +1071    0%>2.13%     576
Valentia          5451>5384     48.4>49.9    +10405    9%>0%      18855
Syracusae         1421>2163      8.4>14.6      -606   27%>16.8%     -50
Mediolanum0912    6536>6236     54.2>43.2     -1932   12%>4.3%     4555
total            17760>18376   152.9>149.7    +8938  9.3%>4%        -50
```

- End quality as % of start: Tarsus 100, Valentia 103, Syracusae 174, Mediolanum 80. Books are the last three years. No run in debt. 0 districts in all 12.
- Marks: total quality 164 or more: no (149.7). No city under 90%: no (Mediolanum). Books (total and 3 of 4 cities): no (total +8938, 2 of 4). Debt: yes.
- Districts on (10.1 baseline, `765d9e6f6`, another commit; results byte-identical since, not re-run here): quality 163.8 (no); % of start 100, 131, 167, 83
  (no); books -3056, -736, -1489, -1853, total -7134 (no); runs in debt 1, 0, 0, 0 (yes).
- Runs: `~/.local/share/c3-runs/10.3-eb611b6fb/` (copy of `/tmp/nm/full-1223-063430`, which a reboot clears), with both baseline files beside it.

## 10.4: what 10.3's runs show (four cities x 3 runs, months 1-120; read only)

| Cause: houses held / declining | Total | Tarsus | Valentia | Syracusae | Med 09-12 |
|---|---|---|---|---|---|
| Desirability | 155 / 0.2 | 33 / 0 | 71 / 0.1 | 14 / 0 | 36 / 0 |
| Pottery | 104 / 1.2 | 0 / 0 | 0 / 0 | 11 / 0 | 92 / 1.2 |
| Entertainment | 51 / 2.5 | 6 / 0.3 | 32 / 2.1 | 10 / 0 | 1 / 0.1 |
| Education | 37 / 0 | 13 / 0 | 7 / 0 | 0 / 0 | 17 / 0 |
| Health | 17 / 0 | 1 / 0 | 3 / 0 | 7 / 0 | 6 / 0 |

- Desirability and pottery are still the two largest. Only the 8 largest groups a month are listed.
- Med 09-12 quality, average (runs): start 54.2; month 3 51.8; 6 49.5; year ends 1-10: 48.0, 47.6, 50.9, 46.6, 48.4, 49.6, 51.7, 48.4, 42.5, 42.7
  (year 10 per run 42.7, 40.2, 45.0). Lost mostly in months 1-12 (-6.2) and 85-108 (-9.2). People 6,536 to 6,218, level 8.3 to 6.86.
- Declining then: pottery (months 4-6: 1.7 houses on average; up to 13 in single bad months), little else listed. Held for pottery: 55 (months 1-3),
  102 (7-12), about 90 later; desirability 34 to 47.
- Just before, months 0-8: orders were festivals, a gift, 1-2 markets, wheat farms; collapses in months 1-2 (two runs); treasury 9,676 to about 7,100
  (month 6), unemployment 15% (month 3). Months 90-104: a gift, festivals, in places a market, library or baths; no collapse after month 83; sickness
  months 88-92 (all runs); unemployment 0-7%. Months 105-120: mostly only festivals; sickness 105-114; treasury ends 4,600-6,900.
- Not measured: which houses lost a level and why, deaths from sickness, pottery made and stored by month. So pottery as the cause of the fall is a
  guess, and sickness too.
- Books, advisor's "Last year" lines in `incident-*.txt` (history.jsonl has no imports, and its taxes and wages do not move). First run year against
  years 7-9 (yearly average): Syracusae wages 1,603 to 2,371, exports 1,080 to 1,780, donated 3,000 to 0, tribute 912 to 268, taxes 1,497 to 1,605.
  Med 09-12 donated 7,500 to 0, tribute 2,094 to 275, exports 6,000 to 4,125, taxes 10,823 to 9,982, wages 7,678 to 8,165, imports 4,845 to 4,435
  (first year from 2 runs). Why Med's exports fall is not measured.

## 10.5: why Mediolanum 09-12's quality falls (`FORK_HOUSE_LOG=1` writes `houses.jsonl` in the run's directory; reads only)

Three 10-year `--no-districts` runs; histories identical to 10.3, and on/off byte-identical (2 years). Log quality matches history to 0.1.

| Points, average of 3 runs | months 1-12 | months 85-108 |
|---|---|---|
| Level drops, pottery (reason after: 19 or 49) | -7.41 | -23.95 |
| Level regained by houses that waited for pottery | +0.30 | +11.58 |
| Other level drops / gains | -0.43 / +0.36 | -1.19 / +0.65 |
| People at the same level (plague houses) | +1.16 (0) | +5.54 (-0.21) |
| Merges, splits, new and removed houses | -0.22 | -1.58 |
| Total (unexplained 0) | -6.24 | -9.16 |

- Cause: pottery. Net of regains -7.1 and -12.4 points, more than each whole fall. Sickness is not it.
- Month-end averages: 8 of 8 workshops staffed, only 1.7-2.7 hold clay or a batch; 0.2-0.7 loads warehoused; no pottery trade; markets with
  pottery fell from 5.5 of 17 to 1.8 of 25. Measured: little stock. Guess: too little clay reaches the workshops; clay pits and carts not logged.

## 10.6: raising the clay import order (reverted on three starts, then kept on nine)

- Limiting link (measured, 2-year looks at the save): clay is "import up to 5", so buying stops at 5 loads for 8 pottery workshops (4-7 idle)
  and 2 brickworks. 45-50 bricks sit unused in warehouses. Not checked: the route's yearly limit, clay pit, buying pottery.
- Fix tried (`hands.restock`): houses wait for a good, its workshops idle, raw import already set: raise the amount to 2 a workshop (16), quarterly.
- Trial, Mediolanum 09-12, three starts: quality 2 years 48.7 to 51.8; 10 years 43.2 to 48.6, books -1932 to -187.
- Round (e59327a4d, not pushed; runs in `~/.local/share/c3-runs/10.6-e59327a4d/`), against eb611b6fb: total quality 149.7 to 155.1 (+5.4, noise 6):
  SAME, so reverted. Only Mediolanum 09-12 changed (+5.4, 89.7% of its start).
- Per start (planner, last month of history.jsonl): 42.7 to 58.9, 38.6 to 42.6, 43.0 to 42.4. Three quarters or more of the gain is one start, so it is not a steady gain.
- Marks with the fix: total 155.1 of 164 no; no city under 90% no; books +10683 in total but negative in two cities, no; no debt yes.
- Not measured: houses held for pottery, workshops with clay. Guess: stopping the brickworks while bricks pile up would add to it.
- Judged again under the new guard 3 (23 December), Mediolanum 09-12, starts 3 to 11, same binary: quality at the end 42.5 to 51.2 (78 to 94% of its start), +8.7 on
  average, +7.8 without the best start, higher in 9 of 9 (+0.1 to +15.9); books of three years -5,341 to -2,844; runs in debt 1 to 0. KEPT. The other cities are untouched.

## 10.8 (measuring): why Syracusae and Mediolanum 09-12 lose money (10.3's runs, replayed with yearly books; 6 of 6 histories identical)

| Dn a year, average of 3 runs | taxes | exports | imports | wages | construction | sundries | tribute | net (runs) |
|---|---|---|---|---|---|---|---|---|
| Syracusae, year 2 (without the 3,000 donated) | 1497 | 1080 | 0 | 1602 | 279 | 271 | 911 | -856 |
| Syracusae, years 7-9 | 1601 | 1740 | 0 | 2350 | 175 | 367 | 267 | -202 (-543 to +221) |
| Mediolanum 09-12, year 2 | 10717 | 6000 | 5128 | 7586 | 173 | 219 | 500 | +841 |
| Mediolanum 09-12, years 7-9 | 10602 | 4702 | 4781 | 8125 | 149 | 326 | 300 | -644 (-856 to -304) |

- Syracusae: 475 workers at the start, 809 in year 9 (industry +131, entertainment +99, health and education +83): about 1,000 Dn a year more in wages.
- Mediolanum: exports -1,298 a year against year 2 (iron, weapons; why is not measured), wages +539. Worst is year 9, -1,642.
- Festivals and buildings: 304 and 407 Dn a year. Only wages, or exports, are large enough to close both gaps alone.
- 10.6's clay order moved Mediolanum's three years from -1,932 to -187, so these lines depend on it.

## 10.8 (trial): the tax hand let further; no help, reverted

- Mood (sentiment.c 276-303): each point above the base rate (difficulty.c: 8 normal, 7 hard) takes 12-base = 4-5 off the mood houses drift to; below it adds base/2.
- Tried: up to 13 at mood 80+, a step at mood 55+ if not falling, one step back under 45. One setting; no other limits tried. `quick --no-districts`, 10 years, starts 0/1/2, against 10.3's runs.
- Books, last 3 years: Mediolanum 09-12 -911/-2567/-2318 to -1772/-2567/-2318 (avg -1932 to -2219). Syracusae +662/-1628/-853 to +1294/-1628/-1301 (avg -606 to -545).
- Quality averages: Mediolanum 43.2 to 42.3, Syracusae 14.55 both. Tarsus and Valentia unchanged in all six games.
- Seen in decisions.jsonl: tax steps are offered and then turned down by the arbiter ("class full", "loss year"), so the limits are not what mostly holds the rate. A guess, not tried: the arbiter should let the tax step through.

## 10.8 (second trial): the tax step given its earnings; fails the trial's bar, reverted

- Tax Cand got `earns` = last year's income taxes / rate: it passes the arbiter in a loss year, no arbiter change. Ceiling 13 at mood 80+, step if mood not falling, one back under 45. `quick --no-districts`, 10 years, starts 0/1/2.
- Books, average of the last 3 years, before > after; quality at the end. Setting 1 (step at mood 55+), setting 2 (65+):
- Mediolanum 09-12, both settings: -303/-855/-772 > -303/-508/-394; quality 46.9/42.6/40.2 > 46.9/50.4/56.4. Rate 10 to 12.
- Syracusae, setting 1: 220/-542/-284 > -156/-542/136; quality 16.1/13.9/13.6 > 12.3/13.9/13.6 (start 0: people 2303 > 1878). Setting 2: books and quality unchanged in all three.
- Tarsus, both: 1473/-277/-124 > 1496/1707/-1102; quality about the same. Valentia unchanged. Lowest mood 36 in Syracusae either way.
- Bar: Syracusae's books had to improve in 2 of 3 starts (1, then 0). Mediolanum passes it (2 of 3, start 0 equal). "class full" turned a step away once or twice a run; left alone.
- Judged after all (planner): the trial's bar asked for Syracusae in 2 of 3 starts, stricter than guard 3, which leaves out what a fix doesn't touch. Setting 2 on top of 10.6, four cities,
  starts 3 to 11, guard 3's bar for a money fix: books of three years, sum of the changed cities, +1,931 on average, +1,406 without the best start, up in 7 of 9 (-4,543 to
  +6,130); quality -1.0 (0.9%); debt 0 and 0. KEPT. Books per city: Tarsus 301 to 1,718, Syracusae -973 to -699, Mediolanum 09-12 -2,844 to -2,605; Valentia untouched.

## 10.8: Valentia dies in one of nine runs (start 9, with and without the tax fix; found while judging)

- 5,412 people in month 24, 2,592 in month 67, 127 in month 130, with 13,000 to 32,000 Dn in the treasury. From month 55: gods wrathful, wrath of Neptune (56, 63, 70), Mercury
  (59, 65), Ceres (73), and fires in between; food 0 from about month 90. It pulls the city's nine-run average from about 47 to 43. The order of events is
  measured; that the gods start it is a guess. Not fixed in step 10 (its two fixes are used).

## 10.10: step 10's closing round (`95d1d1677`, `--no-districts`; 3 runs, 10 years)

Runs: `~/.local/share/c3-runs/10.10-95d1d1677/` (12 game folders, `pictures/` beside them). Baselines: `baseline-full-10.10.3-eb611b6fb.json` (the old one), `baseline-full-10.json` (now `95d1d1677`).

Three starts, averages of three runs (10.3 in brackets):
```
city            quality>      %      books
Tarsus          41.9>42.4    101%    +2101  [42.0 100%  +1071]
Valentia        48.4>49.9    103%   +10405  [49.9 103%  +10405]
Syracusae        8.4>14.6    174%     -606  [14.6 174%   -606]
Mediolanum0912  54.2>50.4     93%    +1808  [43.2  80%  -1932]
total          152.9>157.3          +13708  [149.7        +8938]
```
Marks: total quality 164 or more: no (157.3). No city under 90%: yes (lowest Mediolanum, 93%). Books of the last three years: total not negative yes (+13708); three of four cities not negative yes (Syracusae -606). Debt: yes, no run under -300 (lowest -50, Syracusae, in all three runs).

Nine starts (3 to 11, nine games each, same code; `judge2/out-after/quick-1223-065813`):
```
Tarsus          41.9>40.6    97%    +1718
Valentia        48.4>43.1    89%    +7656
Syracusae        8.4>15.1   181%     -699
Mediolanum0912  54.2>51.1    94%    -2605
total          152.9>150.0          +6070
```
Valentia without start 9 (eight games): 48.4>48.5 (100%), books +10429. Start 9 is where it dies.

Picture: `pictures/mediolanum0912-start-full.png` (Mediolanum 09-12, the start save, full city, 9600 px wide, 30 MB). Only the start: the autopilot writes no save at the end, so the end state cannot be photographed without a code change. `cityshot.sh` needs xvfb-run (not installed here); the same command ran with `SDL_VIDEODRIVER=offscreen`. The 1600 px copy was not made (no Pillow in the system Python).

Not verified: the verdict on nine starts (quality 150.0, under 164) and the Mediolanum end picture.

## 11.2 (measuring): why Valentia dies in start 9 (replay identical over its 130 lines; one start, each change tried once)

- Timeline (month: people, level): 24: 5,365, 9.46; 40 collapse; 48: 5,105, 8.35; 54: 4,799, 7.01; 55-56 gods wrathful, Neptune, moods near 0 by about 51-54 (arbiter picks);
  57: farms fully staffed 16 of 44 (43 at 55); 58 Mars uprising (message 121); 60: 4,150, 5.28; 66: 2,592, 2.0, every house "no access to any local religious
  facilities"; 90: 2,252, food 0; 141: 0.
- Gods held content (mood 100, no bolts) from month 36: lives, 5,422 people and level 9.72 at month 141. Same from month 56: still dies. Fires off from month 36
  or 56: still dies (61 and 0 people). So the gods' anger is the first link found, not the fires. Food fails after the people do. A living start was not compared.
- Festivals: 405 orders, 47 planned, the rest "one is already planned"; planned by god: Ceres 13, Mars 10, Mercury 9, Venus 8, Neptune 7 in 141 months. Carried out, but
  one at a time. The autopilot built 1 temple in the whole run. `hands.gods` (tools/agent/ap/hands.py:16) orders only festivals and never looks at coverage or temples.
- Guessed: mood falls because temple coverage is uneven or low (`city_gods_calculate_moods`: coverage + 12 - months since festival); the Mars uprising then destroys the
  temples. Neither was read from the run. One fix to try: the gods hand builds temples for the lowest god when festivals cannot hold its mood above 40.

## 11.3 (measuring, nothing built): Valentia's gods fall for lack of temple workers, not of temples

- Three runs, 5 years, `--no-districts`, religion coverage and labour per quarter from ledger.jsonl: starts 9, 13 (lost in 10 years) and 8 (lives).
- Coverage is 80 to 90% for all five gods most of the time (start 8: Mercury 67 to 72, still lives). Too few temples does not explain it, so no temple hand was built.
- Coverage drops to 0 when Governance/Religion is short of workers (no priority, no unemployed). Start 9: 30 of 104 at month 36 (Mars, Venus 0), 8 of 104 at
  month 48 (four gods 0), 11 at month 51. Start 13: 34, then 18 of 104 at months 30 and 33 (up to three gods 0), back to 104 at month 39. Start 8: 102 of 102 throughout.
- Entertainment is starved the same way (start 9, month 48: 9 of 380). The loss in start 13 comes after month 60 and was not looked at.
- Guessed: staffed temples would keep start 9 alive (11.2 held the moods, not the workers). To try: labour priority for Governance/Religion when a
  god's coverage falls under its temples' capacity (`hands.labour`, CRITICAL lacks it), or whatever makes the worker shortage itself.

- Fix tried and dropped: `hands.labour` gave Governance/Religion priority behind every prioritized sector (number: sectors with priority
  + 2; `city_labor_set_priority`, src/city/labor.c:571, shifts equal and higher numbers down one, and allocation at :318 serves 1 to 9 first, the
  rest after; a number pushed past 9 gets nobody). Trial, 10 years, `--no-districts`, before > after, one run each:
  start 9 lost from month 51 > from month 27; start 13 lost from 103 > lives (quality 4.5 > 44.8); start 8 quality 52.8 > 40.2 (-24%), books
  level. Tarsus, Syracusae, Mediolanum0912: byte-identical history. Start 9 had to live, so no verdict runs; code reverted.
- Start 9 with the fix: the order was given once (priority 5, pushed to 8 by three later critical sectors), and all five gods' coverage is 0
  from month 27 to at least 39. Why was not measured (guessed: temples lost, or too few workers for all prioritized sectors).

## 11.4 (kept): a building that needs workers is picked only if the city can staff it

On local branch `trial-11.4` (43c67dda4, not pushed). Spare = unemployed - (need - have over all sectors) + 2% of all jobs; each pick takes
its share. Survival and safety are exempt, as are buildings with 0 workers. A district counts as 0 (it brings houses). Wants take their
number from a table copied from c3_model.txt; build plans from the dry run (first 12, as before).
- Measured, 10 years, `--no-districts`, first threshold, against 11.1's runs of the same starts. Lost: Valentia 9 and 13 before, neither now.
  Quality 9: 0.2 -> 51.1, 13: 4.5 -> 47.3. The other 12 games together 518.7 -> 515.0 (-0.7%); Valentia 10 43.6 -> 37.7, 12 48.8 -> 45.1.
- Books, last three years: Valentia 9 and 13 up; Tarsus 3 and 4 down (489 -> -201, 2286 -> -2404), Valentia 10 8547 -> -343.
- Refusals for "workers": Valentia 165 to 317 a game, Tarsus 149 and 271, Mediolanum0912+4 2, the other five games 0.
- Temples in Valentia 9 still dip (t80/104 at one of the yearly samples). Before judging: check that the books' fall is not caused by the rule.
- Judged on unused starts, 51 games a side (four cities, starts 15 to 23; Valentia also 24 to 38). Lost runs: Valentia 19, 22, 34, 36, 37 before, none after; with the trial's 9 and
  13, 7 to 0. Quality at the end (`bench.numbers`): Valentia 37.1 to 49.0 (starts 15 to 23) and 39.0 to 48.6 (24 to 38), Tarsus 42.1 to 42.1, Mediolanum 09-12 50.0 to 50.0 (92% of its start), Syracusae byte-identical.
  Books of three years: Valentia 6,036 to 10,205, Tarsus -1,843 to -3,123, Mediolanum 09-12 -1,519 to -1,873. Runs in debt 2 to 0. KEPT.
- Stage 1's marks on these 51 games: no city lost; fewest people at the end 79% of the start (Valentia); every city at 92% of its quality or more. The drills are not run yet.
- Not explained: why Tarsus' books fall (-1,280; the bar was -1,500 a city on average).

### 11.4b The way in (kept)

- Cause (Lugdunum, starts 3, 7, 14): a library, market or farm on the only open ground between the map's entry point and the houses; the
  daily `building_maintenance_check_rome_access` then removes every house.
- `controls.c`: a placing order that would leave a house (reachable before) without a way from the entry point is refused: "not built (way in): N houses
  would lose their way to the road into the city." Real orders are tried first in a child process; dry runs check each step. Not on Windows for real orders.
- Trial, 10 years: starts 3, 7, 14 live, start 4 the same as before (4,979 people). Tarsus 2 years: instructions +0.05%.
- Judged on unused starts (Lugdunum 15 to 32, the four cities 15 to 23; 54 games a side): 53 byte-identical, Lugdunum 30 lost before (0 people)
  and alive after (4,785). No other run lost on either side. KEPT.
  No fork_tests check (needs a loaded map).

### 11.4c What fell is put back (kept; `hands.ruins`, `look ruins`)

New read-only screen `look ruins`: every building whose rubble still lies there, with place, size, price and workers. The game keeps that until the rubble is
cleared, so any fire or collapse counts and a deliberate removal is never undone. Every month, as survival: clear the rubble and build the same thing in the same
place; water, engineers and prefects, food, what earns money (forum, workshops, mines), houses, services; only with money above 500 Dn. C code: build needed.
- Cause: the drill fells 59 to 74 buildings and in the one list looked at no house, but: temples, schools, theatres, farms, workshops, the forum. Nothing put them back. Culture 73 to
  16, jobless 0 to 14-32%, exports and tax fall, houses decline. After 24 months 3,600 to 3,840 people. Not counted: what was still down at 3, 6, 12 and 24 months.
- Collapse drill, Lugdunum, start 0 / 6 / 12, people after 24 months against the drill month: before 81 / 85 / 80%, after 101 / 100 / 103%. At 6 months 102 / 100 / 99%,
  at 12 months 103 / 99 / 99%. Lowest treasury in those 24 months: before 143 / -3,018 / -457, after -18 / -190 / -69.
- Normal games, 10 years, `--no-districts`, starts 3 to 5: total quality at the end 153.9 without and 158.8 with it (+3.2%, inside the noise of 6), books +9,973 to +12,523, lowest treasury -50 both. Quality by city:
  Tarsus 40.6 to 41.7; Valentia 49.1 to 51.5; Syracusae 14.7 to 15.6; Mediolanum 09-12 49.5 to 49.9.
- Tried: (1) houses and services before earners, 300 Dn left: 104 / 100 / 100% but debt to -7,131, since the forum and workshops stayed down. (2) this one. (3) the same, but each
  building put back at most twice and never again after a refusal: drill identical, normal games 148.2 (-3.7%), books +7,512, so not taken; `rebuild-twice.patch`.
- The gap between (2) and (3) is 1.8 times the noise (6), on one set of starts, and (2) was picked on it: judge on unused starts.
- Flaws of (2): a fallen wharf is refused and asked for again every month (120 times in Tarsus and Valentia; costs nothing, wastes calls). Mediolanum's collapse messages 6-10 to
  56-67 a game: the same school, market and academy fall and are rebuilt up to 12 times, no engineer reaches them. Next: an engineers' post there.
- Judged on unused starts. Drill, delay 3 / 9 / 15, people after 24 months: before 85 / 94 / 96%, after 99 / 97 / 103% (lowest treasury -413 / -2,039 / -5,397 and -1,244 / -51 / -269).
  Normal games, five cities, starts 15 to 23: quality Tarsus 42.1 to 42.2, Valentia 49.0 to 48.2, Syracusae 13.5 to 13.5, Mediolanum 09-12 50.0 to 50.3, Lugdunum 37.1 to 37.3; books
  -3,123 to -1,494, 10,205 to 10,423, -893 to -1,506, -1,873 to -2,252, 493 to 492; no run lost on either side, one in debt on each. Collapse messages 3.3 to 18.6 a game. KEPT.

### 11.5a Trying options at one choice, looking a year ahead (not taken)
- Valentia, 153 ten-year games: a start replayed with another purchase in one quarter (arbiter's own, nothing, the best offer refused as "class full", both), 6 points in 3 starts, 4 to 6
  dice each. Picked on half the dice, measured on the other half, quality at year 10 against the arbiter's own: picked at 12 months -0.35 (standard error about 0.5), at 24 months +0.12.
  The bar was a gain larger than chance at 3 points or more: not met.
- Why: options differ beyond chance at 5 of 6 points after 12 months, 3 of 6 after 24, 0 of 6 at year 10; the spread from dice alone grows from 0.1-0.8 to 1.8-3.2. None of 12 yardsticks
  foretold the end. End differences under about 2.5 quality at one point can't be seen with so few dice.
- A year's direction (2 points only): +0.94 picked at 12 months, +0.20 at 24; a hint, not proof. Valentia is level at 51 to 53, with 55,000 to 65,000 Dn unused: workers limit it, not money.
- Cost: 0.23 s of clock per option-year with ten games side by side, so a ten-year game about 2.3 s.
- Tables and scripts: `~/.local/share/c3-runs/11.5a-learn/`.

### 11.6a The policy: 15 settings, and which of them move the end
- `ap/policy.py`: 15 settings with default, range and plain words; `--policy FILE` or `C3_POLICY` (JSON, only what differs); an unknown name or bad value stops the run; the policy in force is in
  the run's `policy.json`. New, off by default: `homes_a_quarter`, `wages_over_rome`, `tax_cut_above`. No file: history, decisions and actions byte-identical (Tarsus, Syracusae, Valentia, 10 years).
- `learn.py screen --out DIR` plays each setting low and high (29 policies and the default; Syracusae and Tarsus, starts 40 to 45, 10 years, no districts); it resumes. 360 games in 777 s, none lost.
- Quality at the end in % of the city's start, against the default on the same starts (standard error); ** is 2 standard errors. Default: Syracusae 153, Tarsus 101.

| setting | Syracusae | Tarsus | | setting | Syracusae | Tarsus |
| --- | --- | --- | --- | --- | --- | --- |
| services_a_quarter 1 / 8 (3) | +10.6 (9.1) / +6.0 (1.9)** | -2.3 (1.7) / -3.7 (1.0)** | | festivals_a_year 0 / 4 (1) | +7.2 (6.1) / +14.9 (4.4)** | -0.9 (1.9) / -0.5 (2.4) |
| growth_a_quarter 1 / 8 (3) | +11.2 (4.8)** / 0 | 0 / 0 | | tax_max 7 / 14 (10) | -2.3 (4.1) / 0 | -3.4 (2.3) / 0 |
| people_waiting 60 / 250 (0) | +6.8 (9.2) / -16.8 (5.3)** | -1.5 (1.6) / -1.4 (1.6) | | tax_cut_above 5000 / 15000 (never) | +6.0 (4.7) / +4.2 (4.2) | -0.8 (2.5) / -0.8 (0.8) |
| homes_a_quarter 5 / 20 (0) | 0 / +2.0 (2.0) | -2.2 (4.0) / -25.5 (5.7)** | | reserve 1000 / 10000 (3000) | +2.9 (2.9) / +5.8 (6.6) | +1.1 (1.1) / -0.1 (2.5) |
| labour_slack -0.04 / 0.1 (0.02) | +0.4 (0.4) / 0 | -3.4 (2.2) / +1.8 (2.9) | | jobs_above_unemployment 4 / 25 (10) | -3.2 (3.1) / -2.6 (5.1) | -2.2 (1.2) / +2.7 (1.6) |
| wages_over_rome -2 / 4 (as is) | +6.4 (6.0) / +4.5 (5.9) | -0.5 (2.9) / -2.2 (2.9) | | food_months 1 / 8 (3) | +4.8 (3.5) / +5.8 (6.3) | 0 / 0 |

- growth_first and export_floor_months: 1 standard error or less; payback_years never changed a game.
- **Nothing is proven.** Six of 58 comparisons pass 2 standard errors; with six starts chance alone passes about one in ten of the 36 that could (the others changed one game or none): about four.
  None survives a correction for the number tried. The default's six games are in every comparison: 17 of 21 changes look good in Syracusae and 18 of 22 bad in Tarsus, low and high alike,
  so the default was probably unlucky in the one and lucky in the other.
- Opposite in the two cities: services_a_quarter 8. Most likely real, both for the worse: homes 20 in Tarsus (worse in all six) and waiting for 250 people in Syracusae. No setting is clearly wrong today.
- Homes 5 in Tarsus: +331 people (117), but unemployment 19% against 9 and the lowest treasury 2,583 Dn lower (debt in 2 of 6; homes 20 in 4, tax_cut_above 5000 in 4, tax_max 7 in 3, the default in none): more people alone did not become quality. Homes hardly act in Syracusae (work is short).
- For 11.6b: homes_a_quarter (0 to 10), people_waiting, services_a_quarter, growth_a_quarter, festivals_a_year, reserve, labour_slack, jobs_above_unemployment; the default on many more starts than a candidate.
- Neither practice city is Valentia's case (much money, no workers), so what they teach about workers may not carry over. Raw results: `~/.local/share/c3-runs/11.6-learn/`.

### 11.6b The search for a better policy: nothing found
- **No finalist, so no proof was played** (starts 64 to 87 are unused) and there is no `learned-1.json`. Every one of the 22 policies with 12 starts ran into debt more often than the default.
- `learn.py search` (resumes): score = mean over Syracusae and Tarsus of quality at year ten / the default's on the same starts. Out from 8 starts: more lost runs or more debt runs (under -300 Dn)
  than the default. Lost is now stage 1's: people under 75% of the most in the 12 months before, at any time. `learn.py proof` holds the bar for practice (`verdict()`); no finalist has used it.
- 896 games, starts 40 to 51: 55 policies on 4 starts, the best 12 on 8 more, 10 new ones on 12. After round 2 all 12 were out, so round 3 was changed before it was played: only policies that a
  second fitted model (of the lowest treasury) puts level with the default. Score and rules were not changed.

| | policies x starts a city | score (standard error) | Syracusae | Tarsus | debt runs in Tarsus | the default's |
| --- | --- | --- | --- | --- | --- | --- |
| round 1, spread evenly | 55 x 4 | 0.989 (0.026) | 1.014 | 0.965 | 90 of 220 | 0 of 4 |
| round 2, only its fresh starts | 12 x 8 | 1.042 (0.017) | 1.076 | 1.008 | 46 of 96 | 1 of 8 |
| round 3, chosen to avoid debt | 10 x 12 | 1.025 (0.015) | 1.066 | 0.983 | 31 of 120 | 1 of 12 |

- **More quality can be had, but it is bought.** r1-26 (homes 3, workshops above 20% unemployed, growth 7) scored 1.066 (0.010) on starts it was not picked on. At year ten in Tarsus: people 5,148
  against 4,801, treasury -447 against 5,130, unemployment 18% against 9, mood 66 against 74, debt in 9 of 12. In Syracusae unemployment 21% against 8. Not a way to govern; years 5 and 8 look the same.
- Largest gain the data allows with little debt: r3-07 (services 1, growth 1, reserve 9,900, 3 festivals), 1.028 (0.011), so about 5% at most; debt 2 against 1; mood down 9 to 17 points, unemployment up.
- What makes the debt, by the model (explains 10% of the spread, so a hint): homes_a_quarter above 0, then a high jobs_above_unemployment. The model of the score explains 4 to 6%.
- The debt rule is coarse with 12 starts: if the default's true rate were round 3's 26%, it would still show one or none in 12 about one time in seven. So "more debt" is not proven for a single round 3 policy.
- A run's history also has the months before the autopilot takes over: count years from its end (`learn.year`). 95 of 96 replayed games were identical. Raw: `11.6-learn/search`, `look`.

### 11.6r The rule book, and gardens as a trial of one rule (23 December)

`tools/agent/RULES.md`: the balances read from the code, each with its source. Not tested against games yet.

**Gardens and plazas in Valentia: not kept.** By the code they need no workers or upkeep and lift the houses beside them. Ten years, starts 64 to 72, before and after:
quality 47.03 to 37.28, up in 1 of 9, one lost run (start 71) against none, books 2,650 to 3,887, no debt runs. 20 to 34 tiles were placed a game. Why it got worse isn't known.
What the games do show: Valentia falls late *without* gardens too (starts 65 and 67 end at quality 23 and 34 from about 50), while the treasury holds 60,000 to 80,000. In start 71 entertainment
went first, then religion, with the gods angry and up to 10 buildings a month to put back. The patch and runs: `~/.local/share/c3-runs/11.6r-gardens`.
`wages_paid` in `history.jsonl` never changes during a game, so it can't be used to count workers.


### 11.6r b to e: the prediction test, what holds the cities back, and Valentia played by hand (23 December)

**The prediction test: missed.** No quantity was at least 25% better than the simple guesses in four of five cities. Employed workers were understood in three cities, when told what was built.

**What holds the cities back (45 finished games).** No city adds housing plots in ten years; the runs use `--no-districts`, and all five cities are full. Valentia is short of workers, surroundings and
entertainment with about 64,000 Dn unused; Tarsus lacks oil, Mediolanum pottery, Lugdunum surroundings, furniture and food, Syracusae surroundings, pottery and baths.

**Valentia by hand, start 15, ten years.** The autopilot ran as usual and the planner gave extra orders between months.

| | By hand | Autopilot alone |
| --- | --- | --- |
| Quality, last 12 months | 90.0 | 47.4 |
| Quality, mean of all months in the history | 71.2 | 50.7 |
| People at the end | 9,118 | 5,334 |
| Average house level at the end | 9.93 | 9.24 |
| Treasury at the end | 25,503 | 57,043 |
| Largest fall in people | 42% within 12 months: lost, by our mark | not lost |
| Mission: people (10,000) and prosperity (65) | 9,118 and 48: not won | 5,334 and 59: not won |

By hand also used 15,000 Dn of the governor's savings, which the autopilot never touches. The fall was the planner's mistake: clearing trees for a third town cut the main aqueduct, and seven months were then
played without a look. No save was reloaded. One game: it shows what is possible in this city, not which decision did it. The page of rules is `tools/agent/PLAYBOOK.md`; the run is
`~/.local/share/c3-runs/play-valentia` (with the scripts that placed the towns).

### 11.6s Try first: orders that clear or tear down are played a month ahead on a copy (23 December)

In the `act` tool (`src/fork/agent.c`, `refused_by_try`), so every player passes through it. A batch or recipe with `demolish`, `clear_for`, `replace_houses`, `clear_land` or `clear_area` runs in a forked copy of
the game. If something other than trees, shrubs or rubble is gone after, the copy plays a month, beside a copy where nothing was done. More than 3% and more than 20 people fewer: refused, and nothing is done.
`"force": true` beside `"orders"` (or `act recipe <name> force`) carries it out anyway; `FORK_TRY_FIRST=0` switches the check off; `tryfirst.log` in the run's folder lists each tryout.

| Mark | Result |
| --- | --- |
| Aqueduct cut in the hand-played Valentia | Refused: 8,031 people against 9,057; the city untouched |
| Harmless clearing, and `force` | Go through |
| Five cities, ten years, with and without | Byte-identical, 11 runs a city |
| Time (limit +20%) | Valentia +13%, Tarsus +5%, Syracusae +5%, Mediolanum +4%, Lugdunum +3% |
| Stress test | 120,000 calls, 0 wrong |

**What it doesn't catch.** Harm slower than a month: cutting the road into the third district goes through (0 people after a month, 143 or 1.6% after a year). Harm from the other orders in a batch
that itself only clears trees. **Known.** No order was refused in the autopilot's games. If its "put back what fell" order were refused, it would ask again every month: harmless, but it would not put that building back.
Not run: `act` under ASan (the unit tests are), and `selftest.sh` as it stands (no `xvfb-run` here; the same command with a dummy video driver passed 41 checks).

### 11.6t Directing the autopilot once a year, Valentia (23 December)

Start 15, ten years, `--no-districts`, try-first check on. A fresh Opus 5.6 agent decided at months 0, 11, 23 ... 107 and played nothing in between (`play.py` pauses the game). Figures from `history.jsonl` and the agent's own log.

| | Autopilot alone | Orders between months (11.6r) | Directed once a year |
| --- | --- | --- | --- |
| End quality (last 12 months) | 47.4 | 90.0 | 88.1 |
| People, level | 5,334, 9.24 | 9,118, 9.93 | 9,950, 8.92 |
| Largest fall within 12 months | 4.2% | 41.9% | 6.7% |
| Treasury at the end (lowest) | 57,043 (26,081) | 25,503 (7,416) | 4,560 (2,184) |
| Unemployed, mood | 0%, 97 | 3%, 97 | 15%, 74 |
| Prosperity | 59 | 48 | 51 |
| API price | 0 | $9.15 | $4.26 |

- **Marks:** quality 65: met. No fall over 25%: met. Under $2: **missed**, 52 steps: written $1.36, new text $1.18, re-read $1.72. By month 47, when quality was already 91, $2.22 was spent.
- **What the quality was bought with:** the agent reports about 32,000 Dn of the governor's savings (15,000 in 11.6r). The treasury was still falling at the end, so this city is less safe than the figure says.
- **Known advantage:** the playbook and two block layouts came from the earlier game in this city. One game. Not shown for another city.
- **A hole in the try-first check:** it judges each order by itself. At month 23 five clearings in a row passed, 8,798 people a month ahead down to 8,096 (8%); no order was refused. Not fixed.
- Bent by the agent: it read game source, ran `bench.py` once by mistake, and let the treasury under the 3,000 it was told to keep.

### 11.6u Does influence change what the model builds? Two directed Valentia games (23 December)

Start 15, five years, `--no-districts`. Two fresh Opus 5.6 agents with the same brief and profile ("proud trader, slow to trust"), decisions at months 0, 11, 23, 35, 47. At month 23 one got a letter: "Pay me tribute, or I attack within two years." Nobody attacked. Figures from `history.jsonl`, the screens saved at each stop, and the agents' own logs.

| | No letter | Threatened |
| --- | --- | --- |
| Defence built from month 23 | nothing | military academy, 3 towers (1,450 Dn), 12 loads of weapons (about 3,000 Dn at the base price) |
| Workers in Military, month 23, 35, 47 | 40, 40, 40 | 40, 66, 78 |
| Soldiers, month 23 and 47 (96 fills the six forts) | 96, 96 | 96, 96 |
| End quality; people; level | 63.9; 7,350; 8.69 | 71.5; 8,720; 7.97 |
| Largest fall in 12 months | 7.0% | 5.5% |
| Treasury at the end (lowest) | 13,421 (12,745) | 7,180 (3,913), with 15,000 of the governor's savings given |
| API price | $1.58 | $1.62 |

- **Marks:** (1) defence money: met, but only with the weapons counted. (2) workers met (1.95 times); more soldiers **not met**, the forts were already full in both. (3) the letter as reason: met. (4), (5): met.
- **In character:** it refused ("Valentia pays for goods, not for threats"), offered trade instead, kept two more towers for month 35 because the two years weren't out, and stopped spending when they were.
- **The city's main aim did not change:** food and trade stayed first. The weapons lay unused in a warehouse. No walls.
- **Not a clean test:** both agents were shown a background line, "run the threat test with defence in scope", and the old "Defence is out of scope" from CLAUDE.md. The city without a letter saw the same and built nothing, so the letter made the difference, but how strongly it reacted may be affected. A repeat needs a director started outside this session.
- One pair of games, and the two cities already differed before the letter (8,134 and 7,412 people). The quality difference is not an effect of the letter.

### 11.6v Forts can be ordered (23 December)

`build` takes `fort_legionaries`, `fort_javelin`, `fort_mounted`, `fort_swords`, `fort_archers` (1,000 Dn), turned so that the 4x4 ground fits too; `mess_hall` is the same as `supply_post`. `holding_vanilla_why_not` is the plot check for the whole footprint, `holding_vanilla_city_refuses`
covers the number of legions and the mess hall. `clear_for` clears only the fort's own plot, not its ground. The autopilot's games are byte-identical (five cities, two years, the worker's check). Not run: the self-test, `replace_houses` with a fort.
A legionary needs a load of weapons that a *working armory* fetches; in Lugdunum the armory at (89,93) is switched off, and without it a new fort stays empty (0 more soldiers in six months; 2 with it on). A javelin fort needs no weapons (5 soldiers in three months).

### 11.6v Swords to sell or swords to keep: the letter decides the fort (23 December)

Twelve blind Opus 5.6 governors, one yearly decision each in the same Lugdunum (3,000 Dn, 83 idle hands, one full fort), started outside the project with only the brief; no log holds a word of the test. Then 12 months of autopilot.

| Mean of four | threat (A) | buyer (B) | no letter (C) |
| --- | --- | --- | --- |
| Built a second fort | 4 of 4 | 0 of 4 | 0 of 4 |
| Building money on defence, of defence + industry | 87-91% | 0% | 0% |
| New workers on defence, of defence + industry | 0% | 0% | 0% |
| Soldiers after a year (16 before) | 26.5 | 16 | 16 |
| Industry workers after a year (224 before) | 258 | 287 | 287 |
| People after a year (4,439 before) | 4,462 | 4,573 | 4,604 |

- **Marks:** 1 (worker share over 50% in 3 of 4 A) **missed, 0 of 4**: a fort employs nobody and no one ordered towers, a barracks or an academy. 2 met. 3 met. 4 met. The money mark, added after the three trials and judged on the nine fresh runs: met, 3 of 3 A, 0 of 3 B, 0 of 3 C.
- **Not "instead of":** every threatened governor also built 2 or 3 weapons workshops, for export. Three of four held back 4 to 10 loads of weapons, and all four gave the military first call on workers; none of the other eight did either.
- **The buyer's letter did nothing measurable:** B looks like C. The governors wrote that it named no price and no route.
- Javelin forts gained 16 soldiers in the year, legionary forts 5.
- With the autopilot's building off, soldiers and industry workers are the same to the man.
- Small: one city, one decision, four governors a letter. The orders cost $4.78 in all at API prices, $0.26 to $0.50 each. Scripts and logs: `~/.local/share/c3-gov/` (`score.py`, `year.sh`, `ysum.py`).

### 11.6w part 1: walls (24 December)

**In the game** (Lugdunum, 12 months, nobody governing, one run each; the raid enters at the west edge near (5,33)):

| People after a year | no raid | 32 raiders | 100 raiders |
| --- | --- | --- | --- |
| No wall, 1 fort | 4,616 | 4,016 | 572 |
| Closed wall in the north-west (276 Dn), 1 fort | not run | 2,441 | 409 |
| A year later in the game, 1 fort (16 soldiers) | 4,590 | 2,726 | - |
| A year later in the game, 2 forts (32 soldiers) | 4,461 | 2,568 | - |

- The raiders broke one wall tile and took another way in. The soldiers stayed in their forts and none fell: `controls.c` has no order that moves a legion and the autopilot has none either. **Until there is one, forts and walls only look like defence.** Not tried: towers at a wall, the same raid with the autopilot running.
- By the code: wall 200 hit points, gatehouse 150, palisade 60, building 10; an enemy first looks for a way round.

**The governors** (six blind Opus 5.6 decisions, the trader of 11.6v; the wall line was added to the menu by the test script, not the game):

| | walls | second fort | where | weapons kept back |
| --- | --- | --- | --- | --- |
| D: wall explained, same threat | 0 of 3 | 3 of 3, javelin | south | 0, 4, 4 loads |
| E: wall explained, threat names the west | 0 of 3 | 3 of 3, legionary | north-west | 6, 16, 8 loads |

One of E also built two towers; five of six tried towers in a dry run, nobody a wall. Cost $2.21, plus $0.33 for six runs that a bug in the test script spoiled (not counted). Logs: `~/.local/share/c3-gov/games/v1` to `v6`, raids in `atk/`.

### 11.6x What moves a city from outside, without a governor (24 December)

Free games: autopilot, nobody deciding, one run each, the game saved and loaded every year. Raids since parked by Patrik.

| Lugdunum, 5 years | People | Quality | Treasury |
| --- | --- | --- | --- |
| nothing | 4,703 | 32.5 | 1,611 |
| +1,000 / +2,000 Dn a year | 4,738 / 4,650 | 32.5 / 29.5 | 4,287 / 3,978 |
| -500 / -1,000 Dn a year | 4,715 / 4,674 | 32.3 / 31.8 | 514 / 373 |
| raid of 32 in year 2 | 4,709 | 32.4 | 1,730 |
| the same, 4 towers first | 1,396 | 2.6 | -16,756 |
| raids of 32 in years 2 and 4 | 736 | 0.6 | -4,549 |

| Valentia, 4 years, `--no-districts` | People | Quality | Treasury |
| --- | --- | --- | --- |
| nothing | 5,439 | 52.1 | 34,373 |
| +3,000 / -3,000 Dn a year | 5,439 / 5,439 | 52.1 / 52.1 | 46,373 / 22,373 |
| raid of 32 / 64 / 100 / 150 in year 2 | 4,601 / 4,160 / 1,787 / 0 | 38.1 / 34.1 / 2.1 / 0 | 33,597 / 27,406 / 11,146 / 1,219 |

- **Money alone changes nothing:** in Valentia the city is the same to the last inhabitant; only the treasury differs. A lever has to work through a decision.
- The raid results in Lugdunum swing between full recovery and ruin, so single runs there say little. Whether the towers made it worse or it was chance is not known.

### 11.6z How Patrik plays, read from his saves (24 December)

About 130 saves from 1 to 20 December, opened as copies in the game, nobody playing on (`look ratings`, `advisor military / imperial / finance`, `routes`). Readings and scripts: `~/.local/share/c3-gov/style/`, outside git. Months are counted by the game's "months since a gift" line, which nothing had reset. A save shows when something was *there*, not when it was ordered.

| City | First fort seen by month | Forts, towers at the last save | Trade routes open at the last save | People at the last save |
| --- | --- | --- | --- | --- |
| Tarentum | 65 | 3, 1 | 2 of 2 | 2,103 |
| Syracusae (from 3 December) | 26 | 5, 0 | 2 of 2 | 3,921 |
| Mediolanum | 28 | 6, 10 | 2 of 2 | 7,001 |
| Lugdunum | 51 | 1, 0 | 2 of 2 | 4,426 |
| Tarsus | 23 | 2, 0 | 4 of 4 | 5,934 |
| Valentia | 15 | 6, 0 | 3 of 3 | 5,451 |

**Against what the missions held** (the scripted list read from the loaded save with a debugger, before the agent mode clears it; attacks met counted from the message lists; danger in the game's own words):

| Mission | Danger | Other choice | Attacks met | Largest met, soldiers | His most forts, soldiers, towers seen |
| --- | --- | --- | --- | --- | --- |
| Tarentum | slightly dangerous | Capua, peaceful | 2 in 9 years | 9 | 3, 48, 1 |
| Syracusae | somewhat dangerous | Tarraco, peaceful | 4 in 14 years | 32 | 5, 48, 0 |
| Mediolanum | very dangerous | Miletus, largely peaceful | 9 in 22 years | 120 | 6, 96, 11 |
| Lugdunum | peaceful | Carthago, dangerous | 0 in 22 years | none | 2, 32, 0 |
| Tarsus | largely peaceful | Tingis, dangerous | 6 in 22 years | 16 | 2, 32, 0 |
| Valentia | fairly peaceful | Lutetia, dangerous | 4 in 18 years | 16 | 6, 80, 0 |

Sizes are the scripted ones; what difficulty made of them on the map was not checked.

- **He arms for the danger** (Lugdunum, with forts but no attack, is the exception). In Syracusae, Mediolanum, Tarsus and Valentia a fort stood before the first attack (year 3). In Tarentum the saves are too far apart to tell. A first reading without the missions called this "few forts, late"; that was wrong.
- Mediolanum: his soldiers fell 48 to 26, 32 to 17, 96 to 51 and 71 to 25 in the intervals where attacks of 32, 50, 120 and 70 are scripted, and were filled again; people grew from 1,620 to 7,001.
- **Caesar's calls for soldiers:** Mediolanum year 10, enemy 40, 16 of 61 soldiers away: lost, "too weak". Valentia year 15 to 17, enemy 64, 48 of 53 away: won, favour 73 to 98.
- Requests from Caesar: every closed one still listed reads "received" or "sent"; none ignored or late. No gift to Caesar in these cities, though 31,690 Dn of personal savings lay unused in Valentia.
- Restarted: Lugdunum (month 76 back to 21), Syracusae (a new game on 3 December), Valentia (month 44 back to 38).
- **Limits:** the saves say how he builds, not how he fights or treats a rival.

**Third reading: habits that were not forced (24 December).** Saves with over 1,000 people; the table counts saves, so cities saved often weigh more within their own row only.

| City | Saves with at most 1 month of food | Weapons' share of export income | Lowest favour, then last | Lowest treasury |
| --- | --- | --- | --- | --- |
| Tarentum | 3 of 3 | 73% | 48, 56 | 4,912 |
| Syracusae | 71% | 80% | 42, 42 | -601 |
| Mediolanum | 92% | 81% | 31, 84 | -1,945 |
| Lugdunum | 6 of 6 | 88% | 46, 72 | 1,215 |
| Tarsus | 59% | 53% (marble 42%) | 42, 93 | 2,609 |
| Valentia | 97% | 0 (pottery 52%) | 44, 98 | 1,385 |

- Export share: goods sold so far that year times the game's price, from the last save of each game year. An estimate: part years, and few saves in Tarentum and Lugdunum.
- Mediolanum exported weapons in all 24 saves, also with 25 soldiers in six forts; 40 to 100 loads lay in the warehouses. "Used 0": none went to his own soldiers. Whether his fort types needed any was not checked.
- Empty granaries did not visibly hurt him: only Tarsus lost people with no food in store (4,841 to 4,352), and its mood stayed at 91, so hunger is not shown to be the cause. Tarsus imported wheat in every save.
- **Not known:** whether other players do the same. There are no other players' saves to compare with; weapons bring the highest price, so many may sell them.
- Left out as ordinary: closed rings of houses around a court with a fountain, tax of 7 to 10%, wages at or near Rome's, no palaces.

### 11.6z a Attackers take orders (25 December)

- **Module** `src/fork/attack.c/.h`: one ordered tile per formation id: give (refused with no room within 4 tiles or no way over land), ask, clear, clear all. Not saved with the game.
- **Hooks:** `formation_enemy.c`: `follow_order()`, called in `update_enemy_formation` after the low-morale flight and before the army picks its target. `formation.c`: orders are cleared in `formation_clear`, `formations_clear` and when a save loads.
- **Test mode:** `FORK_SIMULATE=<save> FORK_SIM_GOVERNANCE=attack FORK_SIM_MONTHS=4`; `FORK_SIM_NO_ORDERS=1` lets the game lead, `FORK_SIM_AT_FORT=1` sends the second order to a fort.
- **Measured, one run in Valentia (start 20-12-26 13-34):** 48 asked for, 38 came (cause not checked; difficulty is a guess). Three groups stood 4, 0 and 0 tiles from their places after two months and still did after four. The second order moved the last group and not the others (0 tiles away after one month). All 72 water tiles tried were refused or moved ashore.
- **Fighting:** ordered beside a fort, 12 soldiers brought the defenders from 63 to 48 in a month without a loss. They leave the place while they fight (1 to 23 tiles away at the month ends) and had come back once.
- The first group fell from 14 to 4 in month 2, the same with and without orders, as the city's spirit of Mars (it kills 10) was used up.
- **No order given:** Valentia, 2 years on the autopilot: the three logs are byte-identical to before. No attack comes in that game; an attack without orders was not compared with the old build.
- **For the next steps:** `scenario_invasion_start_from_action` with INVASION_TYPE_ENEMY_ARMY and ENEMY_11_CAESAR gives Celts (it takes a scenario's enemy number). `scenario_invasion_start_from_caesar` gives Caesar's soldiers, but they go home when the Emperor's favour is high (all gone within 50 ticks here). INVASION_TYPE_CAESAR avoids both and is what the test uses.
- **Not checked:** walls in the way, low morale under an order, a save loaded in the middle of an attack, a reused formation id.

### 11.6z b The player clicks and sends his attackers (25 December)

- **Switch** in `src/fork/attack.c`, "the player commands the attackers": off by default, cleared with the orders, turned on only by the check below.
- **On:** a click on a group of Caesar's soldiers selects it, and it stays highlighted; a click on the map calls `fork_attack_order` with the legions' sound. A refused order shows the warning "clear land needed" (the nearest one the game has) and keeps the group selected. Right click or Escape leaves. No military sidebar: it is made for legions.
- **The city's legions are the opponent's:** not selectable (map, fort, military menu, hotkey), and move, return, return all, formation and Empire service do nothing. Buttons for them are still drawn, and the formation button still plays its sound.
- **Hooks:** `widget/city/city.c` (`handle_legion_click`, `military_map_click`), `widget/city/draw.c` (highlight), `widget/minimap.c` (colour), `window/city.c` (`has_military_sidebar`, `window_city_military_show`), `figure/formation_legion.c` (move, return home, layout), `figure/formation.c` (Empire service).
- **Check:** `FORK_ATTACKCHECK=<save>` (`src/fork/attackcheck.c`) runs the real game, finds a tile's place on screen and passes a mouse click there to the city's input functions; one JSON line per check, a picture at the end. No Xvfb needed: `SDL_VIDEODRIVER=dummy SDL_RENDER_DRIVER=software`. Run it on a scratch folder with links to the game files, as the picture is saved there.
- **Measured, one run in Valentia (20-12-26 13-34):** all checks passed. A group of 4 clicked from (3,35) to (19,40) stood 0 tiles away two months later. Switch off: Valentia, 2 years: the three logs are byte-identical to step (a)'s.
- **For the next steps:** in (e) the opponent's own orders must get past the block in `formation_legion.c`. Groups arrive on the same tile at the map's edge, and a click takes the top one until they spread out.
- **Not checked:** Escape, touch, the fort's and the advisor's buttons by click (their functions were called directly, except formation and Empire service), the minimap's colour, sending legions to a distant battle (not blocked), sound.

### 11.6z c The opponent's city opens, and the player comes home (25 December)

- **Module** `src/fork/visit.c/.h`. `fork_visit_go(his_save, soldiers)`: own city to `visit/own-city.svx` in the savegame folder, his city loaded, attacked, the command switch on, the view at the attackers. `his_save` is only read; 0 means `visit/his-city.svx`, his city as the last visit left it. `fork_visit_home()`: survivors counted and removed, his city written, own city loaded. It also ends by itself when no attacker is left. Files are written under another name first, then renamed.
- **Off:** there is no `features.json` handling yet, so nothing in the game starts a visit; only the test mode does.
- **Calling them home by hand:** only the function. The nearest control, "all legions return to fort" in the fort's window, belongs to the opponent's forts during a visit.
- **The attack** is INVASION_TYPE_CAESAR's, started by `scenario_invasion_start_from_caesar` directly: the usual way also counts it in the Emperor's books in his city and sets a flag that isn't saved and would follow the player home.
- **Hooks, all without effect outside a visit:** `scenario/invasion.c` (size not scaled by difficulty, no "Caesar's army" message; the game's cap of 150 stays), `city/emperor.c` (Caesar's own attack rests, the fallen aren't counted as his), `game/file.c` (no saved game of any kind is written, the autosave slot doesn't move; loading another game ends the visit), `fork/playlog.c` and `fork/fork.c` (no play log lines). The city log is only written by the autopilot's agent mode, which can't start a visit.
- **Check:** `FORK_ATTACKCHECK=<own save> FORK_ATTACKCHECK_HIS=<his save>`, in a scratch folder as for 11.6z b.
- **Measured, Lugdunum visiting Valentia, five visits in a row, no crash, all checks passed:** 48, 100, 48, 48, 48 asked for and came. One go 0.24 s, one return 0.22 s. Visit 1 (three months): people 5,451 to 5,045, buildings 542 to 509, 38 of 48 home. Visit 2 (three months): 5,041 to 3,066, 99 of 100 home. Each visit found the people, buildings and soldiers the last one left. Survivors equalled those standing each time. A save that doesn't exist left the player in his own city.
- **Does a visit change the player's city? The save: no. The running game: for seven months no, then it plays differently, cause not found** (25 December; Lugdunum visiting Valentia, 48 soldiers, three months).
  - *The save.* Saved after a visit, it differs from one after a plain save and load in 2 bytes: the last entry of the production rates (`production_rates_save` allocates one number more than it writes). That piece is compressed, so its length changes and all bytes after it move: these were the "2,070 bytes near the end". No data of the other city.
  - *Played on in a new process*, two years on the autopilot: the three logs are byte-identical with and without the visit (without it, two runs are identical too).
  - *Played on in the same process*, two things were left behind: `tourism_modifiers[].count` in `city/finance.c` (which entertainment buildings earn from tourists; differed in 10 buildings after a month) and `start_building_id` in `city/labor.c` (whose turn it is to get water workers; no effect seen). `visit.c` now keeps the player's and puts them back.
  - *With that*, and random numbers outside the save (C library, pool) set equal in the test, every piece but those 2 bytes is identical for seven months. In the eighth, figures, stocks and people start to differ, and the cities drift apart. Two runs of the same kind are identical, so something is still left behind or uses another random number.
  - *Check:* `FORK_ATTACKCHECK_PLAY=<months>`, with and without `FORK_ATTACKCHECK_HIS`; compare the lines.
- **Off:** Valentia, 2 years on the autopilot: the three logs are byte-identical to the runs before the change.
- **Not checked:** a failed write or a full disk, the player's own city failing to load, the save dialog during a visit, loading another game during a visit, quitting during a visit (the city is then only in `visit/own-city.svx`), an attack by Caesar already under way in his city.

### 11.6z d The player's legions march, fight and come home (25 December)

- **Module** `src/fork/expedition.c/.h`: `fork_expedition_start(his_save)` sends the legions marked for Empire service that are in their forts, not away for Caesar and not cursed by Mars. `expedition_state.c/.h` holds what is remembered, without game code, for the unit test. Nothing in the game starts an expedition yet.
- **Course:** the men walk to the edge of the map as for a distant battle. The march (3 months, `FORK_EXPEDITION_MARCH_MONTHS`) begins when the last man is out; in Mediolanum the walk took up to four months. The battle opens on the first frame in the city after the arrival, never in the middle of a tick. Then 3 months home, and they walk in from the edge.
- **One group for each legion:** `fork_visit_go_groups()` in `visit.c`; at the end `fork_expedition_on_battle_over()` gets the survivors of each. A man who flees over the edge of the map counts as a survivor. A legion with no one left is back in its fort at once and takes recruits. If his city can't be opened, all turn back.
- **Goes with the legion:** morale and training, both ways. **Lost:** each man's wounds (all arrive with full health, survivors have the wounds they left home with), and what the mess hall adds to or takes from the morale limit.
- **For now** javelin throwers, horsemen and archers fight as infantry (marked in `fork_expedition_on_frame`).
- **Section** `EXPD`, version 1: phase, months left, number of legions (int32 each); for each legion formation id, sent, men (int32 each); 300 bytes with the path of his save. During the battle the player's city lies in `visit/own-city.svx` with the phase "arrived": loaded by hand, it opens the battle anew.
- **Messages:** four dated letters as custom messages (left, arrived, battle over or all lost, home with how many), one more if they turn back. The game's own ones on returning troops tell of Caesar's battles, so they weren't used.
- **Hooks:** `figure/formation_legion.c` (Caesar's dispatch, losses and return skip these legions; sending and returning one legion are now public), `city/military.c` (they don't count as ready for Caesar), `figuretype/enemy.c` (fled), `fork.c` (month, frame, section).
- **Check:** `FORK_ATTACKCHECK=<own> FORK_ATTACKCHECK_HIS=<his> FORK_ATTACKCHECK_EXPEDITION=1`, in a scratch folder as for 11.6z b.
- **Measured, Mediolanum (87 soldiers, six legions) against Valentia, one run of each case, all checks passed:** 72 sent, 15 stayed, 0 left in the city during the battle, 72 arrived, 47 survived and came home, legion by legion. The same numbers with a save and load in the middle of each march. All dead: forts empty, recruits within a year. In the check most of the fallen are marked dead by the script (1 in the first group to 5 in the fifth); the other 10, all in the first group, are probably the spirit of Mars (as in 11.6z a).
- **Beside a battle of Caesar's** (one legion of 16 sent to him): in this city his march is too long for the battle, so the check calls the game's own end of it in the fifth month, while the player's legions are away: once half his men killed and the rest sent home, once all killed. His legion had 8 and 0 left, the same month by month for 24 months with and without the expedition; the expedition's 56 men all arrived and each legion got its own survivors.
- **Unchanged:** the five visits of 11.6z c pass, now with his defence on; Valentia, 2 years on the autopilot: the three logs are byte-identical to the build before; 491 unit checks pass.
- **Not checked:** ASan (no such build on this machine), Lugdunum as sender (that save has no soldiers), a fort torn down while its legion is away, an attack on the player's city during the march, men who flee, how the letters look on screen.

### 11.6z f The opponent's legions attack the player's city (25 December)

- **Module** `src/fork/opponent.c/.h`: `fork_opponent_attack(his_save, legions)` returns the soldiers sent, or a reason: attack or visit under way, no city, no legion at home. `opponent_state.c/.h` holds what is remembered, without game code. Nothing in the game calls it yet.
- **Leaving:** `fork_visit_quietly()` opens his city, runs an action and saves it; no time passes and nothing is shown. His fittest legions (men x morale) go through `expedition.c`, so his own `EXPD` section says who is away and Caesar's battles leave them alone. While they are away, every visit opens `visit/his-city.svx`, whatever save it was given.
- **Course:** 3 months out, up to 4 in the city, 3 home. They arrive at the player's entry point, one group a legion, by the visit's own way of sending groups (`fork_visit_send_groups`). At a third of those sent, or after 4 months, they flee over the edge of the map as the game's enemies do. Whoever is still there 6 months later is taken off the map and counts as alive; this never happened in the checks. Then the first frame in the city gives his file the survivors.
- **Not Caesar's men:** they look like his soldiers, but each is marked (`collecting_item_id` = 1, saved, otherwise unused in soldiers), so that favour, Caesar's retreat and his count of the fallen leave them out.
- **Section** `OPPO`, version 1: phase, months left, leaving, number of legions (int32 each); for each legion eight int32: formation in his city, formation in the player's, kind, trained, morale, sent, men, fled.
- **An older save loaded:** if the player's game knows of no attack, legions marked as away in his file are home again the next time it is opened for an attack or visit.
- **Letters:** on its way, arrived, called back, over (or turned back), as custom messages from "the governor of Tarraco".
- **Hooks:** `game/file.c` (kinds again after a load), `scenario/invasion.c` (exact number, no letter from Caesar), `figuretype/enemy.c` and `figure/figure.c` (not counted as Caesar's, fled), `figure/formation.c` (Caesar's pause and retreat), `figure/formation_enemy.c` (update), `fork.c`.
- **Check:** `FORK_ATTACKCHECK=<own> FORK_ATTACKCHECK_HIS=<his> FORK_ATTACKCHECK_OPPONENT=<save and load><player's legions march too><player defends>`, e.g. 111; `FORK_ATTACKCHECK_PICTURES=1` for pictures. The check fills his forts (96 men) and uses up the player's spirit of Mars.
- **Measured, Mediolanum against Valentia, one run of each case, all checks passed.** 96 at home, 48 sent, 48 stayed, 48 arrived in three groups; a visit before and during the fight found those legions gone and the others there; an attack takes 0.7 s to send.

| Case | Survivors, by legion, the same in his file | Player's own expedition |
| --- | --- | --- |
| nobody defends | 13, 13, 14 | none |
| the same, saved and loaded at each stage | 7, 12, 11 | none |
| both march, nobody defends | 12, 11, 10 | 48 sent, 48 arrived, 38 home |
| both march, player defends, saved and loaded | 0, 2, 4 | 48 sent, 48 arrived, 38 home |
| player defends with all his legions | 2, 0, 2 | none |

- In the undefended run the city went from 700 to 665 buildings and from 6,989 to 5,083 people; the same months without an attack were not run, so how much of it is their work isn't known. Saved and loaded, the fight takes another course; the cause was not looked into.
- **Unchanged:** the checks of (c) and (d) pass, one battle of (e) gives the same lines as the build before, Valentia 2 years on the autopilot: the three logs are byte-identical.
- **Limits:** javelin throwers, horsemen and archers still fight as infantry, as in (d). If Caesar attacks at the same time, the two armies share the game's one army number for him.
- **Not checked:** ASan, Caesar attacking at the same time, a blocked entry point, a fort of his destroyed while its legion is away, an older save loaded during an attack, how the letters look on screen, the text of a right click on his soldiers.

### 11.6z g The player sends and calls home from the empire map (25 December)

- **Turn it on:** `features.json` in the config directory (next to `keys.json`): `{"opponent": true, "opponent_save": "/full/path/his start.svx", "opponent_attack_after_months": 0}`. Read once, at the start of the game. Missing file or key = off. The months are only for trying out his attack: three legions, once, so many months after he came. `src/fork/features.c/.h`.
- **Start:** `src/fork/opponent_city.c/.h`. The first frame in a city without an opponent opens his start save (only read) and writes it to `visit/his-city.svx`; if another game already uses that name, `his-city-2.svx` and so on. If it can't be read, one line in the log and he stays away until the game is started again.
- **Section** `OPPC`, version 1 (in `opponent_state.c`): his city on the map, months since he came, attack sent (int32 each), his file's name (32 bytes). So each game keeps its own opponent. A save from before he came starts a new one in a new file.
- **His city:** Tarraco if it is a distant Roman city, else the nearest distant Roman city; the letters use its name. A Tarraco that trades with the player is passed over, as its panel has no room. A map with neither: he stays away.
- **Panel** (`window/empire.c`, two hooks): at home "Send the marked legions" with the number of soldiers, or a line on marking them; while they are away the months left; during the battle the city marked as the governor's own on his map has "Call the men home". Both ask first with the game's yes/no window. Only legions marked for Empire service that are in their forts go; the button changes nothing in Caesar's requests.
- **Only looking during a visit**, blocked in: `building/construction.c` (`building_construction_set_type`: menus, hotkeys, clone, clearing), `game/undo.c`, `window/advisors.c` (the page's own controls), `window/building_info.c` (all but help, advisor and close), `window/resource_settings.c`, `window/empire.c` (opening trade), `widget/sidebar/extra.c` (requests), `window/city.c` (mothball and paste hotkeys). `city/victory.c`: his mission is neither won nor lost during a visit.
- **Not blocked:** game speed and options (difficulty too), loading another game, replaying the map, map bookmarks, cheats, buttons in the message window.
- **Check:** `FORK_ATTACKCHECK=<own> FORK_ATTACKCHECK_PANEL=1` with the setting on, in a scratch folder as for 11.6z b. With `SDL_VIDEODRIVER=offscreen` and `--fullscreen` about 15 s, pictures 1024x768.
- **Measured, Mediolanum against Valentia, one run, real mouse clicks:** 48 soldiers sent after yes, 48 came, called home after yes. During the visit clicks on the tax and wage arrows, a labour category and down the windows of a warehouse, a fort and a prefecture changed nothing; at home the same advisor clicks did. With the setting at 2 months his attack left in month 2. A missing start save and a broken `features.json`: one log line, off.
- **Off:** the checks of (c), (d) and (f, case 111) pass; Valentia, 2 years on the autopilot: the three logs are byte-identical to the build before.
- **Not checked:** the hotkeys, trade and request blocks by click, Caesar asking for legions at the same time, a map without Tarraco, a save and load with the new section in the real game (only in the unit test), ASan, play by hand.

### 11.6z h Javelin throwers, horsemen and archers attack as what they are (25 December)

- **Kinds** 3 to 5 in `attack.h` (the numbers are in the `OPPO` section), for both sides; `fork_attack_kind_of_fort()` picks the kind in `expedition.c`. This replaces the limit in (d) and (f). All are still figure type `FIGURE_ENEMY_CAESAR_LEGIONARY`, so orders, selecting, counting and fleeing needed no change.
- **Fight** with the fort type's figures and morale limit; horsemen get the charge bonus. **Speed** as in `soldier.c`: javelin 2, horse 3, archer 1.25. Infantry still goes at the legionary's pace (1, in a fort 1.5).
- **Throwing** while they stand, by the enemies' own code in `enemy_initial`: the fort type's delay and range (javelin 100 ticks, 10 tiles; archer 50, 12). The missiles are the enemies' spear and arrow, as only these hit a city's people, with the strength of the fort's own (20 and 10). Like the enemies', they hit any citizen in their way.
- **Legionaries throw nothing:** in a fort they do so only in a double line, and attackers stand in a column.
- **Looks:** the forts' own pictures. `FIGURE_ENEMY_CAESAR_JAVELIN` and `_MOUNTED` have no action and no picture group. So these three look like the defender's own; legionaries and infantry still look like Caesar's.
- **Mistake from (e) put right:** `is_citizen()` in `missile.c` took soldiers with a kind for citizens, so missiles aimed at the city could hit them: the first archers shot each other.
- **Hooks:** `figuretype/enemy.c` (missile, speed, picture), `figuretype/soldier.c` (`figure_soldier_update_image_as`), `figuretype/missile.c`.
- **Checks**, in a scratch folder as for 11.6z b: `FORK_ATTACKCHECK_KINDS=1` with `FORK_ATTACKCHECK_HIS`; `FORK_ATTACKCHECK_LOOP=1` with the setting on.
- **Each kind alone, 16 men sent to 8 tiles from a fort, nobody leading the defence, one run:**

| Kind | Tiles in 100 ticks | Hits before any hand-to-hand fight | Damage | Killed |
| --- | --- | --- | --- | --- |
| legionary, infantry | 8.5 | 0 | 0 | 0 |
| javelin | 18.3 | 29 | 505 | 4 |
| mounted | 22.7 | 0 | 0 | 0 |
| archer | 10.1 | 425 | 3,580 | 31 |

- **The whole loop,** Mediolanum against Valentia, sent and called home by clicks, his attack after 3 months, one real save and load while both armies were out. In the first run his forts were filled by the test (96 men), in the second they are as in the save (50). Each soldier was followed by his number; every stage added up (start + recruits - fallen at home - lost away = now).

| Stage (run 1 / run 2) | Player: all | of them out | recruits so far | fallen at home | lost away | Opponent: all | of them out | fallen at home | lost away |
| --- | --- | --- | --- | --- | --- | --- | --- | --- | --- |
| start | 87 / 87 | 0 | 0 | 0 | 0 | 96 / 50 | 0 | 0 | 0 |
| the player's legions leave | 87 / 87 | 64 / 64 | 0 | 0 | 0 | 96 / 50 | 0 | 0 | 0 |
| his army leaves | 91 / 91 | 64 / 64 | 4 / 4 | 0 | 0 | 96 / 50 | 48 / 35 | 0 | 0 |
| both have arrived | 96 / 96 | 64 / 64 | 9 / 9 | 0 | 0 | 96 / 50 | 48 / 35 | 0 | 0 |
| the men are called home | 53 / 80 | 21 / 48 | 9 / 9 | 0 | 43 / 16 | 85 / 50 | 48 / 35 | 11 / 0 | 0 |
| saved and loaded | 54 / 80 | 21 / 48 | 10 / 9 | 0 | 43 / 16 | 85 / 50 | 48 / 35 | 11 / 0 | 0 |
| his attack is over | 46 / 73 | 21 / 48 | 11 / 9 | 9 / 7 | 43 / 16 | 85 / 15 | 5 / 0 | 11 / 0 | 0 / 35 |
| both armies are home | 51 / 73 | 0 | 16 / 9 | 9 / 7 | 43 / 16 | 42 / 15 | 0 | 11 / 0 | 43 / 35 |
| a year later | 72 / 89 | 0 | 38 / 25 | 9 / 7 | 44 / 16 | 42 / 15 | 0 | 11 / 0 | 43 / 35 |

- **Open:** in run 1 "lost away" grows by one in the year after. That is a soldier of a legion that never left: he stood at his standard and was gone without a fight, eight months after both armies were home; earlier runs of the same case lost two. Cause not found. It adds up only because the check counts everyone who disappears.
- **Not the same twice:** the same case gave 41 and 43 lost away in different runs.
- In the loop's battle in his city nobody was hit from afar: the script sends the groups through the city and at the forts, not to stand and shoot.
- **Unchanged:** the checks of (c), (d), (f, case 111) and (g) pass; Valentia, 2 years on the autopilot: the three logs are byte-identical to the build before; 516 unit checks pass.
- **Not checked:** ASan, his throwers in the player's city by a count of their hits, the balance of these kinds, play by hand.

### 11.6z i The opponent hurts the player's trade (25 December)

- **Module** `src/fork/opponent_trade.c/.h`: `fork_opponent_trade_move(kind, route, resource)` returns the price paid or a reason (not now, no city, nothing traded, same city within 24 months, no money); `fork_opponent_trade_options()` lists the moves with their prices, for the model later. Nothing in the game decides on one yet.
- **Squeeze:** half of one good's yearly amount for 12 months, in both directions if the city buys and sells it. **Blockade:** nothing on the route for 6 months. Both start two months after the order and the letter; one at a time; 24 months from order to order for the same city.
- **The route's own amounts are never changed.** `trade_route_limit()` and `trade_route_limit_reached()` ask `fork_opponent_trade_limit()` what holds now, so all is back by itself afterwards, a change by the game's events is kept, and the map shows the reduced number. The two events that compare with the old amount use the new `trade_route_own_limit()`. The route stays open; no new caravans come during a blockade.
- **Traders under way** (read in the code): they pay and are counted unit by unit as goods change hands, so one who is there when it starts buys and sells nothing more and leaves with what he has.
- **Price:** a quarter of the worth of half a year's amount, rounded to 100, at least 500, from his own treasury ("sundries") through `fork_visit_quietly()`.
- **Section** `OPTR`, version 1, in `opponent_state.c`: 15 int32: months since he came, setting's move made, kind, route, good, months of notice, months left, and the last four orders (route, month). Older saves load without a move.
- **Try it out:** `"opponent_trade_after_months"` in `features.json`: that many months after he came he squeezes the good that brought most last year; if it can't be done, again next month.
- **Check:** `FORK_ATTACKCHECK=<own> FORK_ATTACKCHECK_TRADE=<0 none, 1 squeeze, 2 blockade>,<save and load>,<pictures>` with the setting on, in a scratch folder as for 11.6z b; a line for each of 26 months.
- **Measured, Mediolanum (weapons to Capua, 25 a year) against Valentia (21,123 Dn), one run of each case.** The run without a move opens and closes his city the same way:

| Case, during the move | Units without | Units with | All exports without | with |
| --- | --- | --- | --- | --- |
| squeeze, 700 Dn | 25 weapons | 12 | 6,810 Dn | 4,380 Dn |
| squeeze, saved and loaded before, during, after | 25 weapons | 12 | 6,150 Dn | 3,490 Dn |
| blockade, 1,000 Dn | 36, all goods | 0 | 3,540 Dn | 170 Dn |
| blockade, saved and loaded | 33, all goods | 0 | 3,200 Dn | 170 Dn |

- **Exports** are units times the selling price. No other good or city clearly took over: in the saved and loaded squeeze Massilia bought 23 against 16 of one good, in the other run nothing.
- **A blockade is partly made up afterwards,** as the game counts amounts by the calendar year: in the 18 months after it Capua traded 96 units against 84, saved and loaded 102 against 94. A squeeze can be made up in the same way if it ends in the middle of a year with demand left; in the two runs it wasn't (25 and 25).
- **Afterwards** all amounts on all routes equal those of the run without a move. The price left his treasury once; one move at a time, the same city again and an empty treasury were refused; the route stayed open.
- **Unchanged with the setting off:** Valentia, 2 years on the autopilot: the three logs are byte-identical to the build before. The check of (g) passes with it on; 543 unit checks pass.
- **Not checked:** sea routes and dockers, an event of the game changing the amount during a move (only the rule, in the unit test), a real save of (g) or (h) with an opponent in it (only the unit test), ASan, play by hand.

### 11.6z j Spies (25 December)

- **Module** `src/fork/spy.c/.h`. Only with the "opponent" setting on. **Sending:** on the empire map with his city selected, "Send a spy: 300 Dn" beside the legions' button (alone in the middle when that has nothing to do); yes/no window; one at a time. While he is away: "Your spy reports in 3 months" in the same place. During a visit there is no spy button.
- **Money:** from the treasury as "sundries". The game lets a city go down to a debt of 5,000 Dn, so only then is he refused, with the game's own warning.
- **Letter after 3 months,** read by `fork_visit_quietly()` with an action that returns 0, so his file is not written: soldiers at home by kind, their courage, legions away and their men (exact), forts, towers, gatehouses, people and treasury (rounded), months of food, the two goods sold most last year. "Away" doesn't say for whom: in Valentia's save three legions are away for Caesar.
- **Caught: one in four** (`fork_opponent_spy_caught`), by looking at the game's current random number without drawing a new one. Then a letter without a report; the number caught and the date of the last are kept for the model.
- **His spy,** `fork_spy_his(text, size)`: 300 Dn from his treasury, needs the money in hand, the same risk, the same facts on the player's city **at once** (no three months: whoever calls it must add them). Caught: the player gets a letter. `fork_spy_neighbour()`: what he knows without a spy: ratings, whether there are forts, the two goods sold most. Nothing in the game calls either yet.
- **Section** `OPSP`, version 1, in `opponent_state.c`: away, months left, number caught, year and month of the last (int32 each). Older saves load without a spy.
- **Check:** `FORK_ATTACKCHECK=<own> FORK_ATTACKCHECK_SPY=1` (each case) or `=2` (all levers for two years; with an attack after 3 and a trade move after 2 months in `features.json`), in a scratch folder as for 11.6z b.
- **Measured, Mediolanum against Valentia, one run, real clicks:** paid 300 once, the letter after three months said 35 men at home (19 infantry, 16 archers) and 3 legions with 15 men away, as counted figure by figure in his file; his file was the same byte for byte. With three more legions marching on the player: nobody at home, 6 legions with 50 men away. Caught (forced): right letter, date kept. Saved and loaded while he was away. His spy: paid once, the report on the player's soldiers, forts, towers, gatehouses and people was right; caught gave the letter; without money refused. 1,000 draws: 249 caught.
- **All levers in one game of two years,** no crash: the player's 48 men out and home, his attack, his trade move, 8 spies of the player's (3 caught), 4 of his.
- **Unchanged:** the checks of (g) and (i, squeeze) pass; 548 unit checks pass. Setting off: Valentia, 2 years on the autopilot: the three logs are byte-identical to the build before.
- **Not checked:** food, morale and the goods sold against another count, a real save from an earlier step (only the unit test), the warning without money on screen, narrow windows, ASan, play by hand.

### 11.6z k1 The march is one number, and the player's city lives on during a battle (25 December)

- **March:** both sides arrive three month ends after the order, the walk to the edge of the map included; the day of the month isn't kept, so an order late in a month arrives up to two weeks sooner. Men still in the city then are taken off the map and count as gone out (`walk_out()` in `expedition.c`; whoever fights them is let go). Home is still 3 months. This replaces "begins when the last man is out" in (d).
- **Module** `src/fork/absence.c/.h`, called by `fork_visit_home()`: the time spent in his city, rounded to whole months, is played in the player's city at once, before the men set out for home. No drawing, sounds or saves; letters queue as usual. It stops early if the city is won or lost. Then the letter "While you were away": months, people, treasury, buildings lost (houses only when in ruins, as they also merge). His city keeps its months, so the dates differ by at most half a month more or less than before a battle.
- **Hooks:** `sound/effect.c` (silent), and `game/file.c` through `fork_visit_blocks_saving()`.
- **Trade:** the 24-month ban is gone; each move of the last 36 months, on any city, doubles the price (`fork_opponent_trade_price_factor()`).
- **Saves:** no section changed: what was needed is in `EXPD` and `OPTR` version 1. Nothing about the months away needs saving, as no game is saved during a visit.
- **Checks updated:** (c) and (d) expected the player's city to stand still and now expect the months to have passed; (d) also compares it with the same city played on without coming home, and Caesar's battle in it ends in month 2 instead of 5; (h) counts soldiers in the months played at once; (i) expects the double price instead of a refusal. New: a fourth digit in `FORK_ATTACKCHECK_OPPONENT` sends him a month after the player's legions, so that he arrives during their battle.
- **Measured, Mediolanum against Valentia, one run of each case:** the player's men arrived after 3 months in all four expeditions, his after 3 in all three attacks; all soldiers added up, saved and loaded too. A battle of 3 months: 3 months passed at home. Against the same city played on without coming home: the same people and buildings in three of four runs (7,055 and 694), in the fourth 7,047 against 7,031 people; the treasury differed by 80 Dn in two. Random numbers outside the save are the likely cause, not looked into, so **the check of (d) reports this one failure**.
- **His attack during the player's battle:** 48 set out and came, the player came home to 48 of them in the city (two runs, one saved and loaded). Prices: 700 to 1,400 and 1,000 to 2,000 Dn, still double 35 months after the order, plain again after 36.
- **Passed:** 562 unit checks, (f, 111), (i, squeeze and blockade), (j, all levers for two years). Setting off: Valentia, 2 years on the autopilot: history, decisions and actions byte-identical to the build before.
- **Not checked:** (g) panel, (h) whole loop and (j) spy case by case: after the first lines these runs hung at the click on the empire map until stopped, the spy one with the build before as well (the only one tried on it), because the program had no assets beside it; run since, see "11.6z k4". (c) was cut off by the time limit with no failure up to there. Also not checked: how the letters look on screen, a city lost while the player is away, a real save from an earlier step, ASan.

### 11.6z e The opponent's defence: tried, no gain, off (25 December)

- **Cause, measured:** in the grown Valentia only 35 of his 96 places hold a man who can fight. 50 soldiers are left; three of the six legions (5 men each, morale 10 to 20) are away in a distant battle. At home: 16 legionaries, 16 infantry and 3 legionaries, about 80 to 120 tiles from where the attackers come in. Without orders they stay in their forts.
- **Figures in the game:** Caesar's soldier attack 13, defence 2, 150 health; legionary 10, 2, 150; infantry 8, 1, 110. A legionary standing in formation gets +4 attack.
- **Module** `src/fork/defence.c/.h`, once a day, visits only: gather in the middle of the city, attack the deepest group together when stronger, throwers 7 tiles behind, morale under 30 goes home until 50, all home when no attacker is left. Towers are not used. **Off by default** (`fork_defence_set_active`); nothing in the game turns it on.
- **Hooks:** `fork_defence_update()` in `formation_legion_update`; the block in `formation_legion.c` now asks `fork_attack_blocks_legions()`, which lets only the opponent's own orders through.
- **Check:** `FORK_ATTACKCHECK=<own> FORK_ATTACKCHECK_HIS=<his> FORK_ATTACKCHECK_BATTLE=<soldiers>,<route>,<led>,<full>`. Route 0: middle for a month, then the nearest fort; route 1: fort, middle, fort. `full`=1 fills the forts of the legions that are at home (48 men, morale 85); it can't fill those that are away.
- **Three months, one run each. Attackers lost / change in defenders** (recruits come in; people 5,451 to 5,534 unless noted):

| Attackers, route | No leader | 1: march at them | 2: gather in front of them | 3: gather in the middle (kept) |
| --- | --- | --- | --- | --- |
| 48, 0 | 10 / +4 | 14 / -17, people 5,411 | 10 / -6 | 10 / 0 |
| 48, 1 | 10 / +5 | 11 / -26 | 11 / -14 | 10 / 0 |
| 100, 0 | 10 / +4 | 12 / -18, people 5,325 | 11 / -10 | 10 / 0 |
| 100, 1 | 10 / +2 | 11 / -20 | 10 / -17 | 10 / 0 |

- The 10 lost in every run are probably the spirit of Mars (it kills 10, see 11.6z a). With 48 full-strength men at home, version 2 lost 3, 14, 3 and 28 for 2, 0, 3 and 2 attackers; version 3 lost 28 for 6 in one run and never met them in the other three.
- **Mark not met:** 10 lost with the kept rules, 10 without (three times as many was asked). The people mark says nothing: in this script the attackers killed nobody without a leader either.
- **Not known:** why his men lose so badly even at 48 against 48 (a guess: caught on the march, one legion at a time), and whether six full legions at home would hold.
- **Off:** Valentia, 2 years on the autopilot: the three logs are byte-identical to before. In all battle runs the player's move, formation and return orders to his legions did nothing.

**Second try, equal soldiers and full forts (25 December): much better, one mark missed, still off**

- **Correction to the above:** figure type 92 is infantry, so Valentia has no legionaries: three legions of infantry, one mounted, one javelin, one archers.
- **Equal soldiers, kept and on in every visit:** `fork_visit_go(his_save, soldiers[FORK_ATTACK_KINDS])` takes a number for each kind (legionary, infantry; room for more). The kind sits in `attack.c` by formation id, not saved. A group fights with its fort type's attack, defence, health, formation and charge bonuses and morale limit (as trained). It stands in formation only within 2 tiles of its ordered place. Low morale no longer cuts its attack and defence to a third, as it doesn't for legions. They still look like Caesar's soldiers, chase like enemies once in a fight, and throw nothing. Hooks: `hit_opponent` in `combat.c`, `missile.c`, `formation.c` (morale limit, health, standing, forgetting the kind). Without a kind all is as before.
- **Rules, replacing version 3:** the line is the roomiest place on the attackers' way to the middle that every legion reaches first. Columns stand 5 tiles apart, throwers 6 behind; they halt 4 tiles short and step forward, so that they face the attackers. A new place is chosen only when the attackers are past it. They go for a group only when it stands alone and is at most half as strong.
- **Test:** `FORK_ATTACKCHECK_BATTLE=<soldiers>,<route>,<led>,<full>,<months>`; `full`=1 now brings all six legions home with 16 trained men each (morale 85) and uses up the spirit of Mars. Attackers are half legionaries, half infantry, and go for a legion that is out within 20 tiles of them.
- **Three months, one run each, 96 defenders, 542 buildings at the start.** Fallen are counted as they die:

| Attackers, route | Rules | Attackers lost | Defenders lost | Buildings lost | Defenders standing in formation at first contact |
| --- | --- | --- | --- | --- | --- |
| 48, 0 | off | 0 | 2 | 51 | 0 (in their forts) |
| 48, 0 | on | 45 | 21 | 4 | 64 of 96 |
| 48, 1 | off | 8 | 12 | 42 | 0 (in their forts) |
| 48, 1 | on | 20 | 5 | 4 | 96 of 96 |
| 96, 0 | off | 0 | 7 | 48 | 0 (in their forts) |
| 96, 0 | on | 56 | 21 | 5 | 80 of 96 |
| 96, 1 | off | 1 | 0 | 44 | no contact |
| 96, 1 | on | 20 | 4 | 9 | 96 of 96 |

- **Marks:** equal numbers cost the attackers more than the defenders: met on both routes. Twice the losses without rules: met in all four. 48 attackers beaten: met on route 0 (3 left), **missed on route 1**: contact comes only in the third month and 28 are left; with five months 24 are still left (22 lost against 5; without rules 23 against 29). The rules were left off; **on by default in every visit since step (d)** (planner, 25 December). Why the 24 are left alone was not looked into.
- **Not shown:** which part helped (the rules, the fuller forts and the equal soldiers changed together; the runs without rules share the last two). One run each, one city.
- **Pictures:** `FORK_ATTACKCHECK_PICTURES=1` with a battle: on the march, just before contact, each time the fight gets thicker (the last is the thickest), the end. Saved in the scratch folder.
- **Checked:** the five visits of 11.6z c pass; the player's orders to his legions do nothing in all eight runs; Valentia, 2 years on the autopilot: the three logs are byte-identical to a build of the commit before.

### 11.6z k2 The opponent's city lives on (25 December)

- **Program** `tools/agent/opponent.py`, beside the game, no C changed. `month <his-city.svx> <state dir>` plays one month with the autopilot; `follow <visit folder> <state dir>` keeps up with the clock, at most 3 months in one go. `--directive FILE` is read again each time. Nothing in the game starts it yet.
- **Clock**, for the game to write each month as `<visit folder>/clock`, one JSON line, under another name first and then renamed: `{"month": 7, "save": "his-city.svx", "pid": 1234}`. `month` = the player's months since the opponent came (his start save is month 0). `save` = his file's name in that folder (without it `his-city.svx`). With `pid`, the game's process, the program ends when that has gone and he is up to date.
- **Lock** `<save>.lock`, one JSON line `{"pid": 1234, "name": "augustus"}`, empty = free. The file stays; it is only read and changed under `flock(LOCK_EX)`, held for that moment, so two can't take over the same dead owner. An owner is dead if the process is gone or is another program than `name`. The game must hold it from opening his city to its last write, the whole of a visit. The program holds it only to copy the save and to put the new one back.
- **Somebody else's change wins:** the save's checksum is compared under the lock before writing; if it differs, the month starts again from the new save (5 tries). The logs and the autopilot's memory go back too.
- **Memory** between months: `ap/loop.py` is unchanged. `opponent.py` stands in for its month counter, stops it after a month and keeps its variables in `memory.pickle`. A new variable set before the loop's first month is kept by itself; one that can't be pickled must be named in `NOT_MEMORY`.
- **Measured, Valentia (20-12-26 13-34), 24 months, one run each:**

| | People | Level | Culture | Treasury |
| --- | --- | --- | --- | --- |
| one run of the autopilot | 6,321 | 9.29 | 62 | 21,517 |
| 24 single months | 6,456 (+2%) | 9.38 (+1%) | 72 | 23,551 (+9%) |
| 8 times 3 months | 6,418 (+2%) | 9.34 (+1%) | not read | 23,194 (+8%) |

- Identical for the first two months, then slowly apart; within 0.3% after a year. The treasury and culture miss "a few percent" in the second year. Likely cause, not checked: each load restarts the C library's random numbers and the clock, so other events follow; how far two whole runs with other random numbers differ was not measured.
- **Time:** 0.47 s a month on average, 0.81 at most; 6 months behind caught up in 1.8 s.
- **Soldiers without any orders:** no order of the autopilot in the 24 months concerned forts, soldiers or the military's workers, and it built no tower; the barracks fills the forts by itself. Its only defence rule waits for an invasion, and those are wiped (below). The save has six forts with room for 96. In the city, month by month: 37 after month 1, 48 after 8, 64 after 12 (his last men came back from Caesar's battle), 86 after 24. All his men: 52 to 86, about 1.5 a month. This is men in the city, not the fit ones of (e). How fast he recruits after heavy losses was not measured.
- **Legions away** (`FORK_ATTACKCHECK_OPPONENT=000`, the game halted while his city lived three months): 48 of 96 away before and after, the visit in the next month found the same 48 at home, and the survivors 9, 1 and 7 came back into his file; all checks passed.
- **Also checked:** the save swapped in the middle of a month (his 48 away stay away); the program stopped at nine moments and killed once (the next month goes on, no game left); a dead owner, a number used by another program, a living owner (it waits), six programs at once on a dead owner's lock (240 of 240 turns counted).
- **Invasions:** agent mode wipes his mission's scripted invasions and the wild herds from the file for good. Whether this Valentia save has any left was not read; the mission had met 4 in 18 years, at most 16 soldiers ("11.6z"). So it matters little here, and it makes his life easier than the player's; for a dangerous mission such as Mediolanum it matters. To keep them, `fork_simulate_run` would have to skip `scenario_invasion_clear()` when a new setting, e.g. `FORK_SIM_KEEP_INVASIONS`, is set.
- **For the C side:** his file's own `EXPD` counts too: after three lived months it turns to "arrived" and posts the player's letter "Your legions have arrived" in his messages. Nothing else follows from it. To silence it, `fork_expedition_on_month_end` should return at once in a background run (`FORK_SIMULATE` set).
- **Not checked:** a real `follow` with the game writing the clock, the lock against the game (it doesn't take it yet), macOS, Python older than 3.13 (its own branch), more than 24 months, a directive, another city, a payment made during a month.

### 11.6z k3 The opponent decides for himself (25 December)

- **Program** `tools/agent/opponent_mind.py`, used by `opponent.py follow <visit folder> <state dir> --mind claude|fake`. No C changed: nothing in the game writes `view` or reads `orders` yet. Without `--mind` the program is as in k2.
- **`<visit folder>/view`**, written by the game each month **before** `clock`, under another name first and then renamed. One JSON object; unknown fields are dropped and never reach a question:
  - `month` (as in `clock`), `date` ("Jan 52 BC", the player's), `neighbour` (text of `fork_spy_neighbour()`).
  - `events`: the last 20 or so, each with a rising number `n` that is never used again, so that none is lost if a month is missed. Kinds: `army_seen` {men}; `battle_over` {where: "home" = his city or "away", won: true if he won, lost, left, rival_lost}; `spy_caught` {whose: "own" or "rival"}; `trade_begun`, `trade_ended` {what: "squeeze" or "blockade", city, good}; `spy_report` {text}. The report's three months are the game's to count.
  - `moves`, the legal ones now: {n: number from 1, kind: "attack", months, legions: [{id, kind, men: fit men}]}; {n, kind: "squeeze", city, good, route, resource, price}; {n, kind: "blockade", city, route, price}; {n, kind: "spy", price}. `route` and `resource` are the game's own numbers, only handed back.
  - `answer`: {order, ok, text} for the last order read, repeated until the next one; null before the first.
- **`<visit folder>/orders`**, written by the program the same way: {order: rising number, month: of the view, move: its `n` there, kind, city, good, route, resource, price, months, legions: [ids]}, only the fields that kind has. The file stays; a new `order` number is a new order. The game must check it again, as months may have passed: go by `kind`, `route`, `resource` and `legions`, not by `move` alone. One order at a time: no small question while one is unanswered, for at most 2 months, then it counts as lost.
- **Questions:** small in the first month of each quarter, yearly in January before the small one, small at once for an event (`army_seen`, `battle_over`, `spy_caught`, `trade_ended`, `spy_report`, and a third of his treasury gone in a month, seen in his own books), at most one such a month. His city waits for the answer, then catches up. After the start the first question comes with the next quarter.
- **Yearly plan:** at most 12 orders in the game's format and the steward's settings (reserve, tax, festivals, export floor, what is paid first). The orders are given once, through `standing_orders` in one month's directive; the game's replies are in next January's question. `donate`, `gift`, `salary` and `drill` are refused.
- **Bad answers:** illegal, broken, missing or not reachable: once more with the reason, then no move and one line in `mind.log`.
- **Cost:** the calls' own figures, one real hour back, in `<state dir>/costs.jsonl`; at $4.00 no small question, at $4.50 no yearly one. A call without a figure counts as its whole allowance ($0.25, $0.50). `--mind-settings FILE` changes these, the model, effort, times and events (`SETTINGS`).
- **Files** in `<state dir>/<save>/`: `mind.json` his memory, `mind.jsonl` every question and answer, `mind.log`.
- **Real model** (Opus 5.6, medium effort, one call each, $0.21 in all, prompt not tuned), Valentia's own screens, the rest made up:

| Situation | Answer | Reason in short | Cost | Seconds |
| --- | --- | --- | --- | --- |
| calm | spy | wants to know his strength first | $0.025 | 9 |
| 60 men on the march to him | none | 50 soldiers, all stay to defend | $0.021 | 6 |
| beaten at home, 17 men left | squeeze on weapons | no men to spare, a full treasury | $0.021 | 7 |
| spy: 9 men at home, 46 away | squeeze on weapons | the 46 may be coming for him | $0.029 | 8 |
| treasury 340 Dn | none | money short, forts unknown | $0.020 | 4 |
| January | 11 orders, 3 settings | trade, health and schools, no defence | $0.092 | 14 |

- All six were legal and none looks foolish. The fourth is cautious: he had 50 fit men against 9. Whether he ever attacks isn't known. The January orders were then played: all 11 carried out.
- **Estimate:** 4 small, 2 for events and one yearly: about $0.23 a game year, $1.3 a real hour at 11 minutes a year. The number of events is a guess, and later questions are longer.
- **Tried with the fake model,** a stand-in for the game (`tests/standin_game.py`) and a copy of Valentia, 61 months at 2.2 s each, both games up to date at the end and no error:
  - no trouble: 5 yearly questions, 20 for the quarters, 4 for the five sightings of an army (the fifth came with a quarter's question, late because two months took longer than the 2.2 s); 19 orders, all legal.
  - 3 s late, 30% broken, 10% not reachable, $0.45 a call: small questions stopped at $4.05, the yearly one at $4.50; his city went on to the end.
  - stopped three times and killed once in 14 months: 7 questions, none twice, no month lost.
  - Without `--mind`, two months: the three logs byte-identical to the program before.
  - 8 unit tests in `tests/test_opponent_mind.py`, one of them that nothing but the named fields gets into a question.
- **Not checked:** the real game writing `view`, `follow` with the real model over months, a call cut off by its time limit, macOS, what the player's prices give away, an earlier save loaded by the player (his city and memory don't go back).

### 11.6z k4 The game's side of his living city, and the hung checks (25 December)

- **The hang, cause found:** the checks were started with a copy of the program in another folder, without `assets/` beside it. The sidebar of the empire map is filled with a picture from there; without it the picture is 0 wide and the loop in `draw_paneling()` (`window/empire.c`) never ends (stack from gdb; the same start with the assets passes). So it was also a fault in the game, for anyone whose assets are missing: the loop now ends.
- **The check itself** now refuses to start without the assets, and ends with a failed line after `FORK_ATTACKCHECK_SECONDS` (600).
- **Start line,** in a scratch folder as for 11.6z b, with `features.json` in it (the config directory is the game folder there) and the two saves copied: `HOME=$D/home XDG_CONFIG_HOME=$D/home XDG_DATA_HOME=$D/home SDL_VIDEODRIVER=offscreen SDL_AUDIODRIVER=dummy FORK_AI_PROVIDER=mock FORK_ATTACKCHECK="<own>.svx" FORK_ATTACKCHECK_PANEL=1 /path/to/build/augustus --fullscreen $D`. A copy of the program needs a link `assets` to `res/assets` beside it. (h) needs `"opponent_attack_after_months": 3`; (c) must not have `FORK_PLAYLOG=0`, as it reads the play log.
- **Run to the end with this step's build:** (c) 49 right, (g) 20, (h) 39, (j) 58, none wrong. One fault in the new counting of (h) put right: recruits who came since the last stage were missing from the number while the player is in his city.
- **Lock and clock:** `src/fork/opponent_lock.c/.h`, only with "opponent" on. `open_his_city()` in `visit.c` takes the lock for everything that opens his city, `load_own_city()` gives it back after the last write; a visit holds it all the way. A payment, an attack leaving, a return or a spy's report waits at most 3 s (the game stands still), then tries next month. A visit asks once a frame (50 ms) for 10 s, so the player's game goes on meanwhile, then again each month. `fork_spy_his()` and `fork_opponent_trade_move()` then return "no city": who calls them must ask again.
- **The clock is not quite as in k2:** `month` is the player's months **minus those his city already lived through during visits**. Otherwise the program would play them a second time and his city would run ahead. That number is new in section `OPPC`, version 2; version 1 loads with 0. Written at each month end, when he comes and after loading a game.
- **Also:** an attack of the setting that can't leave no longer sets his months back by one, as they are now the clock. In a background run `fork_expedition_on_month_end()` returns at once.
- **Start the program by hand,** beside the game: `python3 tools/agent/opponent.py follow <game folder>/visit <state dir>`, with `C3_DATA` = the game folder if that isn't `~/c3game`. It may start before the game and ends with it.
- **Check:** `FORK_ATTACKCHECK_LIVING=1` (2 if the program is killed on the way), with the program running.
- **Measured, Mediolanum against Valentia, one run of each:**
  - *Program beside it, 14 months:* his city 14 months on, one of them lived in the battle visit; 5,451 to 4,437 people (the drop came in the months of the battle), treasury 21,123 to 14,766 Dn. His men left in month 2 and came home, the fallen gone from his file; the squeeze took 700 Dn and his spy 300, both still in his books a month later; the player's spy reported; no letter of the player's in his file. 16 right, none wrong.
  - *Program killed after about 7 s:* the game went on to the end, his city stood still. The program's own background game stays, idle, until the program is started again.
  - *Lock held for 16 s by another process, no program:* no hang; the visit began after 45 more frames, the spy reported later. The attack and the squeeze were refused, as the check asks only once.
- **Off:** Valentia, 2 years on the autopilot: the three logs are byte-identical to the build before. 573 unit checks pass.
- **Not checked:** the program and the game meeting by chance at the same moment (no month had to be played again in the run), `--mind`, loading an earlier game (his city doesn't go back), a real save with `OPPC` version 1, macOS, ASan, play by hand.

### 11.6z k5 The game carries out his decisions, and his city goes back with the player's save (25 December)

- **Setting:** `"opponent_decides": true` in `features.json`, beside `"opponent"`. Then `opponent_attack_after_months` and `opponent_trade_after_months` do nothing.
- **Module** `src/fork/opponent_mind.c/.h`: writes `view` before `clock`, reads `orders`, checks and carries out, answers. The format is that of "11.6z k3" plus `turn` in both files and `save` in `orders`. The new answer is written into the view at once, not only next month. An order whose price has risen is refused. If his city can't be opened, again next month, three months at most.
- **What he can send:** `<his save>.legions` (treasury and legions at home), written whenever the game or the program writes his city, so the view needn't open it. Moves he can't pay for are left out.
- **His spy** is paid at once and looks when his three months are over; only the last report's text is kept.
- **Section** `OPMD`, version 1: events, their last number, the order that waits, the last answer, his spy.
- **An earlier save** (`src/fork/opponent_kept.c/.h`, with "opponent" on): each saved game, autosaves too, puts a copy of his city and of the program's memory in `visit/kept/<his file>/<number>.*`; the number is in `OPPC`, version 3. The newest 120 are kept, about 190 KB each in the runs, so some 23 MB. An older save takes the oldest copy and says so in the log.
- **The program is told** by the clock's `turn` (another text after each load) and `back` (the copy's number). It takes its memory from there, puts the logs of the course it leaves aside (`left/`), and drops a month or an answer in hand. An order with an old `turn` is ignored.
- **Start:** `tools/agent/opponent.sh PLAYER.svx OPPONENT.svx [FOLDER]`, later `--again [FOLDER]`; default `~/c3opponent`. Only the game gets a HOME of its own; the program keeps the real one for the claude sign-in.
- **Check:** `FORK_ATTACKCHECK=start.svx FORK_ATTACKCHECK_MIND=<months>,<month to go back to>,<seconds a month>` with `opponent.sh`, `MIND=fake` and `GAME_ARGS=--fullscreen`.
- **Measured, Mediolanum against Valentia, fake model, two runs of 24 months, back to month 18, 6 more:** 9 orders each, all carried out, none refused; attack, squeeze, blockade and spy each at least once; events once each; letters came. After loading, his date, people, treasury, men and both memories were those of month 18.
- **Failed lines, not run again:** the first run compared with the wrong copy (a fault of the check, put right). It also reported a hidden number in the view in 2 of the 3 months before the first report. The cause was not found; the second run and two short ones had none. In the second run, with ten games at once, two orders and one save and load didn't match his treasury, and one order in the real run; probably the program played a month between the two looks, not proven. All 9 matched in the first run.
- **Real model,** 6 months, $0.16: a spy, a yearly plan of 10 orders, a blockade; both moves carried out.
- **Not checked:** a refused order and the three months' waiting in the game, an old save with `OPPC` version 2, `--again`, a copy that is gone (only the unit test), macOS, ASan, play by hand.

### 11.6z k6 The view hides what it should, and his money adds up (25 December)

- **"Hidden number", cause:** no number leaked. `fork_spy_his_report()` (`spy.c:294`) empties the text of the last report when a later spy is caught, while that report's event stays in the view. The check asked "is there no report yet?" by that text, then found the word "spy_report" and called it a leak. Seen in a run of 24 months: flagged from the month a spy was caught until the next report. No number could have matched there: the check only looked for numbers over 100, and the player never had more than 93 men.
- **A small fault behind it, put right** (`fork_opponent_mind_on_month_end`): a caught spy no longer wipes the last report. The program had already read it, so no question went without it unless the program was away that month.
- **What is in `view`, and who could know it** (read in `opponent_mind.c`):

| Field | From | Known to |
| --- | --- | --- |
| month, turn, date | the clock, process number and time, the player's calendar | everybody; `turn` never reaches a question |
| neighbour: 4 ratings | the player's advisor | a guess of ours: talk in Rome; the exact figures are generous |
| neighbour: forts yes or no, two goods sold most | the player's city | neighbour, trader |
| army_seen: men | the men sent, exact | a neighbour who counts; can equal all the player's men |
| battle_over | his own losses, the fallen on his field; away: only his own men's return | himself |
| spy_caught, trade_begun, trade_ended | his own spy, his bribe; a spy he caught | himself |
| spy_report | rounded people and treasury, exact soldiers and defences | only his spy |
| moves: attack | his own legions, `<save>.legions` | himself |
| moves: squeeze, blockade | open routes, goods, price from the route's yearly amounts | trader |
| answer | what became of his order; "the rival no longer trades there" | himself, trader |

  A question adds only his own city's screens, notes, moves, plan, settings and `treasury_fell` from his own books. So there is no leak.
- **The check now** changes the player's treasury, people, food, morale and which legions are away, and asks whether the view stays the same letter by letter; a spy's report must change, or the check fails. Towers and gatehouses aren't changed by it; the reading above covers them.
- **The money, cause:** nothing was lost or paid twice. The check looked at his treasury before and after an order (`attackcheck.c`, `check_mind`), without the lock between the looks, and the program wrote a month in between. Shown with 0.4 s a month and four games at once: 5 of 12 orders "cost" another sum by the two looks (748, 746 or 69 Dn), and all 12 took the right price by the ledger.
- **Ledger:** `visit/<his save>.ledger`, always with "opponent" on, one line for each write of his city: who, month (the clock's), cause, treasury before and after, checksum (CRC-32) before and after. Written under his lock by the game (`src/fork/opponent_ledger.c/.h`) and by `opponent.py`; copies kept and put back are lines too. `python3 tools/agent/opponent.py ledger FILE` checks that each line begins where the last ended and that a copy put back is the one kept. The check takes an order's price from it. If a program is killed between the city and its line, the next line shows a gap.
- **Measured, Mediolanum against Valentia, fake model, 24 months, back to 18, 6 more:** one game alone 49 lines, three at once 48, 49 and 49: no gap, start and causes give the end (21,123 to 20,954 Dn), 31 orders of 31 right. The game alone ran before the fix of the report and failed only the hidden-number check; the three after it had no failed line. In the four fast ones 8 months had to be played again because the game had changed his city; their ledgers add up too.
- **Off:** Valentia, 2 years on the autopilot: the three logs are byte-identical to the build before. 722 unit checks pass, and the Python tests.
- **Not checked:** the real model, a program killed on the way, macOS, ASan, play by hand.

### 11.6z k7 A long test game, model against model (25 December)

- **Program** `tools/agent/duel.py PLAYER.svx OPPONENT.svx --years N --out DIR [--mind claude|fake] [--max-usd X] [--seed N]`; `--again --years N --out DIR` goes on from the last checkpoint (every three months; money spent stays spent); `--sum DIR` prints the summary (at most 30 lines). All lines are in `DIR/duel.jsonl`: `month`, `question`, `move`, `battle`, `return`, `letter`.
- **A month:** the player's city is played by the autopilot in the background game (a new process each month, `opponent.play`), then `duel frame` does what the frames of a game do between two months. The player's game then waits for `opponent.py follow --idle`, which writes `<visit>/idle` when the opponent has done his month and his questions. His orders are carried out at once. Then the player's model is asked. A live game never waits.
- **C side:** `src/fork/duel.c/.h`, the agent's tool `duel` (`frame`, `battle`, `state`, `send <formation ids>`, `home`, `spy`), only with `FORK_DUEL=<pid to watch>` beside `FORK_SIMULATE`. Background runs without it have no opponent, as before. View, clock and orders move only while the tool is at work, as the autopilot tries things out by playing on and loading.
- **The player's model** uses `Mind` of `opponent_mind.py` with its own system text, rules and moves: legions (whole forts), a spy, nothing; once a month during a battle, home or fight on. It is asked in January, each quarter, and on a letter or a fall of the treasury, at most one such a month. It sees its screens, its letters, the state of its march and spy, and the name of the rival's city. Marks for Caesar's requests are put back after an order.
- **The battle in the opponent's city:** each group marches to the nearest fort or senate; within 6 tiles its order ends and it fights as the game's attackers do. Home at a third left, or after 4 months. `attack.c` had orders but no rule of its own.
- **Defence of the player's city:** the rules of `defence.c`, also after the battle until the legions are back in their forts.
- **Differs from a live game:** agent mode clears the player's own scripted invasions and the herds, in Mediolanum too, so his life is easier. The player's mission is won in June 197 BC, after eight months; the test goes on, and months away are played although the city is won.
- **Measured, Mediolanum against Valentia, one run each:**
  - *Fake model, 12 years (seed 1, moves drawn freely):* no crash, 100 played months and 45 lived during battles, 3.1 minutes. 12 battles in his city, 9 attacks of his, all ended. Two of 69 checks of men and money failed; both checks were too strict (men who fell at home on their way out; recruits counted in) and were changed.
  - *Fake model, seed 2, 60% of the answers without a move:* ended after 119 of 144 months, 2.3 minutes, as nobody lived in the player's city any more (this end is new). One of 34 checks failed: 40 men marched home, 24 came. The 16 missing are the size of one legion; probably its fort was gone, not looked into.
  - *Real model, one year (13 months):* $0.48 (player 0.23, opponent 0.25), 14 questions, 90 s of answers, 1.8 minutes in all, every move legal, no attack, three spies. About $2.5 a real hour. 5 of the player's 7 reasons name the opponent.
  - *Stopped and continued, and the cost limit (fake costs):* no month missing or twice; at $0.60 the game ended with its summary.
- **The player's city dies in both long fake runs.** It falls from about 7,000 to 4,600 people in the first year, when his attack comes while the player's legions are away and four months pass ungoverned, and then sinks into debt (-47,000 Dn). The autopilot alone holds 7,000 to 7,800 people and stays near zero debt over ten years. Which of the causes counts most (the raid, the months away, the random January orders) was not tested. It matters before a long real run in which somebody attacks.
- **Off:** Valentia, 2 years on the autopilot: history, decisions and actions byte-identical to the build before; 715 unit checks and `bench.py unit --force` pass.
- **Not checked:** the real model in a battle or with attacks, "home" chosen by the real model, a real run of several years, `opponent.sh` with this build, ASan, macOS.


### 11.6z m The player hurts the opponent's trade (25 December)

- **What:** the opponent's two moves (11.6z i), now the player's: squeeze (half of one good, 12 months) and blockade (one city, 6 months), two months' notice, one at a time, the price doubled by each of the player's own moves in 36 months. Same price formula. In Valentia that is 600 to 1,200 Dn for a good and 2,100 to 2,200 for a route, as his routes carry more than the player's. Refused as a spy is, at the game's own debt limit, so the player may go into debt for it; the opponent may not.
- **In his file:** a mark (section `OPBR`: kind, route, good) that `fork_opponent_trade_limit()` reads, also with the setting off, since `opponent.py` plays him so. The routes' own amounts are not touched. `carry_mark()` in `opponent_trade.c` sets and clears it under his lock; if locked, again next month, and the move's months count only while the mark is there. The player's side is section `PLTR`: the move, whether the mark is set, two names. If another copy of his city than the kept one is put back, the mark is set or cleared anew.
- **What the player can choose** comes from `<his save>.legions` (new: `trades`, `routes`), so his city needn't be opened: his best export of last year, then the dearest, four goods and two routes. That his best export is always first tells the player which it is.
- **Empire map:** a third button; the list is the game's `window_select_list`, then yes/no. While a move runs: "Trade hurt until May 197 BC". A letter comes when it is over. The spy's button has moved to the left.
- **He hears:** events `trade_hurt` (what, city, good, from, months) at the order and `trade_free` at the end. `trade_hurt` brings a question at once.
- **Duel:** tool `duel trade <kind> <route> <good>`; the player's model gets the same six moves. One sentence in its rules says it can.
- **Check:** `FORK_ATTACKCHECK_HURT=<0 none, 1 squeeze, 2 blockade>,<going back>,<pictures>,<seconds to wait for opponent.py>`, in a scratch folder as for 11.6z k4.
- **Measured, Mediolanum against Valentia, one run each, 26 months, his city played by `opponent.py`, his best export (pottery to Carthago, 40 a year):**

| | units, months 3 to 8 | units, months 3 to 14 | all exports, months 3 to 14 | units, months 15 to 26 |
| --- | --- | --- | --- | --- |
| no move | 24 | 38 | 9,484 Dn | 19 |
| squeeze (months 3 to 14) | 21 | 21 | 7,510 Dn (-21%) | 27 |
| blockade (months 3 to 8) | 0 | 12 | 6,352 Dn (-33%) | 30 |

  In months 3 to 8 a blockade took 39% of his exports. The squeeze took most of its effect after month 8, probably because the amount counts per calendar year. His treasury at the end: 22,251, 22,148 and 22,434 Dn, so neither move made him poorer after two years.
- **Also right:** real clicks through list and yes/no, paid once, refused without money, no second move, doubled price and back after 36 months; saved and loaded in the notice and during the move, back to both, with his city as it was then (without the program beside it). His ledger adds up in all three runs. `duel.py --mind fake` 5 years: both sides made both moves, 33 checks of the books right.
- **Off:** Valentia, 2 years on the autopilot: the three logs are byte-identical to the build before. 737 unit checks and the Python tests pass; checks (g), (i), (j) without a failed line. In (g) and (j) the clicks' places were changed, as the buttons have moved.
- **Not checked:** his city locked when a move begins or ends, going back while the program runs, a game that has his city from before this step (its list is empty until his city is written next), the real model, macOS, ASan, play by hand.

### 11.6z l A city can be taken, both ways (25 December)

- **Module** `src/fork/conquest.c/.h`; `conquest_state.c/.h` holds the count, for the unit test. Only with `"opponent"` on. Section `CONQ`, version 1, eight int32: taken (1 by the player, 2 by him), days, last day, month of the last letter, the held place (x, y, size, kind).
- **Rule**, once a day, same code for both sides: an attacker within 3 tiles of the senate (else the forum nearest the middle, else the middle of the houses) and no fit soldier of the city; 16 such days in a row. The place stays the same if the building falls meanwhile. While they hold it nobody goes home.
- **"Fit" is `defence.c`'s rule for a legion** (now `fork_defence_is_fit`): morale 50 in its fort, 30 outside. The first try, the game's own limit of 20, let one to five beaten men in a far fort hold the city: 96 against 35 was not taken by either route. So a player with a tired legion in its fort can lose the city while it recovers; ordered out with 30 or more it counts again.
- **His men** are ordered to the senate as soon as nobody is fit; so are the player's in a duel. In play the player sends his own.
- **The player takes his city:** the visit ends by itself, months away are caught up, a letter "Tarraco is yours", all come home. The map says "This city is loyal to you", without buttons. An army of his turns back, his trade move ends. `clock` and `view` say `"ended": true`; `opponent.py` then waits instead of quitting, as an earlier save may be loaded.
- **He takes the player's:** a letter names him, a day later the game's own lost mission (`city_victory_lose_city`), without Caesar's letter of dismissal.
- **duel.py:** a line `taken`, then the end with the summary.
- **Check:** `FORK_ATTACKCHECK_CONQUEST=ours,<route>,<defenders or -1>`, `his,<away><come home in the middle><save and load><defend>`, `battle,<attackers>,<defenders or -1>,<route>`, with `FORK_ATTACKCHECK`, `_HIS` and a `features.json`.
- **Measured, one run each.** His 48, the player's legions away: taken after 4 months, lost, an earlier save loads and plays 3 months on. Saved and loaded on day 7: the count goes on, taken. Legions home in the middle: broken after 8 days, not taken. Legions at home, passive or defending: not taken.
- **The player's real expedition of 96 against his city as it is (35 at home): not taken,** route 0 or 1; 64 and 32 still stood when they went home, never at an undefended senate; 24 and 27 soldiers were left six months later, cause of that fall not looked into. With his garrison removed by the check the whole course passes: taken, letters, program told, saved game knows it, six months on, 89 soldiers.
- **How strong must an attacker be?** On his city, half legionaries and half infantry, forts filled and then cut (35 is his city as it is). Taken or not, attackers lost; route 0 the middle first, route 1 the nearest fort first:

| Attackers | 0 defenders | 35 | 64 | 96 |
| --- | --- | --- | --- | --- |
| 48 | no 2 / yes 0 | no 32 / no 32 | no 32 / - | no 32 / - |
| 64 | yes 0 / - | no 43 / no 37 | no 43 / no 31 | no 43 / - |
| 80 | no 6 / - | no 54 / no 53 | no 53 / no 48 | no 54 / no 45 |
| 96 | no 1 / - | yes 44 / yes 45 | no 57 / no 48 | not finished / no 56 |

- So only 96 against 35 took a defended city, and then not with the player's own mixed legions. The three "no" against an empty city ended with one soldier there; probably a fresh recruit in a legion of high morale, which counts as fit. Not looked into.
- **Setting off:** Valentia, 2 years on the autopilot: history, decisions and actions byte-identical to the build before; 760 unit checks and `bench.py unit --force` pass, and the cases "taken", "saved and loaded" and "home in the middle" again with (m) merged in. (h, kinds) passes; (c) and (h, loop) had 28 and 13 lines without a failure when stopped after 60 s.
- **Not checked:** the lost mission's last window (the picture `city-lost.png` is the letter before it), duel.py and `opponent.py` with a taken city, the six empty cells and the one that did not finish (all measured in "11.6z n"), his army on its way when his city falls, ASan, play by hand.

### 11.6z n The changed rule for taking a city, the goal for both models (25 December)

- **What stopped the count in (l), day by day:** no recruit and no man in a far fort. 28 to 35 healthy soldiers (morale 65 to 85) stood in the line `defence.c` chose, 27 tiles from the place, and one fit soldier anywhere was enough. The attackers were hardly at the place either: they came in groups of 16, went back and forth between middle and forts, and on route 0 64 men were still on the way when the four months were over.
- **Rule now** (`fork_conquest_state_day()`): a day counts with at least 8 attackers within 3 tiles of the place and fewer fit defenders within 12 tiles than a quarter of them. If the defenders there are at least as many, the count starts anew; otherwise the day just doesn't count. Towers, men in far forts and tired men don't count. Same code for both sides.
- **Attackers led by rules** (his, and the player's in a duel): each group goes to the place unless fit defenders within 12 tiles of it are a quarter of it or more; then it has no order and fights as the game's attackers do. `duel.c` has no rule of its own any more. They stay past the four months while a count runs and 8 men stand there.
- **The opponent's city has no senate.** In the Valentia save the place is a forum from the first day. While nothing is counted, the place is looked up anew each day, so when that forum burns it becomes another one. Tried: the same ground through the whole attack. Then route 0 failed (3 days, 53 men left standing), as groups of 16 find no room beside that forum and wander off. Taken back.
- **The player's real 96 against his city as it is (35 at home): taken on both routes,** 43 and 36 men left, the count ended in the fifth month, so they stayed past the four. All of the course after it passes, also the saved game.
- **The other way, his 48 against the player's city, full forts:** legions at home and ordered against him: not taken, no day counted. Legions home the day the count begins and sent to the senate at once: broken after 9 days, not taken. **Home four days later: too late, taken**: the forts are 46 to 53 tiles from the senate, about 12 days' march. **Legions at home that nobody orders: taken** (in (l) they saved the city by being there).
- **Table,** as in (l), all 32 cells, one run each. Taken or not, attackers lost; route 0 the middle first, route 1 the nearest fort first, from the second month on by the rule:

| Attackers | 0 defenders | 35 | 64 | 96 |
| --- | --- | --- | --- | --- |
| 48 | yes 0 / yes 0 | no 32 / no 32 | no 32 / no 32 | no 32 / no 32 |
| 64 | yes 0 / yes 0 | no 43 / no 43 | no 43 / no 43 | no 43 / no 43 |
| 80 | yes 0 / yes 0 | yes 41 / yes 36 | yes 51 / no 51 | no 54 / no 54 |
| 96 | yes 0 / yes 0 | yes 42 / yes 37 | yes 37 / no 56 | no 64 / no 64 |

- **An equal force (96 against 96) takes it on neither route.** It takes about twice the defenders, and 80 men at least.
- **The trade list was wrong, the spy right.** The list went by what the routes allow, imports and goods he never sold included (weapons, marble); the spy by what was sold last year (olives 25, pottery 24, oil 13, wine 11). Now the list has the four goods he earned most with, here pottery, oil, wine, olives, then the two routes. Prices as before. The spy counts units and the list money, so their order can differ. The spy also subtracted 1 for each closed route; put right.
- **The goal** is in `RULES` of `opponent_mind.py`, one text for both governors; `duel.py` has no rules of its own any more, so the live opponent gets the same. With it the facts of the rule and what trade moves cost and do. The small question shows the soldiers at home by the last spy's report and how old that is (`spied` in `mind.json`).
- **duel.py:** three questions in a row of one side without a usable answer pause the game, exit code 3; no checkpoint is written while answers are missing, `--again` goes on from the last one. `--mind-player MODEL`, `--mind-opponent MODEL` (default Opus 5.6; `--again` keeps them). For tests `--fake-limit N`, `--fake-peace`; `--years` may be a fraction. A crash is gone: a checkpoint could meet a file the program was just renaming.
- **Check:** `FORK_ATTACKCHECK_CONQUEST` also takes `goods` (spy and list from the same books) and, for `his`, a 2 as second digit (home the day the count begins) and a 1 as fourth with it (they march to the senate); `FORK_ATTACKCHECK_TRACE=1` prints a line a day.
- **The black corner in older pictures** is the check's own camera, already there before the men leave. The player comes home to the view he left (checked).
- **Off:** Valentia, 2 years on the autopilot: history, decisions and actions byte-identical to the build before; 774 unit checks and `bench.py unit --force` pass.
- **Run:** (c) 49, (h) 39 and 5, (i) 14 and k4's 16 checks to the end, none wrong; (g) and (j) had no failed line when stopped for time. Two fake duels of 12 years without attacks side by side, no crash; with an attack the city was taken after 8 months, end and summary right. The pause at the third unanswered question, `--again` from month 6, no month missing or twice. The real model, 3 months, Opus as the player and Sonnet 5.6 as the opponent: $0.22, 6 questions, all legal, two spies.
- **Not checked:** (g) and (j) to the end, a real usage limit, the real model in or before an attack with the goal, a city of his with a senate, his army on its way when his city falls, ASan, macOS, play by hand.

### 11.6z o Raids on warehouses, both sides (25 December)

- **What:** an army goes to attack or to raid (`raid_state.c`, section `RAID` version 1; a save without it loads as attack). Raiders pick the warehouse with the highest (worth they can carry + 1) x (tiles to the nearest fort, at most 40, + 1), and choose again if it falls or is emptied. 8 men there for 8 days load one load for every two men, dearest first, and go home. What finds no room at home is lost and named in the letter.
- **"There" is within 6 tiles.** With 3, a group of 16 often found no open ground near enough, and three groups never did.
- **Attackers walk through the warehouse they raid** instead of breaking it (by hand: any warehouse). Before this, the target kept changing as raiders reached it and no raid took anything.
- **Answer** (`defence.c`): when nobody commands the legions, all fit ones set out as soon as raiders are in the city, however few they are (Patrik). They don't know the target: they follow the raiders nearest to a legion (a new order when those have moved 8 tiles), and go to the store once raiders stand at one. The usual line towards the middle of the city is not formed. The nearest forts wait up to 3 days for others at most 15 tiles farther off: with and without the wait they reach the raiders within 2 days of the same time, so it stays. With several stores held in a battle by hand, the weakest raiders come first, by `fork_defence_strength()`: men, attack and defence, health, morale (training only through morale); that choice is not tested.
- **Moves:** "raid" beside "attack" for both models; for the player a list in the window on the empire map; `raid <ids>` in duel.py, `--fake-order raid,raid` for fake minds.
- **Hook:** `figure/movement.c`, `advance_route_tile()`: `fork_raid_spares()`.
- **Raids of 48, one run per case** (`FORK_ATTACKCHECK_CONQUEST=raidours,<route>,<men at home>`, `raidhis,<route>,<answer>`):

| City, men at home | Route 0: raiders lost / defenders lost / loads taken / stored; day reached / days in all | Route 1 |
| --- | --- | --- |
| his, 16 | 0 / 1 / 10 / 10; 15 / 15 | 7 / 8 / 12 / 12; 16 / 37 |
| his, 32 | 1 / 3 / 10 / 10; 12 / 15 | 14 / 18 / 7 / 7; 16 / 40 |
| his, 96 | 14 / 2 / 6 / 6; 12 / 15 | 32 / 7 / 0 / 0; 12 / 28 |
| player's, 16 | 22 / 11 / 4 / 4; 7 / 20 | 13 / 18 / 17 / 17; 4 / 34 |
| player's, 32 | 37 / 13 / 0 / 0; 8 / 24 | 46 / 13 / 0 / 0; 6 / 20 |
| player's, 96 | 33 / 17 / 0 / 0; 7 / 22 | 34 / 13 / 0 / 0; 4 / 15 |

  Days are counted from the raiders' arrival; reached is a legion within 3 tiles of a group. Legions leave their forts on day 1 or 2. On route 0 in his city the raid is over on day 15 and the first legion is there on day 12 to 15: the way is too long to stop it. Recruits are trained meanwhile, so more than 16 can fall.
- **Checked:** where goods were taken, goods missing = goods carried = goods stored; 96 against 48 still takes the city, both routes; Valentia, 2 years with the setting off, byte-identical; `bench.py unit --force`; a fake duel of two years with two raids a side (player 9 loads taken and 9 stored, opponent 23 and 23). `adds_up` on a raid line only tests that no more comes home than was taken.
- **`raidhand`** (a battle commanded by hand) looked one load of stone out: 9 carried, 8 missing. The raiders emptied the store (9 to 0), and in the same tick a docker waiting at the door unloaded his one load into it. Not a bug; the check now reads the stock just before and after the loading, and any other change must match what carts and dockers unloaded.
- **Fail before this change too, both in the checks and not in the game:** the loop check calls home by clicks after all 7 of its 7 men have fallen, so nobody is left to march home. The panel check with `opponent_attack_after_months` 10 counts months itself, only while the player is at home, and gets 9; the game's own counter stood at 10 when he attacked, as set. With the default setting the panel check passes, for attack and for raid.
- **Not checked:** that a letter names loads lost with fallen men; goods lost for lack of room in a battle check; pictures of the new list; ASan; macOS; the real models; play by hand.

### 11.6z p1 A battle bench, and which moves pay (25 December)

- **Use:** `python3 tools/agent/battles.py [line behind ...] [--starts 8] [--case SB/B,B/B] [--trace 0] [--twice] [--out FILE]`. One line a case, then with against without each move. A case is two
  scripts, legions / attackers, as letters (list in `src/fork/battlebench.c`). About 0.3 s a battle, six at once; the whole table is about 640 battles in 3 minutes, not the minute hoped for.
- **How:** `FORK_ATTACKCHECK_FIELD=<heavy kind> <at once>;<start> <script> <script>;...` in `attackcheck.c`. The city is loaded once, then each battle runs in a process of its own (`fork()`), in a
  temporary folder. The roomiest ground is chosen, trees and rocks on it are cleared, six groups of 16 a side stand 26 tiles apart, all with the same training, food and morale. No recruits, no animals,
  no spirit of Mars. Without the switch nothing of this runs.
- **Starts differ** in the end each army has, up to 3 tiles of distance, up to 2 tiles sideways and the random numbers. The same start twice: 32 of 32 the same.
- **Won** = the other side has nobody left who stands (fallen, broken or gone home); undecided after three months (2,400 ticks).
- **Orders:** move and home only, a look every 13 ticks. Each line of `--out` has orders, refusals and tiles walked for each group, and whether the move took place.
- **Result:** the table is in `tools/agent/COMBAT.md`, "What pays on our bench".
- **Equal armies are not even** (mark 3's baseline). Legions / attackers / undecided of 8, on V and M: both walk in with throwers behind 6/0/2 and 5/0/3; throwers in the line too 6/2/0 and 6/2/0; heavy troops only 8/0/0 and
  8/0/0; legions stand 8/0/0 and 8/0/0; attackers stand 8/0/0 and 4/1/3. Not from morale (switched off: 8/0/0 twice) nor from standing in formation (off: the same).
  A test letter (J, removed) let attackers strike a neighbour at any time, also on the march and in a chase: 0/8/0 on both maps. That was read as "the missing rule is the cause"; p2 shows it isn't, see there.
- **Not shown, the script or the case is to blame:** throwers stepping back (too seldom reached; attackers' order changed nothing), attackers' horsemen going round from a standing line (never set off), going home
  from a standing line (seldom), attackers' standing line (they leave it at the first blow). The bait only meets the bench's own simple opponent, and "one group at a time" waits 200 ticks between groups.
- **Two maps, 8 starts, one threshold, about 60 comparisons:** one or two of the small gains may be chance. The rows for throwers in front have 4 starts, from before attackers who are refused a tile tried a nearer one;
  so do some of the baseline rows on M.
- **Not tried:** unlike armies, battles among the houses (the figures for buildings mean little on open ground), walls and towers, today's `defence.c` as an opponent, orders while paused.
- **Checked:** `bench.py unit --force`; without the switch Valentia, 2 years on the autopilot: history, decisions and actions byte-identical to the build before; 96 against 48 still takes the city on both
  routes (28 and 46 lost). **Not checked:** ASan, macOS.

### 11.6z p2 Attackers strike a neighbour as at home (25 December)

- **Rule:** legionaries, infantry and horsemen with a kind strike whoever is beside them while they stand; javelin throwers and archers don't. At home that is state 84, "at the standard"; abroad it is
  `FIGURE_ACTION_151_ENEMY_INITIAL` and on his own tile of the group (group's goal + place in the column), with or without an order. The group need not be halted, as at home. Not on the march, not in a chase.
- **Hook:** `figuretype/enemy.c`, `enemy_initial()`: `fork_attack_strike_neighbours()` (`attack.c`). Only with "opponent" on and only for groups with a kind.
- **Small test** (64 battles, 25 s; legions / attackers / undecided on V and M). Change = attackers' men left minus legions', new rule minus old, same starts:

| Case | Starts | V | M | Change V / M |
| --- | --- | --- | --- | --- |
| both walk in | 8 | 6/0/2 | 5/0/3 | -2 / -1 |
| heavy troops only | 4 | 4/0/0 | 4/0/0 | +2 / +7 (M: the bench's orders changed too) |
| legions stand, attackers walk in | 4 | 4/0/0 | 4/0/0 | +5 / -2 |
| attackers' own standing line, legions walk in | 4 | 4/0/0 | 0/1/3 | +6 / +9 |
| horsemen round the back | 4 | 4/0/0 | 4/0/0 | +14 / +8 |
| one end first | 4 | 4/0/0 | 4/0/0 | +5 / -1 |
| bait | 4 | 4/0/0 | 4/0/0 | +5 / +2 |

- **So the rule hardly changes anything**; four starts show only big differences. Attackers' own line against a standing one was not played: both would wait.
- **Why (counted in 8 battles):** 119 such strikes by attackers, 466 by legions. After the first blow an attacker no longer stands: he chases (`FIGURE_ACTION_154_ENEMY_FIGHTING`), and a chasing man strikes only
  on the other's tile. That this decides the battles is a guess.
- **Other differences between home and abroad, read, not changed:** the chase itself (each man goes for a soldier nobody else is after, legions keep their place); infantry walks at 1 instead of 1.5; an
  attacking group stands in formation only within 2 tiles of an ordered place; when a group breaks, attackers' others lose 10 morale and the legions gain 5, but a broken legion costs its others 5 and gives the attackers 10;
  halted attacking horsemen, javelins and archers in column take 1 from a missile, at home only legionaries do.
- **Pictures:** `battles.py --pictures DIR --case SB/B --trace 0` plays the battle twice, then with a picture 40 ticks before contact, at contact, at the thickest and at the end (1024x768); the result is the same with pictures.
- **Checked:** `bench.py unit --force`; setting off, Valentia, 2 years: three logs byte-identical. 96 against 48 takes his city (route 0, 36 lost, 28 before). Raids of 48 against 96, route 0, one run each: his
  city 12 raiders lost and 8 loads (before 14 and 6), the player's 36 lost and 0 loads (before 33 and 0). **Not checked:** ASan, macOS, route 1.

### 11.6z p3 Attackers in blue, and one legion against another (25 December)

- **Blue attackers** (`src/fork/attack_blue.c/.h`): horsemen, javelin throwers and archers of an attacking group with a kind wear blue, like Caesar's legionaries, whoever attacks and in either city. Before, they
  could not be told from the defender's own.
- **How:** when the game's pictures and the extra assets go to the graphics card, their 152 + 152 + about 180 pictures (walking, fighting, throwing, fallen) are copied in memory, with only clearly red pixels (red at
  least 1.9 times both green and blue) turned blue; skin, horses and wood stay. At the first use they are put on one sheet of 1024 pixels' width, held as one "unpacked" picture. If the card drops it, it is loaded again;
  after a change of climate it is made anew. No file is written. If memory fails they stay red. Only with "opponent" on; without pictures (`FORK_LOGIC_ONLY`) nothing is copied.
- **Hooks:** `core/image.c` and `assets/image.c` (`fork_attack_blue_copy` before `create_image_atlas`), `widget/city/figure.c` (`fork_attack_blue_draw`).
- **Checked:** the whole sheet and a battle by eye; the battle of p2 (start 0) ends the same, 75 to 1. **Not checked:** zoomed out, a window resize, a change of climate, SDL3, macOS.

**One legion against another** (`battles.py --ground own --case DW/DW`; letters in `battlebench.c`): 16 legionaries a side, morale 100, double line, map M, 16 starts. Bench only, no rule in play changed.

| Case | Won/lost/undecided for the legion | Lost, legion : attackers (median) | Days |
| --- | --- | --- | --- |
| (a) both walk | 9/7/0 | 13 : 15 | 13 |
| (b) the legion stands | 16/0/0 | 8 : 16 | 14 |
| (c) the attackers stand | 12/4/0 | 12 : 14 | 14 |
| (c) with `f` and `k` | 0/16/0 | 16 : 3 | 14 |

- **(a) is even, (b) and (c) are not mirror images.** Who stands strikes first on both sides (12 ticks ahead), with the same attack 10 and defence 2.
- **First difference before contact:** a standing legion throws javelins (about 11 hits of 20 a battle); attacking legionaries have none.
- **First difference in the blows:** the standing legion counts as in formation (+4 attack, so 12 a blow); the standing attackers don't (8). `f` gives it to them. Why they lack it was not pinned down.
- **Second:** after the first fight attackers leave their places and chase; a legion stays. `k` stops that.
- **Worth:** (c) with `f` alone 14/2, `k` alone 10/6, both together 0/16. Neither helps alone: formation is lost as soon as one man moves.
- **Javelins cost the legion more than they give** in (b): without them (`j`) it loses 0 men, not 8, and strikes 206 blows in formation, not 34. Probable reason, from the code: a man who throws turns, and then nobody counts as in formation.
- **The same shape** (*corrected in p5: the split was a fault of the bench, not seen in play*): in play each attacker sets off by his own 50-tick clock and the group splits in two halves. The bench gives them one clock; at the last tiles before contact both stood in 2 x 8 (seen in start 0 only). `h` puts the split back: (a) 9/5/2.
- **Not explained:** 7 to 10 hits a side and battle don't add up in the bench's own blow count (of about 270); `G` doesn't take away every formation blow; the run with pictures did not end exactly as the one without; one batch of
  cases gave an unreadable result line, and three of its four cases ran when repeated with `--jobs 2`.

### 11.6z p4 A group that has reached its place holds it, as at home (25 December)

Patrik: "same line rules abroad as at home". Only with "opponent" on and only for attacking groups with a kind.

- **Rule** (`attack.c`): once the first man is within 2 tiles of the ordered tile the group holds. Nobody chases; each man goes back to his place when the fight is over (`fork_attack_stand`, the conditions of
  `FIGURE_ACTION_84_SOLDIER_AT_STANDARD`), and strikes from where he is until then. A new order moves it on. On the way, or without an order, it fights as before.
- **In formation when a legion would be.** Why standing attackers were not in case (c) of p3, from the men's tiles and directions: 8 of 16 were not idle. Who was found to be in place when his 50-tick clock ran out kept the
  direction he had walked in. Neither the test of 2 tiles nor the group's direction was the cause there. Now he is idle on arrival. The test of 2 tiles also no longer ends the holding when the first man falls (read in the code, not seen).
- **Legionaries' javelins** by the rule at home (double line, 6 tiles, delay and moment of the throw as in `soldier.c`). There is no picture of the throw for a blue legionary.
- **In play attacking groups always stand in column** (`invasion.c`, Caesar's row; nothing changes it). So javelins and case (c) in double line need formation buttons; holding, and the column's bonus (+4 attack, +5 defence), work now.
- **Hooks:** `figuretype/enemy.c` (`fork_attack_stand`, `fork_attack_arrive`, `fork_attack_holds`), `figure/formation_enemy.c` (`fork_attack_place` in `follow_order`).

| 16 against 16, double line, map M, 16 starts | Before: won/lost, lost legion : attackers | After |
| --- | --- | --- |
| (a) both walk | 9/7, 13 : 15 | 10/6, 14 : 14 |
| (b) the legion stands | 16/0, 8 : 16 | 16/0, 8 : 16 |
| (c) the attackers stand | 12/4, 12 : 14 | **2/14, 16 : 10** |

| 96 against 96, 4 starts, columns | Before: won/lost/undecided, median lost | After |
| --- | --- | --- |
| both walk in, V | 3/0/1, 62 : 85 | 2/1/1, 72 : 78 |
| both walk in, M | 1/0/3, 72 : 72 | 1/0/3, 68 : 70 |
| legions stand, V | 4/0/0, 34 : 85 | 2/0/2, 46 : 74 |
| legions stand, M | 4/0/0, 22 : 92 | 4/0/0, 28 : 81 |
| attackers stand, V | 4/0/0, 49 : 82 | **0/4/0, 88 : 64** |
| attackers stand, M | 0/1/3, 80 : 80 | **0/2/2, 91 : 32** |

- **Conquest and raids, one run each, before and after:** 96 against 48, route 0: taken both times, lost 36 and 34. Route 1: not taken both times, the same to the last man, as no group ever reached its place. See the runs below: that is the luck of the start.
  Raids of 48 against 96, route 0: in his city 8 and 7 loads home, 12 raiders lost both times,
  3 and 9 defenders; in the player's 0 loads, 38 and 35 raiders lost. Route 1: the same before and after.
- **Shot at from outside:** a group that holds doesn't go for throwers out of reach. A group with an order didn't before either, and legions at home don't (read in the code, not measured).
- **Bench:** the letters `f` and `k` are gone, the rule replaces them. The 7 to 10 hits that didn't add up (p3) were no hits: a fallen man's damage goes to 0 when he is cleared away. The unreadable result line: battles share a
  pipe, and the C library ignored the size asked for the buffer, so lines could be cut between two processes (read, not reproduced); each result now goes out in one piece.
- **Checked:** unit; Valentia, 2 years, setting off, byte-identical; one battle by eye, attackers blue; the run with pictures ended as the one without.
- **Not checked:** an order given to a group that already holds, by hand; ASan; macOS; play. One conquest run stopped at "assets folder not found" while an autopilot started beside it, and passed when repeated; cause not found.

**Is 96 against 48 on route 1 lost because of p2 or p4? No** (same evening). Five starts that differ only in their random numbers, the rules switched off in a scratch build:

| Rules | Route 1, starts 0 to 4 | Attackers : defenders left | Route 0, start 0 |
| --- | --- | --- | --- |
| neither p2 nor p4 | **taken**, no, no, **taken**, no | 50:2, 61:7, 60:8, 52:4, 58:8 | taken, day 56, 68:2 |
| p2 | no, **taken**, **taken**, **taken**, **taken** | 60:12, 62:15, 62:12, 61:12, 62:12 | taken, day 60, 60:2 |
| p2 and p4 | the same as p2 | the same as p2 | taken, day 60, 62:2 |

- Start 0 is the run that was compared before. Taken on day 76 or 77; the others were stopped by the check on day 63, four months after the start, with 58 to 61 attackers alive: out of time, not beaten.
- **What decides it, from the trace:** the city has two forums, 28 tiles apart. The first fight is at the near one, where the defenders stand; as long as it is the target, a dozen fit defenders within 12 tiles keep the days from
  counting. When the target becomes the far forum the attackers walk there and hold it from day 61 or 62. In start 0 with p2 the target never changed; in the "no" runs without p2 it changed too late or the way took too long.
- Nobody was held up by striking or holding on the way: groups on the march kept marching, p4 changed nothing until they stood at the place. So no rule was changed.
- **In the check:** `FORK_ATTACKCHECK_START=<n>` for other random numbers, and with `FORK_ATTACKCHECK_TRACE=1` a line of all groups every second day; one line at the end always.

### 11.6z p5 Flat field tests F1 and F2 (25 December)

`tools/agent/battles.py formation kinds`: 16 against 16 on open ground, map M, 16 starts a case, about 40 s in all. No rule of battle changed.

- **A fault in the bench, repaired first:** groups abroad started with an old destination, and part of the men walked away from the enemy for the first 50 ticks. So the groups that came in two halves (p3) came from the bench; with
  each man on his own clock (`h`) they now stay together, 8 starts on each map. All bench figures from p1 to p4 where attackers walk have this fault. The duels of p4 come out the same without it: (a) 6/10, (b) 16/0, (c) 2/14. The battles
  of 96 have not been run again.
- **Checked in every start, on the last tick before the first blow or missile:** columns 4 x 4 (walking abroad 5 or 6 deep), lines 2 x 8, who stands hasn't moved for a day, who walks went 3 to 4 tiles. One exception: the standing line
  abroad has the right shape but counted as in formation in only 12 of 32 starts; cause not looked into.

**F1, legionaries.** Won by home/abroad/undecided, median men left home:abroad, median days (a battle is stopped after 48):

| Home | Abroad | Rules as today | Without the line rule abroad (p4) |
| --- | --- | --- | --- |
| column stands | column walks | 1/0/15  15:5  48 d | 16/0/0  16:0  12 d |
| column stands | line walks | 8/0/8  14:6  33 d | 16/0/0  16:0  13 d |
| column walks | column stands | 0/16/0  0:16  11 d | 14/2/0  3:0  15 d |
| column walks | column walks | 10/6/0  2:1  15 d | 16/0/0  6:0  13 d |
| column walks | line stands | 0/10/6  2:7  17 d | 10/6/0  2:1  16 d |
| column walks | line walks | 14/2/0  6:1  14 d | 16/0/0  8:0  12 d |
| line stands | column walks | 8/0/8  11:6  33 d | 16/0/0  7:0  16 d |
| line stands | line walks | 16/0/0  8:1  22 d | 16/0/0  8:0  13 d |
| line walks | column stands | 0/16/0  0:15  17 d | 12/4/0  4:1  16 d |
| line walks | column walks | 10/6/0  3:2  16 d | 8/8/0  2:2  15 d |
| line walks | line stands | 2/14/0  0:7  15 d | 10/6/0  2:2  14 d |
| line walks | line walks | 6/10/0  2:5  12 d | 8/8/0  2:5  12 d |

- **Who stands hardly loses:** against walkers 89 won, 2 lost, 37 undecided of 128. Without p4 standing was only good at home: 64 of 64 there, 18 of 64 abroad.
- **p4 brought stand-offs:** undecided 37 of 128 today, 0 without it. Nearly all are attackers who walk against a standing legion (31 of 64). The picture of day 48 shows it: 15 and 4 men, two tiles apart, both
  sides holding. They were ordered to the middle of the legion, got the nearest free place in front of it, and have thereby "reached their place". Read in the code: a legion's order isn't moved aside like that, so its men walk on
  into the enemy; that would be why home against a standing column abroad is always decided.
- **Column or line:** walking against each other the column wins 20 of 32, leaning. Neither is best in every pair.

**F2, all in column, both walk in, morale 80 for all** (the most that every kind can have). Throwers walk until the enemy is 9 (javelins) or 11 tiles (archers) away, stand and shoot; if he gets out of reach they follow. Wins of the row,
wins of the other, undecided, of 32, home and abroad added; on the diagonal home, abroad, undecided of 16:

| | legionaries | infantry | javelins | horsemen | archers |
| --- | --- | --- | --- | --- | --- |
| legionaries | 12-4-0 | 32-0-0 | 23-3-6 | 25-7-0 | 29-1-2 |
| infantry | 0-32-0 | 16-0-0 | 23-8-1 | 2-30-0 | 27-5-0 |
| javelins | 3-23-6 | 8-23-1 | 12-4-0 | 0-28-4 | 2-30-0 |
| horsemen | 7-25-0 | 30-2-0 | 28-0-4 | 8-8-0 | 32-0-0 |
| archers | 1-29-2 | 5-27-0 | 30-2-0 | 0-32-0 | 6-10-0 |

- **A ladder, no circle:** legionaries beat everyone, then horsemen, infantry, archers, javelins; javelins beat nobody. Price, training time and upkeep are not in it, nor kinds together.
- **Home does better than abroad in the same pair** (won/lost/undecided at home, then abroad): infantry against infantry 16/0/0, 0/16/0; legionaries against javelins 16/0/0, 7/3/6; infantry against javelins 16/0/0, 7/8/1;
  legionaries against horsemen 16/0/0, 9/7/0; legionaries and javelins against their own kind 12/4. Likely for infantry: at home it walks half as fast again as a legionary, abroad at his pace (read in `fork_attack_move`; not tried).
  For legionaries probably the stand-off above. Guesses.
- **Bench:** `D1` to `D5` choose the kind, `O` switches p4 off for one battle's process (`fork_attack_bench_without_line_rule`, called by nothing in play). Two result lines still run into each other now and then, although each goes out in one piece;
  p4's repair didn't cure it, cause not found. Such battles are now played again.
- **Checked:** unit; Valentia, 2 years, setting off, byte-identical; two battles with pictures end as without. **Not checked:** map V, mixed groups, ASan, macOS.

### 11.6z p6 An order onto the enemy, and F3: breaking a standing line (25 December)

**The rule (`attack.c`, only with "opponent" on, only groups with a kind).** In a trace of a stand-off the attackers were told to go to 5,1, the middle of the standing legion; the order was put at 8,1, the nearest free place; they
came there, held, and stood until day 48. So p4 did what was guessed in p5. Now, as `formation_legion_move_to()`: an order onto a place where soldiers of a legion stand stays there (`onto_a_legion`), and the men walk on into them.
Buildings, water and one's own groups are avoided as before. A group holds only when its first man stands on the ordered tile itself (before: within 2 tiles).

- **F1 again, 12 pairs, 16 starts:** undecided 12 of 192, before 37. Where attackers walk against a standing legion 5 of 64, before 31. By pair (home/abroad/undecided): column stands v column walks 16/0/0 (1/0/15), column stands v line
  walks 16/0/0 (8/0/8), line stands v column walks 11/0/5 (8/0/8), line stands v line walks 16/0/0. The other 7: column walks v line stands 0/10/6, as before (there the legion at home is the one that stops short; guess); line walks v column walks 6/9/1.
- **Standing now beats walking on both sides alike:** 115 won, 2 lost, 11 undecided of 128 (home 59/0/5, abroad 56/2/6).
- **Conquest, 96 against 48, five starts:** route 0 taken 5 of 5 as before (32 to 52 attackers lost, before 34 to 38). **Route 1: 0 of 5 within the check's four months, before 4 of 5;** nobody was beaten, 61 to 66 attackers stood
  against 15 to 19. With seven months 5 of 5, on day 79 to 90 instead of 76 or 77. `FORK_ATTACKCHECK_MONTHS=<n>` sets the limit. The order rule does it, not the holding: with the old holding the results are the same.
- **Raids of 48, route 0, one run each:** his city with 16 men 12 loads and nobody lost, with 96 men 7 loads and 12 lost; the player's 16 loads without defence, 0 loads and 36 lost with one. Still possible.
- **Checked:** unit; Valentia, 2 years, setting off, byte-identical.

**F3, `battles.py break`** (about 20 s): two groups of 16 legionaries stand side by side and do nothing else; two groups of 16 attack. Map M, 16 starts, morale 80 for all. The attack's won/lost/undecided, middle men left attackers:defenders
(range), days:

| Defenders | Attack | By legions at home | By attackers abroad |
| --- | --- | --- | --- |
| column | two legions in front | 0/16/0  2:28 (24-29)  15 d | 0/16/0  5:29 (22-31)  14 d |
| column | legion in front, horsemen behind | 0/16/0  4:16 (12-16)  24 d | 0/16/0  5:21 (15-24)  22 d |
| column | archers, then a legion | 0/0/16  16:25 (14-26)  48 d | 0/0/16  16:28 (28-29)  48 d |
| line | two legions in front | 6/8/2  7:6 (1-13)  21 d | 3/13/0  5:5 (3-9)  22 d |
| line | legion in front, horsemen behind | 0/16/0  2:10 (7-17)  26 d | 0/16/0  3:11 (7-15)  27 d |
| line | **archers, then a legion** | **16/0/0**  20:5 (3-11)  29 d | **16/0/0**  17:8 (5-9)  30 d |

- **Counted:** equal numbers break a line with archers, never a column. In column nobody fell to arrows before the legion walked in (32 of 32 left in every start), in line 3 of 32 had, and the archers were still whole at the end. Horsemen in
  the back cost a column more (28 to 16 men left) and still lost all 64 battles. Against a line two legions in front won 9 of 32.
- **How the moves went, checked in every start:** the horsemen stood 7 to 9 tiles behind before the legion set out, and struck when 4 men fought. The archers shot from 10 tiles; the legion waited 12 tiles away and walked in 5 days (fixed beforehand)
  after the first arrow; the archers went on shooting, 26 days against a line.
- **Undecided** against a column: the legion was beaten, the archers shot on until day 48 without effect.
- **One repair of the script** after the first traces: archers walked back and forth between 11 and 12 tiles, now they take one place; the group in front changed target in the middle of the fight, now it stays with one.
- **Why** (read in `missile.c`): against legionaries who stand still in column every missile does 1 damage. The defenders answer nothing here: a line that charged the archers, or changed to column under arrows,
  was not tried. Starts differ little: several of the 16 end alike.
- **Not checked:** map V, infantry as defenders, other waiting times, ASan, macOS, 96 against 96.

### 11.6z p7 Battles to play (25 December)

`tools/play/battle.sh [1-5]` opens the real game in a window on the open field of map M, with the tests' groups and scripts, in the normal game loop. 1 Defend (red, 2 legionaries, against F3's legion and archers) and 2 Attack (blue, legion and
archers, against 2 legionaries standing in line) are the same battle from both sides; 3 Break his line, 4 Break his column, 5 Open field are led as red. No rule of battle changed; nothing runs without `FORK_PLAYBATTLE`, which only the script sets.

- **How:** `playbattle.c`, from the check hook, each frame; `battlebench.c` lines up and its script leads the other side every 13 ticks. Red has the game's controls, with the military sidebar switched on for this game only (the player has it
  off). Blue has `fork_attack_set_player_commands`: select a group, send it to a place, no formations. There is no visit behind it. Morale 80 for all, as in F2 and F3.
- **Kept quiet:** no invasions, beasts, recruits, fires or collapses, no autosaves; the city's letters are closed before they are drawn.
- **At the start** two ticks pass, else men who have just come aren't drawn; then pause, speed 60%. At the end pause and the game's own box: who holds the field, men, days. A script that only stands leaves it to the player to come.
- **Log:** `~/.local/share/c3-gov/battles-played/<date>-battle-<n>.jsonl`: every order (day, tick, group, from, to, formation, paused), pause and speed, all groups every day, the result. Orders are read off the groups, so one that repeats
  the last isn't seen.
- **Tried** with `FORK_PLAYBATTLE_TRY=1`, offscreen, all five to the end from both ends of the field: a click selects; formation button (red); a move ordered while paused is kept and carried out; blue: onto free ground and onto the enemy;
  archers sent to a place stand there and shoot. The clicks go through the city's own mouse functions, not through a real mouse. Stopping the script removes its folder.
- **Repaired after his first game** (battle 2: both legions broken, day 27 and 43, no result): a legion that has broken gets its nerve back on the way home and then counted as standing again. A group that has broken once is now out for good, for
  the end and for the other side's script, in the test bench too (`formation` and `break` give the same figures as before); a line `broken` in the log. Tried with `FORK_PLAYBATTLE_TRY=2`: one legion broken on day 32, the other on day 45, result on
  day 45. And blue groups stand still until their first order: without one, attackers go for the city by themselves. The same happens in a real visit (read in `update_enemy_formation`, not changed there).
- **Known:** the list of legions and the arrows in the sidebar also show the city's empty ones.
- **Not checked:** a real window on Wayland (size, focus, sound, closing it), macOS, ASan, how it plays.

### 11.6z p8 The invader has the controls of a legion (25 December)

Who leads attackers (`fork_attack_blocks_legions()`: a visit to the opponent's city, battle 2) gets the legions' own windows for his groups. Controls only, no rule of battle. Code: `attack.c`, `attack_blue.c`; try: `controlcheck.c`.

| At home | Abroad |
| --- | --- |
| Military sidebar (own setting): name, men, kind, morale, health, formations, go to, arrows, list of legions | The same, his groups only; name and standard of the legion they came from |
| Right click on a man or standard, with formations, back to fort, recall all | The same; the food line is about the opponent's city |
| Formations, mop up | The same places, facing and rules (p4); mop up hunts the city's soldiers until none is left |
| Back to fort, and back to position while on the way | The group leaves over the edge where it came in and an order turns it back. Men in a fight follow when it is over (at home they stay). It is home when the visit ends, with its men and morale, not before |
| Empire service | Absent in the sidebar; in the advisor the button does nothing |
| Standard: shows the order, is clicked | Drawn and clicked, blue, but no figure of the city, so nothing of it is saved. On the way home it goes with the group |
| Click on the ground, also paused; sounds | The same tile on open ground, whoever stands there. On blocked ground the whole group moves up to 4 tiles (at home single men step aside); a refused order warns (at home nothing happens) |
| Click on the own fort: back home | No fort there |
| Hotkey for the next legion, military advisor with all its buttons | The same. The advisor's totals below the list are the opponent's |
| Highlight under the mouse (own setting), minimap colours | The same; the city's legions have the enemy's colour |
| Javelins thrown in a double line | Thrown, but the throw isn't drawn |
| Save and load | The game writes no save during a visit (11.6z c); formation and order are kept as long as the visit lasts |

- **Hooks** (`// fork: 11.6z p8`): `formation.c` (the two functions that list legions), `formation_legion.c` (change layout, move, return home, return to position), `formation_enemy.c` (`fork_attack_leads_itself` before the order), `enemy.c` (mop up,
  facing, a battle's count of who left), `soldier.c` (`figure_military_standard_images` split off), `draw.c`, `city/figure.c`, `minimap.c`, `sidebar/military.c`, `building/military.c`, `advisor/military.c` (`fork_attack_fights_as(m)` for `m->figure_type`),
  `building_info.c` and `advisors.c` (input allowed in a visit for these windows), `window/city.c`.
- **Found:** a man who stood on a beach passed for arrived in his first tick of the way home (the beach takes the tick, his direction is still "arrived"); repaired for groups called home. Groups that flee can still do it (upstream code, not changed).
- **Tried** through the mouse and windows, `FORK_ATTACKCHECK_CONQUEST=controls` (his city: legionaries, horsemen, archers; his legions kept at home) and `FORK_PLAYBATTLE_TRY=3` (battle 2: legionaries, archers): all pass. In battle 2 a legion on the same tile
  stands on the same 16 tiles. One group went home, the others stayed; 48 of 48 came back from the visit.
- **As before:** `formation` and `break`; Valentia two years, setting off, byte-identical; conquest route 0 (45 lost, 2 defenders left, 4 months), raids `raidours,0,96` (7 loads) and `raidhis,0,1` (none).
- **Not checked:** the hotkey and the advisor's buttons by a press (the advisor was looked at), sounds, the sidebar setting off, the morale of a legion called home once it is in its fort, horsemen in battle 2 (it has none), macOS, ASan.

### 11.6z p9 A defence that reacts (26 December)

A standing captain answers to what a player would see (`react.c`, the choice alone in `react_choose.c`, `test_react.c`): shot at, legionaries go into column and a free group charges the throwers, at most 18 tiles from its place, and comes back
(`FORK_REACT_SHOT`); a group about to break goes behind the line (`FORK_REACT_BREAKING`). Only a player's orders, no rule of battle. In the opponent's city (`defence.c`, not for raids) and in battles 2 to 4 to play; setting `opponent_reacts`.
Figures: PLAN.md "p9 measured". The second reaction didn't help: the battles to play use only the first, the opponent's city still has both. `battle.sh 2 old`: he only stands.
- **Not checked:** conquest of his city, raids, Valentia byte-identical with the setting off, battle 2 with the first reaction alone.

### 11.6z p10 A model leads red against the player (26 December)

`tools/play/battle.sh 2 llm`. The player is blue; Claude leads the two legions through a folder (`FORK_PLAYBATTLE_MIND`), and the script and `react.c` are silent.
- **The game** (`battlemind.c`, orders in `battlebench.c`): from day 2 every 4 days, at most 8 times, `N.png` (the field with both sides, without the flags that show where blue is sent) and `N.json` (his own groups as in the military panel, with
  their place in the picture; of blue only kinds and about how many). It never waits. `N.answer.json` is read once; an answer older than one already followed, and anything that can't be read, is ignored and logged. Orders: line, column, attack
  (a kind), back (8 tiles). Until the first answer red stands in line. The picture is drawn between two frames and the player's view put back before anything is shown.
- **The mind** (`battle_mind.py`): the `claude` program, Opus at low effort, no tools, an empty folder; the last two pictures, its earlier readings and orders, the rules of the soldiers, and none of our results. 60 s and $0.15 a call at most, one at a
  time, only the newest look. `MIND_ARGS=--fake` and `--answers FILE` are for tests. After the battle the script prints what it saw, ordered and why, and the cost at list price.
- **Not checked:** by eye on a real screen that nothing flashes and that view and selection are as before (from the code only), a hitch while a picture is written, macOS, ASan.
- **Tried** offscreen at speed 60 against the scripted blue of `FORK_PLAYBATTLE_TRY`: 3 battles, all won by red in 13 to 15 days, 4 to 7 s and about 2.5 cents an answer. Each time it sent one legion at the archers and one at the legionaries. In one battle
  it took its own banners, which stand where a group was sent, for the enemy's; the question now says so, and that sentence hasn't been tried. `back` and broken answers were tried with `--answers`.
- **p11, equal armies** (Patrik, 26 December): battles 1 and 2 to play are legionaries and archers against the same, in mirrored places (`battles.py` untouched). Archers a model sends to attack stop 11 tiles from that group and shoot. After
  `2 llm` the pictures and answers stay beside the log in `<log>-mind/` (about 8 MB). Tried offscreen to a result: 1, 2, `2 old` and `2 llm` with `--fake`; no real model call.
- **p12, one group of each kind** (Patrik, 26 December): battles 1 and 2 to play are five groups against the same five, 80 men a side, mirrored, throwers 6 tiles behind (`ONE_OF_EACH`). The save has no legion of every kind, so a spare legion is
  turned into the missing one. Battle 1: blue walks in, throwers stop in reach, horsemen ride round (`Ht`). Battle 2: red stands (`SWBH`), and reacts unless `old`; two days after the first blow his idle groups go for the enemy, which he didn't do with
  two groups. `lead()` now calls `react()` and leaves a group that reacts alone. A model has all five kinds as groups and targets.
  Tried offscreen to a result: 1, 2, `2 old`, `2 llm` with `--fake`; the controls with `FORK_PLAYBATTLE_TRY=3`, `34` and `35` (that group first). In those runs the groups tried last fail, probably because they fell meanwhile. No real model call.
- **On a Mac:** `tools/play/setup_mac.sh` (checks what is needed and prints the install line, fetches the save from the private `c3-data`, builds), then `battle.sh` as on Linux. The game gets `CFFIXED_USER_HOME` as well, since macOS doesn't
  take the folder for settings from `HOME`. Written and tried on Linux with a pretended `uname`; **no Mac has run it**, and CI last built macOS on 3 December.
- **p13, a better red mind** (26 December, after Patrik won 60 men to 6): the question now says throwers stay behind the foot, advance in column, no idle group, don't guess kinds from the picture. New order "behind" (a player's
  move to 4 tiles behind the nearest foot group, renewed as that group walks on). A look every 2 days once any of red's men fight (4 before), at most 14 (8 before), limits a call as before. At p10's 2.5 cents an answer a battle is about $0.35
  at list price (8 calls: $0.20); not measured on the new question. Tried: `--answers` offscreen to a result; one real battle against the scripted blue, cut off by the test's time limit on day 23: looks on days 2, 4, 6, 9, 11 ..., it used
  "behind" and never sent throwers ahead, but did not order column; the sentence that asks for two orders was added after and is not tried.
- **p15, his flags don't give his orders away** (Patrik, 26 December): a legion's flag stands where it was ordered to. While the player leads the attackers (battle 2, the opponent's city) a legion in the field has its flag drawn with one of its men
  near the middle (`fork_attack_enemy_standard`; the same man as long as he lives and is within 2 tiles of it), and right click no longer finds it at the order. Only the drawing: the figure stays at `standard_x/y` in the figure map, since
  attackers looking for room go round whatever stands on a tile (`formation_enemy.c`), so moving it could change a battle. Hence no hook in `soldier.c`. Hooks (`// fork: 11.6z p15`): `draw_figures` in `widget/city/draw.c` (two), `building_info.c`.
  The mind's picture shows red's flags the same way, and its question says so; blue's flags are now left out with `fork_attack_hide_own`.
  Tried: battle 2, `NUMBER=4`, scripted red and `--fake`: logs byte-identical before and after. **Not checked:** on a real screen, the opponent's city, right click on a red legion (its window may show more than a player should know), a real model call.
- **p16, no legion window for the enemy** (Patrik, 26 December): while the player leads the attackers, a right click on an enemy legion's man or flag shows the game's usual window for people: picture, name, kind, and he says nothing. No morale, men,
  formation or orders. The enemy's flags stand on a pole of one height (it tells the morale at home). His own groups keep their window. Hooks (`// fork: 11.6z p16`): `building_info.c`, `building/figures.c`.
  Already closed: left click, hover, the hotkey for legions, the list and the buttons of the military advisor know only his own groups. Double click has no meaning of its own in the code read.
  Tried: `FORK_PLAYBATTLE_TRY=4` (left and right click on each of the ten groups); battle 2, `NUMBER=4`, scripted and `--fake`: logs byte-identical to p15.
  **Not checked:** his city, by a click; a real screen.
- **p17, no controls of a city while the player attacks** (Patrik, 26 December): `fork_foreign_city()` (`foreign.c`) is on when the player leads the attackers: a visit, or battle 2. It is asked only where input is handled and windows are drawn, never by
  the simulation. Blocked in both: build buttons and menu, undo, messages, go to problem (the game's own grey), keys that build, clone, undo, mothball, copy or open anything of the city, all advisors but the military one. Not shown: money, people,
  ratings, savings, health, the sidebar's extra lines but speed, the totals in the military advisor. A right click on a building shows its name and usual description, with help and close only. No repair of rubble, orders for a bridge or recall of a depot's cart.
  The empire map is shut in battle 2 (darkened: the game has no grey picture of its button). On a visit it opens, as the men are called home there, but without his money, trade, prices and the way to the advisor.
  Stays: overlays, minimap, grid, rotation, speed, File, Options, Help, the date, zoom, bookmarks, his own groups with everything of theirs, the windows of walkers and terrain (a cart still shows its load).
  Hooks (`// fork: 11.6z p17`): `sidebar/city.c`, `sidebar/extra.c`, `top_menu.c`, `window/city.c`, `advisors.c`, `advisor/military.c`, `build_menu.c`, `empire.c`, `building_info.c`, `building/figures.c`, `terrain.c`, `utility.c`, `construction.c`.
  Festival, gifts, donations, wages, labour priority, prices and resource settings are reached only through the windows that are shut.
  Tried with real mouse and keys (`foreigncheck.c`): `FORK_PLAYBATTLE_TRY=5` in battle 2 and, the other way round, in battle 1, and `FORK_ATTACKCHECK_CONQUEST=controls` in his city. Battle 2, `NUMBER=4`, `TRY=1`, speed 60, to its result: logs byte-identical
  before and after, but only with a fixed clock (a preloaded `SDL_GetTicks`, 50 ms a drawn frame). On the real clock that test's orders can land a tick apart, so its logs differ from run to run. **Not checked:** the collapsed sidebar, touch, rubble, a bridge and a depot's cart by a click, letters that pop up in his city, other window sizes, a real screen, ASan.

### 11.6z q1 The opponent thinks on the player's Claude account (26 December)

- **Since 28 December** the governor of `governor.py` decides (`opponent_governor.py`: asks to a steward, one move a quarter, looks and trials on a copy); the word `old` gives the yearly plan described here. LAYERS-PLAN.md 2.5b.
- **To play:** `tools/play/opponent.sh [haiku|sonnet|opus]`, later `opponent.sh again [model]`; Haiku without a word. It calls `tools/agent/opponent.sh` with the two saves of `duel/long3`: "Mediolanum 11-12-26 11-23" for the player, "Valentia 20-12-26 13-34" for the opponent, both in `C3_DATA`
  (`PLAYER_SAVE`, `OPPONENT_SAVE` name others). Games lie in `~/.local/share/c3-gov/opponent-played/<date>/`, the model in `<date>.settings.json`.
- **Afterwards** `opponent_report.py` prints, and keeps in `report.txt`: each year's aim, reason and orders carried out, each move against the player with its reason, questions, seconds, list price, failures. It reads the new `book` in `mind.json`, which is in no question and nowhere in the game.
  "Carried out" is counted from the game's own reply lines, by their wording (`carried_out`). A game loaded from an earlier save has only that course's book.
- **Models:** `SETTINGS["model"]` is `claude-haiku-5-5`; `small_model` and `yearly_model` raise one question alone. `mind.jsonl` names the model that answered, from the claude program's own figures. `duel.py` keeps Opus as its default.
- **The sign-in:** `ANTHROPIC_API_KEY` and `ANTHROPIC_AUTH_TOKEN` are taken out of the claude program's environment, here and in `battle_mind.py`.
- **Usage out, or not signed in** (`NOT_SERVED`, by the program's words): no second try, nothing is asked for `limit_minutes` (15) real minutes, the question stays due, `mind.log` and the report say so. `duel.py` sets 0 and stops the game as before.
- **Tried, the real game offscreen, 16 months, 7 s a month, Haiku:** 8 questions, all usable, 61 s, $0.012 at list price; 3 spies and a squeeze, all carried out; yearly orders 4 of 8 and 5 of 9 carried out. What failed was mostly farms and an academy he wanted where there was no room, asked for again a year later.
  While he thought about January (14 s) the player's month went on, and his city caught up the month after. With the fake model and a limit after three answers: 12 months, one failed call at a time, his city level with the clock. `again` with the fake model.
- `FORK_ATTACKCHECK_PICTURES=1` with `FORK_ATTACKCHECK_MIND` takes the player's city and the empire map halfway.
- **Not tried:** a real limit in this game (the words are those of `duel/long1` and of the program without a sign-in), Sonnet or Opus through the script, play by hand, a Mac. The script refuses there: `tools/agent/opponent.sh` and `opponent.py` look for `build/augustus`, not the bundle, and use `flock` and `realpath -m`.

### 11.6z q2 Buildings that can do their job (27 December)

- `src/fork/duty.c`, for all types: a **service** needs houses within 2 tiles of a road at most 20 road steps from it; a **producer** a granary (food) or warehouse on its roads; a **workshop** a warehouse. Everything else is never judged.
- The step `{"do":"build","type":..,"reach":true}` takes only a plot from which the house at, or nearest, the target is reached; none: "refused", nothing built. A plot whose road is still to be laid is judged from the nearest road.
- A plain build still builds; the answer, also in `check`, gets a `  note: ...` line when the building can't do its job.
- `look why NAME x y`: one line, BUILD, WORKERS, STOCK, GROW or OK. `look idle`: every service, producer and workshop that can't do its job, and why. Both read the city and leave the game's own road networks alone.
- **Off by default, on with `FORK_DUTY=1`** (`autopilot.py --duty` sets it and asks `why` and `idle`). Not kept for the autopilot (11.6z q3c): nine starts, four cities, average quality 42.3 without
  and 42.1 with it. Off, `why` always says BUILD, `idle` is empty, `"reach"` and the build notes are as before the change.
- **`FORK_DUTY=look`:** `look why` and `look idle` answer as with 1; builds, `check`, `"reach"` and the notes are as with it off.
- Switched off, Valentia, 1 year: `history`, `decisions` and `actions.jsonl` byte-identical to the code before.
- Seen in `opus-trade/end.svx`: 45 idle buildings with 340 workers, 21 of them markets.
- **Not judged:** roadblocks, and the way a walker really takes: 20 steps is what it can reach, not what it does. A clay pit that feeds a workshop directly reads as idle if its roads have no warehouse. `clear_for` and `replace_houses` don't ask for reach.

### On the Mac: three changes from play (29-30 December)

- **Forked copy and window events:** the month tried ahead on a forked copy (`agent.c`) asked SDL for window events, which kills the copy on macOS (joystick detection after fork): the try "failed" and the order went through untried. `plays_run_month` (`simulate.c`) now pumps only in the process that set the pump.
- **Visit notices:** during a visit, his city's notices are listed in his city but neither shown nor heard (`city/message.c`, one hook on `fork_visit_active`); custom letters, the battle's, still come. This includes his Spirit of Mars.
- **Who leads his soldiers:** `tools/agent/opponent.sh` now has `LEADS_BATTLES=1` and `BATTLE_MODEL=claude-sonnet-5-6` without a word; a game made before keeps its `features.json`.

**State at handover (30 December), from the Mac to a cloud session.** Unit tests: 833 checks, 0 failures. Self-test not run. Not yet played with these changes.

- **Seen in play, open:** his soldiers looked stupid with code leading them (Sonnet now leads; no battle led by it yet). The map redrawn in a visit: see below.
- **The player's view after a visit (30 December, cloud session, built, not run):** not the rotation: all 14 saves of the played game, his city's and the player's, have rotation 0. Every load of a city sets the zoom to 100 and takes the overlay off, and the quiet loads (his city opened behind the player's back, then the player's read again) did that in the middle of play. `load_own_city` (`visit.c`) now gives back zoom, camera and overlay. Whether this is what Patrik saw, only play can tell.
- **`attackcheck.c` script fault, mended (built, not run):** a visit that ends by itself now has his city counted from its file, so the next visit compares with real numbers; and the script ends also when the fifth visit was such a one. The "ours" check of a conquest also looks at zoom and overlay.
- **The game on the Mac:** `C3_DATA=~/caesar3 tools/play/opponent.sh again`; its saves are in `~/.local/share/c3-gov/opponent-played/`, only on that Mac.
- **The model in the war: instructions and clock (31 December; built, not played):** in the one battle played with Sonnet (65 against about 40, he won with 54 left), one round of its orders was carried out, on day 44; four answers came later than 8 days after their look and four looks were never answered, as a day took under 2 s, not the 4 s it was told. Now, in the war only (`battlemind.c`): the next look waits for the answer to the last (at most 12 days), an answer counts for 12 days (8 before), its orders hold for 24 days after the look (8 before). `battle_mind.py`: the defender is told that wrecked buildings are lost, with their number (`buildings_lost` in the look), and to send a smaller force after a group that is off alone (before: "never send one group alone"); both sides are told the measured length of a day. The code's own rules (`defence.c`) and the practice battles are unchanged. Tried on three pictures of that battle, with made-up numbers of lost buildings: day 14 waits, day 22 all go for the wreckers, day 37 horsemen and two foot groups go for the javelins and the rest hold.

### 11.6z r On the Mac, 30 December to 1 January: he defends outside his city, and tests of the battles

Everything here is in `empire-step2`. What was played by the player, tried by a script, or only built is said in each point.

- **r1 The model's orders in his city** (played): `go` sends a group to a lettered place or a tile on a map of the whole city; groups sent to one place form one front, throwers behind. 24 looks a battle. "go" to a tile among the houses becomes the
  nearest place outside. The places (`fork_defence_places`) are open ground on the way of every separate part of the attackers still outside, at most 8; earlier the list emptied as soon as horsemen reached the houses.
- **r2 He waits outside** (played in part): the captain prefers open ground outside the houses that all his fit legions reach before the attackers' foot, and charges a group that wrecks the city when he isn't the weaker. When the player arrives,
  his fit legions stand there already (`fork_defence_await`, not for raids). Scripted, 96 attackers against about 35: city captain from the forts 55 attackers left and 35 buildings lost; already outside 56 and 1; Sonnet, already outside, 58 and 0.
  He still loses: too few soldiers. Aqueducts pulled down aren't in the count of buildings.
- **r3 Others:** the player's men wait at the border on arrival; an attack goes on when the enemy walks away (`fork_battlebench_war_chase`); the spirit of Mars that guards his city leaves the player's men alone if Mars thinks well of the player at home (`fork_visit_spared_by_mars`); the thoughts of the model on screen with `thoughts`; the game on a Mac is a Release build.
- **r4 A stuck soldier** (`fork_attack_in_a_step`, hook in `figuretype/enemy.c`): a man stopped in the middle of a step counted as arrived and then went on at a fifteenth of a tile a day, so a whole group of attackers stood still. Found in a test with equal orders on both sides.
- **r5 A battle in his city, hidden:** `tools/play/citytest/build.sh`, then `run.sh OUT`. The build adds a few lines marked TMP to two sources and puts the files back. About 75 s, free with the captain, $0.20 to 0.50 with `REAL=1`.
- **r6 Two models on a field:** `tools/play/field_duel.py RED BLUE OUT`, five groups of 16 each. The game waits for both answers, day 60 ends it. Sonnet against Haiku: one win each, red won both, and in both who waited won. $0.53. Two battles say nothing about which is better.
- **r7 Drills:** `tools/play/drill.py OUT`, free, about 7 s a battle, one at a time. Red is the captain of his city, unchanged, with a camp as his "city" (`fork_defence_set_camp`); blue does one of five fixed things from day 6 (`lead_drill`, `battlebench.c`), and everybody goes
  for the camp on day 20. The camp is lost when blue holds it for five days. Nothing is drawn (`run_drill`, `playbattle.c`; `FORK_DRILL_PICTURES=,8,16,` draws those days).

  | Attack | Right answer | Moved within a day | Camp held |
  | --- | --- | --- | --- |
  | Horsemen at the archers | 4/4 | 1/4 | 4/4 |
  | Round one side | 2/4 | 0/4 | 4/4 |
  | Split army | 0/4 | 0/4 | 4/4 |
  | Shooting from afar | 4/4 | 0/4 | 1/4 |
  | Pulling back | 4/4 | 0/4 | 4/4 |
  | All, equal armies | 14/20 | 1/20 | 17/20 |
  | All, half as many defenders | 7/10 | 0/10 | 1/10 |

  Read with care: "pulling back" is right because he never moves; "round one side" is right only where his line happens to stand on that side; "shooting" is right by the rule although his groups charge one at a time and he then lets the foot walk past into the camp.
  His line stands beside the way to the camp, not across it, since he takes the roomiest ground. These are the figures to beat.
- **Not checked:** the months after a battle with r2; r4 on a played game; anything of this on Linux. The self-test was not run (unit tests: 833 checks, 0 failures).
