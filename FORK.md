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
| `src/fork/emperor.c` | The Emperor: events into the chronicle, state summary, review schedule, letters; `EMPR` section |
| `src/fork/chronicle.c` | `CHRN` section: his memory of the governor, the cached part of his prompt |
| `src/fork/letter.c`, `text.c` | Parse his JSON reply (favour change capped to +-3, guided replies), clean text to the game's character set |
| `src/fork/reply.c` | Reply button on his latest letter and the reply window: guided replies, own words, messenger fee |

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

He is the game's own Emperor given a voice, not a second one. The game's mechanics and notices
stay as they are (tribute requests and their Dispatch dialog, salary and rank, gifts, favour
warnings, the emperor change), and he writes about them as his own. The prompt forbids him to
invent demands, amounts or deadlines; those stay with the game.

His letters are short (2 to 4 sentences, at most 60 words), each about one concrete fact and what
it means for the governor. He is not an advisor: the prompt forbids city-building advice and
repeating earlier points.

He writes a first letter a month into a new game. After that a review comes every `interval_months`
(3 by default, doubled by the budget governor at 70%) only if something was recorded since his last
letter; a quiet stretch gets a one-sentence note after 12 months. These go into the chronicle and bring a letter early:
sharp favour changes (5 or more in a month), his requests being sent, missed or ignored, gifts,
promotions and demotions, a salary above the governor's rank, and an emperor change. Each emperor
change brings the next persona (Tiberius, Trajan, Nero, Vespasian), who inherits the chronicle.

The governor can answer his latest letter once: its window shows a Reply button that opens three
guided replies he offered with the letter, or "Write your own" (up to 99 characters), for a
25-denarii messenger fee from the treasury. The reply goes into the chronicle and he answers at
once. The player's words reach him between `<governor_letter>` tags, stripped of `< > { }` and
backticks; if he judges a reply manipulative it costs one more favour, inside the +-3 cap. Letters
are custom messages that open as pop-ups. His only game action is a favour change of at most 3.
While he is active, open play keeps favour instead of resetting it to 50 every month.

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
| `src/window/message_dialog.c` | `fork_reply_draw_button()` in `draw_foreground_normal()`, `fork_reply_handle_button()` first in `handle_input_normal()` |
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
- M1 unit tests (188 checks) pass, also under AddressSanitizer, UBSan and ThreadSanitizer.
- The Emperor through OpenRouter (`anthropic/claude-opus-5.5`): the self-test got a real letter in
  the expected JSON, about $0.01 per letter at the start of a game.

## Not yet verified

- The Anthropic provider against the real Anthropic API (only tested with a fake transport), including
  the `"ttl": "1h"` cache setting.
- Prompt caching in play: the chronicle is below the minimum cacheable size early in a game.
- Open play keeping favour, and letters about requests, rank and salary, in a real game. Gifts and
  the emperor change are covered by the self-test, which also got real letters for both.
- The Reply button and reply window, clicked by hand (the self-test sends replies through the same
  code without the window).

- The macOS CI job: its last run was cancelled before any step started (runner never picked it up).
- `Text ID mismatch` / `Formula ID mismatch during loading` is logged when loading saves. It comes
  from upstream's scenario event code, not the fork trailer, but this has not been checked against
  a pristine upstream build.
- The upstream `Build Augustus` workflow fails on Windows MSVC (dav1d `__has_include_next`). The fork
  does not support Windows, so this is not a fork problem.

## Platforms

The fork supports macOS and Linux only. Upstream Windows code keeps compiling so merges stay
easy, but fork features are not built or tested on Windows.
