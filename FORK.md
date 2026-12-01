# Empire fork: developer notes

This branch adds the groundwork (milestone M0) for the empire fork of Augustus.
Everything the fork adds lives in its own files; upstream files only get one-line hooks.

## Build and test

```sh
cmake -B build -DFORK_BUILD_TESTS=ON
cmake --build build -j
ctest --test-dir build --output-on-failure
```

The fork tests need no Caesar III assets. CI runs them on Linux and macOS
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

## Hooks into upstream files

Keep this list short; every line here is a potential merge conflict.

| File | Hook |
| --- | --- |
| `CMakeLists.txt` | `include(cmake/fork.cmake)`, `${FORK_FILES}` in `SOURCE_FILES`, `fork_add_tests()` at the end |
| `src/game/game.c` | `fork_init()` in `game_pre_init()` |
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

Real providers (Anthropic, OpenRouter, Jev), the worker thread, `roles.json` and the budget
governor come in M1.

## In-game self-test

```sh
FORK_SELFTEST=1 build/augustus /path/to/caesar3     # optional: FORK_SELFTEST_SCENARIO=Valentia
```

Starts the scenario, runs three game months, saves, starts the scenario again (which resets fork
state), loads the save and checks the META section, then repeats with a second save. Exits 0 on
success. It opens the game window briefly and needs the real game files, so it is not part of ctest.

## Verified

- In-game save round trip, automated (`FORK_SELFTEST=1`) and by hand through the game's menus on
  Linux: saves carry the `CEFK` trailer with a `META` section, and load without fork errors.
- Linux CI (`ubuntu-24.04`) passes the fork tests.

## Not yet verified

- The macOS CI job: its last run was cancelled before any step started (runner never picked it up).
- `Text ID mismatch` / `Formula ID mismatch during loading` is logged when loading saves. It comes
  from upstream's scenario event code, not the fork trailer, but this has not been checked against
  a pristine upstream build.
- The upstream `Build Augustus` workflow fails on Windows MSVC (dav1d `__has_include_next`). The fork
  does not support Windows, so this is not a fork problem.

## Platforms

The fork supports macOS and Linux only. Upstream Windows code keeps compiling so merges stay
easy, but fork features are not built or tested on Windows.
