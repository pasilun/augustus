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
| `src/ai/provider_replay.c` | Replay provider: answers from a recorded request log |
| `src/ai/log.c` | Request log, one JSON object per line |
| `ext/cJSON/` | cJSON 1.7.18 (MIT) for the log |
| `cmake/fork.cmake` | Fork source list and tests |
| `test/fork/` | Unit tests |

## What M1 adds so far

| Path | Purpose |
| --- | --- |
| `src/ai/worker.c` | One background thread with a queue; the game submits request copies and polls responses |
| `src/ai/provider_llm.c` | Anthropic Messages API and OpenAI-compatible chat (OpenRouter), caching the system text for an hour |
| `src/ai/http_curl.c` | libcurl transport (`http_none.c` when libcurl is missing) |
| `src/ai/roles.c` | `roles.json`: provider, model, cheap model, token limit, interval and prices per role |
| `src/ai/budget.c` | Budget governor: rolling-hour spend; 70% stretches intervals, 90% uses the cheap model, 100% stops calls |
| `src/fork/ai.c` | Game-side runtime: keys, roles, worker, request log, budget, responses back on the game thread |
| `src/fork/emperor.c` | The Emperor: voices the game's Emperor messages, his own letters, actions and demands, replies; `EMPR` section |
| `src/fork/emperor_rules.c` | His rules as pure functions: trust, stance, favour scaling, legal actions, demand sizes |
| `src/fork/voice.c` | `VOIC` section: his letters, keyed by the game message they voice or the custom message they are |
| `src/fork/chronicle.c` | `CHRN` section: his memory of the governor, the cached part of his prompt |
| `src/fork/letter.c`, `text.c` | Parse his JSON reply (favour change capped to +-3, guided replies), clean text to the game's character set |
| `src/fork/reply.c` | Reply button on any letter he wrote in the last 12 months, and the reply window: guided replies, own words, messenger fee |
| `src/ai/provider_decisions.c` | Provider `jev`: OpenRouter's Decisions API (`/api/alpha/decisions`), DECIDE only, fails closed |
| `src/fork/citizens.c` | Notable citizens: who they are, their monthly deed from Jev, its capped effect; `CTZN` section |
| `src/fork/citizens_rules.c`, `citizens_record.c` | Their rules as pure functions (grievances, mood, legal deeds, caps) and their save records |
| `src/fork/citizen_finder.c` | Finding them: the walker that carries each name, the Citizens button and panel, Go to and Follow |
| `src/fork/citizen_finder_rules.c` | Its pure rules: urgency, grievance facts, next risk, sticky walker pick, camera-moved check |
| `src/fork/spend_meter.c` | The spend meter: a developer's display only (`FORK_SPEND_METER=1`); one message when the hourly AI limit is reached |
| `src/fork/town_rules.c` | A town without tiles: tiers, needs, workers, production, money, mood, growth (pure) |
| `src/fork/town_plan.c` | The governor's menu with forecasts, his trait's pick, and the strict JSON parser for his answer (pure) |
| `src/fork/holdings.c` | Holdings: seeding from game data, grants, the quarterly plan (Haiku or trait), arrivals, requests, the procurator, the digest; `HOLD` v2 |
| `src/fork/holdings_ui.c` | The Holdings button and panel, the pennants and the manage button on the empire map |
| `src/fork/features.c` | `features.json` on/off switches (holdings) |
| `src/fork/debug.c`, `debug_parse.c` | Debug commands in the cheat console (`fork ...`), used by the self-test too; they still pass the legal menu |
| `src/fork/playlog.c`, `playlog_line.c` | The play log: one JSON line per notable event in `fork_play.jsonl`, for the Playtest Log |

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

### Notable citizens

Five to eight named people (five, plus one per 3,000 population) appear from the city's own
buildings, one kind at a time so the kinds stay mixed: a trader at a market or warehouse, a priest
of a temple's god (large temples first), the head of a workshop's guild, a villa owner. Names and
traits (greedy, pious, proud, generous, timid, ambitious, loyal, quarrelsome) come from a hash, never
from the game's random generator. Each has a mood, a purse of their own (5 to 20 denarii a month) and
at most one grievance read from real city state: taxes of 10% or more, food under a month (once the
city stores food), unemployment of 15% or more, no festival for 24 months, or, for priests, their
god's happiness under 40. Mood moves a third of the way toward city happiness each month, 20 lower
with a grievance.

Each month the game builds a legal menu per citizen and Jev picks one; the game applies it:

| Deed | Effect, capped | Legal when |
| --- | --- | --- |
| nothing | | always |
| hoard / sell | their good's price +-5% of base (1 to 10 denarii) | trader or guild; net 3 steps each way at most |
| petition | a message asking for the fix; fixing it within 12 months brings thanks and +15 mood | a grievance, every 6 months |
| praise / decry | house happiness +-2 within 10 tiles of their building | praise: no grievance, mood 60+; decry: grievance, mood under 40 |
| strike | their workshop stops for 16 days | guild, grievance, mood under 30, once a year |
| donate | 100 denarii from their purse to the treasury | purse 100+, mood 50+ |
| leave | they go; someone new appears after 6 months | mood under 15 for 3 months |

The deed is checked again when the answer arrives. A failed or refused decision means nothing that
month. Jev decision rule (decided 4 December, see the plan): Jev's own `confidence` decides whether its
pick stands. At the citizen role's `min_confidence` (0.5) or more the deed is carried out; below it, or
with no confidence in the answer, the citizen does nothing that month. Skips are counted in the
citizens' stats (`decisions_skipped` against `decisions_acted`). Arrivals, petitions, strikes, gifts and departures are messages
(never pop-ups); price and talk deeds go into a monthly "Talk of the forum" digest. The latest deeds
reach the Emperor's state summary as "Talk from the city". A citizen whose building is gone leaves.

### Finding the notable citizens

Each citizen walks as a walker their building already sends out: a temple's priest, a market's
trader, a warehouse's warehouseman, a villa's patrician or a workshop's cart pusher. The name is a
read-only tag (alive, right type, right building), found by scanning figures; walker behaviour and
saves are unchanged. A villa sends several patricians, so the tag stays on the same walker while it
lives, else the lowest id. With none out, the citizen is "at home". Guild heads are mostly at home:
cart pushers only go out with goods.

**Fit pass (5 December, late):** the Citizens button, its panel, Go to and Follow are cut (nothing is drawn over
the city). A notable citizen is found as the game finds anyone: click the walker, and the game's own walker info
window adds one line under the walker's thought, naming whom the walker serves and what troubles him: "In the service of
Julia Crispus, a notable merchant. Starved of games; hold a festival. Speaking against you." (hook at the end of
`draw_normal_figure()` in `window/building/figures.c`). The words come from the same thresholds as before
(`fork_finder_mood_word`, `fork_finder_explain`).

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
| `src/game/tick.c` | `fork_on_month_end()` in `advance_month()`, after ratings and before the monthly autosave |
| `src/city/ratings.c` | `&& !fork_keeps_favour()` on the open-play monthly favour reset |
| `src/city/emperor.c` | `fork_on_gift_sent()` in `city_emperor_send_gift()` |
| `src/scenario/emperor_change.c` | `fork_on_emperor_change()` when the scenario's emperor change happens |
| `src/window/message_dialog.c` | `fork_message_text()` around `lang_get_message()` in `get_custom_or_standard_lang_message()`; `fork_reply_draw_button()` in `draw_foreground_normal()`; `fork_reply_handle_button()` first in `handle_input_normal()` |
| `src/city/message.c` | `fork_on_city_message()` in `city_message_post()`, before the pop-up opens |
| `src/graphics/window.h` | `WINDOW_FORK_EMPEROR_REPLY`, `WINDOW_FORK_CITIZENS`, `WINDOW_FORK_HOLDINGS` and `WINDOW_FORK_OLDCITY` at the end of `window_id` |
| `src/game/file.c` | `fork_new_game()` in `clear_scenario_data()` |
| `src/platform/SDL2/augustus.c` | after `game_init()`: run `fork_selftest_run()` if `FORK_SELFTEST` is set |
| `src/game/file_io.c` | write the trailer after the standard save; read it after loading from file or buffer |
| `src/window/empire.c` | `fork_empire_handle_input()` first in `handle_input()`; `fork_empire_draw_markers()` after the cities in `draw_map()`; `fork_empire_draw_foreground()` at the end of `draw_foreground()` |
| `src/game/cheats.c` | `fork_debug_command()` at the end of `game_cheat_parse_command()`: lines starting `fork` |
| `src/core/image.c` | `image_logic_only()` (`FORK_LOGIC_ONLY`, honoured only with `FORK_SIMULATE`); in `image_load_climate()` an early return after `prepare_images()`: the index, no pixels, atlas or textures |
| `src/assets/image.c` | early return in `asset_image_load_all()` when `image_logic_only()`: asset ids from the XML, no pixels |
| `src/core/random.c` | `random_fix_stdlib_seed()`: stops `random_from_stdlib()` reseeding from the wall clock (background cities) |
| `src/platform/log.c` | under `FORK_SIMULATE` the log is `augustus-log-background.txt`, so a background city never empties the player's log |
| `src/window/city.c` | `fork_draw_city_overlay()` in `draw_foreground()` (only the developer's spend meter since the fit pass; the input hook is gone) |
| `src/window/victory_dialog.c` | `fork_victory_draw()` at the end of `draw_foreground()` and `fork_victory_handle_input()` first in `handle_input()`: "Accept, and leave a governor here" (holdings v3) |
| `src/window/building/figures.c` | `fork_figure_info_draw()` at the end of `draw_normal_figure()`: the notable citizen a walker serves |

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

## Holdings

Holdings v2 (5 December) replaced v1 (4 December, never played): a holding is a small Caesar III town
without tiles, and its governor plans it. Numbers are first guesses, tuned by a ten-year balance run.

- **The town engine** (`town_rules.c`, pure, shared with rivals later): four tiers (tents, casae, insulae,
  villas) with the needs of the game's own house models (large tent, small casa, medium insula, small villa):
  water, gods, entertainment, school/doctor/baths, food types, pottery, furniture, oil, wine. A tier moves up
  an eighth of the way a month as far as its needs are met, down a fifth of what is unmet. Farms (wheat at the
  game's rate, halved in a northern climate), a second food, fountains, temples, theatres, amphitheatres, a
  civic block, homes, a raw-material yard and a workshop for its trade good. A third of people work; farms
  take workers first. Taxes by tier at 8%, wages, upkeep; goods it can't make are bought when it can afford
  them. Mood follows needs met, idleness, food and tribute; people arrive above mood 50 while there is room,
  leave below 45; below 20 for three months it revolts and is lost. An empty treasury leaves upkeep unpaid and
  a building falls into ruin every other month.
- **Seeded** when granted at 40% of the capital's people (300 to 2,000), copying the game's numbers into the
  holding, so a town never changes when another scenario loads. It ships the house good its map city sells,
  else a good the capital lacks, else any it sells, else nothing (tribute only).
- **What arrives:** each quarter its tribute (light 20%, normal 40%, heavy 70% of its tax, booked as donated)
  and its trade good: the surplus over two months of its own houses' need, everything, or nothing. Heavy
  tribute pays most for a year or two, then shrinks the town; a resentful governor (loyalty under 30) refuses
  "ship everything", openly.
- **The governor** plans each quarter from a menu the game builds (most useful first, with forecasts, and
  "build nothing"). Haiku (`governor_plan`, about $0.00012 a plan) picks as his trait would and gives one
  sentence of why, as `{"pick": n, "why": "..."}`; anything else, or no AI, and his trait picks. A project he
  can't afford becomes a request: the player funds it (loyalty +5) or refuses (-3; no answer in three months
  is a refusal). A greedy governor keeps 10% of the tribute; the procurator finds it as in v1 (pardon: trust
  -3; a new governor for 300 denarii: trust +2). The first governor is ambitious (he asks for money early),
  the second greedy.
- **Grants:** one town to begin with: six months into a game at trust 50 or more.
- **Shown:** the Holdings button (red "!" when something needs an answer); a panel per town with homes by tier,
  needs in words, workers, its treasury, the governor's project and his sentence, the next quarter's arrival,
  open choices, and buttons for tribute, shipping, standing order (grow, export, save) and a new governor;
  pennants and a manage button on the empire map; one "News from your holdings" message a month.
- **Balance run** (`test_town.c`, ten years from 1,200 people): normal tribute grows a town 20-70% in five
  years for every trait but the miser; light tribute grows at least as much with more insulae and villas,
  for about half the tribute; heavy tribute shrinks it by 15% or more within two years and pays less over
  ten; a builder the player funds ends larger, with insulae and villas.
- **Save:** `HOLD` v2 writes each town's tables and state as counted runs of ints in their field order (90 and
  38 ints; the build fails if either struct changes, which means a new save version); tables read from a file
  are bounded (`town_tables_sanitize`), and so is every index. Each plan request carries a sequence number,
  so a late answer never lands on a newer request. A v1 holding loads as a town seeded around its old tax,
  loyalty and good.
- **Out of this slice:** event decisions (fire, shortage) on Jev, more than one grant, caravans on the map,
  riots and governor competence.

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
| `fork oldcity status` | The old city to the log |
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
- **Save:** `OLDC` v1: an i32 flag; then the state as a JSON object (bounded to 32 KB, every field clamped on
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

## Play log

`fork_play.jsonl` in the savegame directory, one JSON object per line, flushed as it goes. Local only.
`FORK_PLAYLOG=0` turns it off; `FORK_PLAYLOG=<name>` writes another file (the self-test writes
`fork_selftest_play.jsonl`, the screen check none). AI cost is in `ai_requests.jsonl`, not here.

Every line has `time` (wall clock), `year`, `month` and `event`. Events: `game_started`, `game_loaded`,
`game_saved`, `game_closed`; `month` (treasury, population, happiness, favour, tax, his trust, citizens);
`emperor_letter` (purpose, action, favour change, favour, trust, his summary), `reply_sent`,
`letter_failed`; `citizen_arrived`, `citizen_deed`, `citizen_mood` (only when the mood word changes),
`petition_granted`, `petition_expired`, `citizen_left`; `citizens_panel`, `follow_started`; `holding_granted`,
`holding_shipment`, `holding_tribute`, `holding_built`, `holding_decayed`, `holding_lost`, `holding_tribute_set`,
`holding_shipping_set`, `holding_order_set`, `governor_plan`, `governor_plan_ai`, `governor_plan_fallback`,
`governor_request`, `request_funded`, `request_refused`, `governor_refused`, `governor_skimmed`,
`procurator_finding`, `governor_pardoned`, `governor_replaced`, `holdings_panel`; `oldcity_kept`,
`oldcity_keep_cancelled`, `oldcity_begins`, `oldcity_plan`, `oldcity_plan_ai`, `oldcity_plan_fallback`, `oldcity_quarter`,
`oldcity_quarter_failed`, `oldcity_tribute`, `oldcity_request`, `oldcity_request_funded`, `oldcity_request_refused`,
`oldcity_money_sent`, `oldcity_tribute_set`, `oldcity_governor_replaced`, `oldcity_danger`, `oldcity_lost`, `oldcity_frozen`, `oldcity_digest`, `oldcity_window`; `debug`,
`debug_refused`. QA reads it to write the Playtest Log entry.

## Save format

The fork never touches `SAVE_GAME_CURRENT_VERSION` or Augustus's save pieces, so upstream save
changes never collide with fork data. Fork data is appended after the standard save:

```
"CEFK" | u32 format version | u32 section count | sections
section: 4-byte tag | u32 section version | u32 size | bytes
```

- Saves without a trailer (older saves, upstream saves) load normally; all fork sections reset.
- Unknown sections are skipped; sections missing from a save are reset.
- Upstream Augustus ignores the trailer, so fork saves still open there, without fork data.

To add fork state: implement `size`, `save`, `load(buf, version)` and `reset`, register a
`fork_save_section` with a new tag in `fork_init()`, and bump the section's own version when
its layout changes.

## AI providers

Game code builds an `ai_request` (DECIDE with legal options, or GENERATE for text), a provider
answers with an `ai_response`, and game code turns the answer into ordinary game actions.
The AI never changes game state.

- **Mock:** `AI_MOCK_FIRST_OPTION` for predictable tests, `AI_MOCK_HASHED_OPTION` for varied but
  reproducible play without a network.
- **Replay:** reads a log written by `ai_log` and answers each request with the recorded
  response for the same request hash, including Jev's `confidence`, so a replay takes the same
  act-or-skip branch. It is only used by the unit tests so far: the game cannot load a log for
  replay yet (no `FORK_AI_PROVIDER=replay`), so a bug report's log cannot be replayed in the game.

Network providers, the worker thread, `roles.json` and the budget governor are described under M1.
The Jev provider sends a DECIDE request as one `choice` question keyed `d`, options keyed `o1`, `o2`,
..., and the request's system text and state joined as `state`. The answer's `confidence` (0 to 1) is
kept in `ai_response.confidence` and the request log; when it is missing or out of range it is -1, and
`ai_response_confident()` treats that as low. The escalation rule uses this confidence, not the margin
between the top two probabilities (`ai_response_margin()`, which stays as a diagnostic): at high stakes
a pick below 0.5 goes to Haiku 5.5 in M3. Not built yet.

## In-game self-test

Headless, anywhere with the game files and Xvfb: `tools/test/selftest.sh [save]` (see the testing
ladder in CLAUDE.md).

## Screen check

`tools/test/screencheck.sh [save] [WIDTHxHEIGHT]` sets `FORK_SCREENCHECK=<save>` (`src/fork/screencheck.c`):
the game loads the save and steps through the city view, the Citizens panel, following the most urgent
citizen, an Emperor's request pop-up before and after his words arrive, and the reply window, saving a
screenshot at each step into `/tmp/fork-screencheck` (numbered), then quits. It uses the mock AI. Augustus's
own graphics (`res/assets`) must be next to the binary or new buildings and UI draw black; the scripts link
them into `build/`.

```sh
FORK_SELFTEST=1 build/augustus /path/to/caesar3     # optional: FORK_SELFTEST_SCENARIO=Valentia
```

Starts the scenario, runs three game months, saves, starts the scenario again (which resets fork
state), loads the save and checks the META section, then repeats with a second save. With the
Emperor active it also checks that he wrote a letter and that the chronicle and his state survive
the round trip; add `FORK_AI_PROVIDER=mock` to run that part offline. It then runs a year of
citizen decisions and checks every effect stayed within its cap and that citizens survive the save
round trip. It prints how many citizen decisions were acted on and how many were skipped as too unsure,
and checks that deeds only come from confident ones; with `FORK_AI_PROVIDER=mock` (which answers about
a third of requests at confidence 0.3) it also checks both counts are above zero once 12 or more
decisions were asked; a new scenario has no buildings, so set `FORK_SELFTEST_CITY=<save file name>` to run that
year in a grown city from the savegame directory. In that city it also checks the citizen finder: each
citizen's walker is alive and comes from their building, and 20 ticks later the name is still on the
same walker while it is out; it prints each citizen's grievance, risk, urgency and whether they are
out walking. The test pumps window events
while it runs, so the desktop does not flag the window as hung; don't run it while you are playing,
since it opens a second full-screen window. Exits 0 on success. It opens
the game window briefly and needs the real game files, so it is not part of ctest.

## Verified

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

## Platforms

The fork supports macOS and Linux only. Upstream Windows code keeps compiling so merges stay
easy, but fork features are not built or tested on Windows.
