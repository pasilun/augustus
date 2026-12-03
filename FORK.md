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

### Configuration

All optional; files go in the config directory (where Augustus keeps `augustus.ini`).

- **Keys:** `ANTHROPIC_API_KEY` and `OPENROUTER_API_KEY`, or `keys.json`:
  `{"anthropic": "sk-ant-...", "openrouter": "sk-or-..."}`. Never commit keys. Without an
  Anthropic key the Emperor goes through OpenRouter (`claude-opus-5-5` becomes
  `anthropic/claude-opus-5.5`). Without any key he stays silent and the game plays as upstream.
- **`roles.json`:** overrides the built-in roles; see `src/ai/roles.h` for the format. Keep the
  Emperor's `max_tokens` generous (1500 by default): Opus reasons before longer answers and that
  reasoning counts as output, so a low cap cuts letters off. A cut-off reply never reaches the
  player as raw JSON; only a complete letter text is kept. The built-in
  Anthropic prices are placeholders, used only when the API reports no cost (OpenRouter does).
- **`FORK_AI=0`** turns AI off; **`FORK_AI_PROVIDER=mock`** answers every role offline.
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

## Hooks into upstream files

Keep this list short; every line here is a potential merge conflict.

| File | Hook |
| --- | --- |
| `CMakeLists.txt` | `include(cmake/fork.cmake)`, `${FORK_FILES}` in `SOURCE_FILES`, `fork_setup_targets()` at the end |
| `src/game/game.c` | `fork_init()` in `game_pre_init()`; `fork_on_frame()` at the end of `game_run()`; `fork_shutdown()` in `game_exit()` |
| `src/game/tick.c` | `fork_on_month_end()` in `advance_month()`, after ratings and before the monthly autosave |
| `src/city/ratings.c` | `&& !fork_keeps_favour()` on the open-play monthly favour reset |
| `src/city/emperor.c` | `fork_on_gift_sent()` in `city_emperor_send_gift()` |
| `src/scenario/emperor_change.c` | `fork_on_emperor_change()` when the scenario's emperor change happens |
| `src/window/message_dialog.c` | `fork_message_text()` around `lang_get_message()` in `get_custom_or_standard_lang_message()`; `fork_reply_draw_button()` in `draw_foreground_normal()`; `fork_reply_handle_button()` first in `handle_input_normal()` |
| `src/city/message.c` | `fork_on_city_message()` in `city_message_post()`, before the pop-up opens |
| `src/graphics/window.h` | `WINDOW_FORK_EMPEROR_REPLY` at the end of `window_id` |
| `src/game/file.c` | `fork_new_game()` in `clear_scenario_data()` |
| `src/platform/SDL2/augustus.c` | after `game_init()`: run `fork_selftest_run()` if `FORK_SELFTEST` is set |
| `src/game/file_io.c` | write the trailer after the standard save; read it after loading from file or buffer |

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
  response for the same request hash. Reproduces any bug report that includes its log.

Network providers, the worker thread, `roles.json` and the budget governor are described under M1.
The Jev decisions provider is not built yet.

## In-game self-test

```sh
FORK_SELFTEST=1 build/augustus /path/to/caesar3     # optional: FORK_SELFTEST_SCENARIO=Valentia
```

Starts the scenario, runs three game months, saves, starts the scenario again (which resets fork
state), loads the save and checks the META section, then repeats with a second save. With the
Emperor active it also checks that he wrote a letter and that the chronicle and his state survive
the round trip; add `FORK_AI_PROVIDER=mock` to run that part offline. The test pumps window events
while it runs, so the desktop does not flag the window as hung; don't run it while you are playing,
since it opens a second full-screen window. Exits 0 on success. It opens
the game window briefly and needs the real game files, so it is not part of ctest.

## Verified

- In-game save round trip, automated (`FORK_SELFTEST=1`) and by hand through the game's menus on
  Linux: saves carry the `CEFK` trailer with a `META` section, and load without fork errors.
- Linux CI (`ubuntu-24.04`) passes the fork tests.
- Fork unit tests (538 checks) pass, also under AddressSanitizer and UBSan.
- The Emperor through OpenRouter (`anthropic/claude-opus-5.5`): the self-test got a real letter in
  the expected JSON, about $0.01 per letter at the start of a game.

## Not yet verified

- The Anthropic provider against the real Anthropic API (only tested with a fake transport), including
  the `"ttl": "1h"` cache setting.
- Prompt caching in play: the chronicle is below the minimum cacheable size early in a game.
- The one-voice build (branch `one-voice`) has not run in the game yet: it was written in a
  workspace without the Caesar III files, so `FORK_SELFTEST` (updated for one voice, replies to
  older letters and the gift and trust checks) and live letters still need a first run.
- The Reply button's position next to the Dispatch button, and his words replacing the canned text
  in an open pop-up.
- Demands, praise, warnings, extensions and forgiveness in a real open-play game, and whether the
  numbers feel fair.

- The macOS CI job: its last run was cancelled before any step started (runner never picked it up).
- `Text ID mismatch` / `Formula ID mismatch during loading` is logged when loading saves. It comes
  from upstream's scenario event code, not the fork trailer, but this has not been checked against
  a pristine upstream build.
- The upstream `Build Augustus` workflow fails on Windows MSVC (dav1d `__has_include_next`). The fork
  does not support Windows, so this is not a fork problem.

## Platforms

The fork supports macOS and Linux only. Upstream Windows code keeps compiling so merges stay
easy, but fork features are not built or tested on Windows.
