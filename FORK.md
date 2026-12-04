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
| `src/fork/spend_meter.c` | The spend meter in the city view |
| `src/fork/holdings.c` | Holdings: grants, shipments and payments, governors' monthly deed (Jev, or his trait), the procurator, the digest; `HOLD` section |
| `src/fork/holdings_rules.c` | Their rules as pure functions: loyalty, shipment sizes, payments, deeds, grants; a five-year balance test |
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
- **`FORK_SPEND_METER=0`** hides the spend meter.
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

A **Citizens (n)** button above the spend meter opens a panel listing them by urgency: who they are,
mood in one word (Bitter, Angry, Unhappy, Content, Pleased, Devoted), out walking or at home, their
grievance in words with what fixes it ("Resents high taxes; lower them", "Starved of games; hold a
festival"), the next risk ("Close to striking", "Packing to leave the city!") and an open petition
("Petition waiting: answer it soon!" with two months or less). No numbers: the words are graded by the
same thresholds the rules use (`fork_finder_mood_word`, `fork_finder_explain`). **Go to** centres the view on their building and opens
its info window. **Follow** keeps the camera on their walker (on their building while they are at
home), moving a tile at a time; it stops when the camera moves any other way (keys, edge scroll,
dragging, minimap, zoom: the camera position differs from where follow left it), on Esc, or by clicking
the button, which reads "Following <name> - Esc stops". Name markers, smooth following and a citizen card in
the walker's info window are planned for M2.

### Cut: walker voices (4 December)

Clicking a walker used to show a line from a small model in place of the vanilla phrase. After play
it added little, so it was cut on 4 December (Playtest Log): its role, cache, info-window hook, the
two upstream hooks in `figures.c` and `lang_text.c`, the role-only AI poll, its tests and self-test
checks are gone. Its lines were never saved, so no save section changed.

### Spend meter

The city view's bottom-left corner shows "AI $0.42 of $5.00 this hour" whenever any role has a
provider, in grey, then yellow ("slowing down", 70%), orange ("cheaper models", 90%) and red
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
| `src/graphics/window.h` | `WINDOW_FORK_EMPEROR_REPLY`, `WINDOW_FORK_CITIZENS` and `WINDOW_FORK_HOLDINGS` at the end of `window_id` |
| `src/game/file.c` | `fork_new_game()` in `clear_scenario_data()` |
| `src/platform/SDL2/augustus.c` | after `game_init()`: run `fork_selftest_run()` if `FORK_SELFTEST` is set |
| `src/game/file_io.c` | write the trailer after the standard save; read it after loading from file or buffer |
| `src/window/empire.c` | `fork_empire_handle_input()` first in `handle_input()`; `fork_empire_draw_markers()` after the cities in `draw_map()`; `fork_empire_draw_foreground()` at the end of `draw_foreground()` |
| `src/game/cheats.c` | `fork_debug_command()` at the end of `game_cheat_parse_command()`: lines starting `fork` |
| `src/window/city.c` | `fork_draw_city_overlay()` in `draw_foreground()` (the spend meter and the Citizens button); `fork_city_handle_input()` first in `handle_input()` (the button, Esc to stop following) |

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

Slice brief 4 December (M2 and M3 together); numbers are first guesses to tune in play.

- **Grants:** Caesar grants the first holding 6 months into a game at trust 50 or more, later ones at
  trust 65 a year apart, at most 3. The best town is one that sells a good the capital cannot make; any
  trade, distant Roman or vulnerable Roman city may be granted, never Rome. He writes about it (Opus), or
  a plain message comes when his AI is off.
- **Focus:** a good the town sells, shipped every 3 months: 3 loads at loyalty 50+, 2 at 25-49, none
  below; each shipment costs 1 loyalty. Food goes to granaries first, then warehouses; what does not fit
  is sold at half price. Or trade: 150/250/350 denarii a quarter at low/normal/high tax, booked as donated.
- **Tax:** loyalty +2 / 0 / -3 a month. Below 15 for 3 months the town is lost and Caesar's trust falls 5.
- **Governors:** a trait sets output (greedy 120%, ambitious 110%, honest 90%, timid 85%) and what he may do.
  Each month Jev picks one deed from the legal menu (invest, skim, crack down, feast, ask for 150
  denarii), with the citizens' rule (below confidence 0.5 he does nothing); without an AI his trait picks.
  Replacing him costs 300 denarii and 5 loyalty.
- **The procurator:** quarterly; finds skimming when Caesar's trust is under 45 or the skim is large.
  Caesar writes about it; the player pardons (trust -3) or replaces the man (trust +2). Unanswered
  findings and requests for help lapse after 3 months as a pardon and a refusal.
- **Shown:** a "Holdings (n)" button beside Citizens (red "!" when something needs an answer), a panel
  with loyalty in words and its direction, the next arrival, and buttons for focus, tax, new governor and
  open choices; purple pennants on the empire map and a manage button on a selected holding; one
  "News from your holdings" message a month with arrivals and exceptions only.
- **Out of this slice:** caravans on the map, rivals, garrisons, conquest, promotion.

## Debug commands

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
| `fork holding <n> loyalty <0-100>` | Sets a holding's loyalty |
| `fork holding <n> do <deed>` | invest, skim, crack_down, feast, ask_help, if the legal menu offers it |
| `fork holding audit` | The procurator audits every holding now |
| `fork emperor fail` | His next letter fails, with no second paid attempt: the real messenger-return path |

## Play log

`fork_play.jsonl` in the savegame directory, one JSON object per line, flushed as it goes. Local only.
`FORK_PLAYLOG=0` turns it off; `FORK_PLAYLOG=<name>` writes another file (the self-test writes
`fork_selftest_play.jsonl`, the screen check none). AI cost is in `ai_requests.jsonl`, not here.

Every line has `time` (wall clock), `year`, `month` and `event`. Events: `game_started`, `game_loaded`,
`game_saved`, `game_closed`; `month` (treasury, population, happiness, favour, tax, his trust, citizens);
`emperor_letter` (purpose, action, favour change, favour, trust, his summary), `reply_sent`,
`letter_failed`; `citizen_arrived`, `citizen_deed`, `citizen_mood` (only when the mood word changes),
`petition_granted`, `petition_expired`, `citizen_left`; `citizens_panel`, `follow_started`; `holding_granted`,
`holding_shipment`, `holding_payment`, `holding_focus`, `holding_tax`, `holding_lost`, `governor_deed`,
`governor_skimmed`, `procurator_finding`, `governor_pardoned`, `governor_replaced`, `help_given`,
`help_refused`, `holdings_panel`; `debug`,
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

## Not yet verified

Checked in the game on 4 December by the self-test (Syracusae, 172 checks, twice) and the screen check (1280x800,
800x600): the Citizens button and panel, Follow's camera, the Reply button, his words in an open pop-up,
citizens appearing and acting, the Jev skip-vs-act rule, every cap, the CTZN, VOIC and EMPR round trips,
a fork command typed in the cheat console, and, through the debug commands, every effect: a strike stopping a workshop and ending, a petition
granted (thanks) and one a year old (closed, no thanks; dated back, as Syracusae's invasion falls within a real year), a citizen refusing to leave until bitter three
months and then leaving, his praise, warning (needs an overdue request), extension (+6 months),
forgiveness (once per ignored request), a demand in open play, and a failed reply refunding the fee.
Holdings, checked on 4 December: rules and a five-year balance run in the unit tests (860 checks); in the
game a grant (never Rome), a shipment of furniture from Capua stored in the warehouses, a trade payment
booked as donated, a skim found by the procurator, a pardon (trust -3), a new governor (300 denarii, -5
loyalty), the switch off and on, a revolt losing the town (trust down), and the `HOLD` round trip (self-test,
209 checks); the panel, the Holdings button, the pennants and the manage button at 1280x800 and 800x600
(screen check); governor menus on Jev and the grant and procurator letters on Opus (rung 4, in chat), with
the writer's fixes applied. Not checked in the game: an ambitious governor's request for help (rules only),
a corrupt or truncated `HOLD` section (code review only), and food shipments into granaries.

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

## Platforms

The fork supports macOS and Linux only. Upstream Windows code keeps compiling so merges stay
easy, but fork features are not built or tested on Windows.
