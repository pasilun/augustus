# Running the governor in GitHub Actions

The driver (`tools/agent/driver.py`) plays a city through the game's tools with an OpenRouter model. This workflow builds
the game, unpacks your Caesar III data and runs one or more cities in parallel.

## Install (once)

1. Make a **private** repository, for example `pasilun/c3-runs`. (Or use `pasilun/c3-data` itself; see step 4.)
2. Copy `tools/agent/ci/govern.yml` to `.github/workflows/govern.yml` in that repository.
3. In the repository: Settings, Secrets and variables, Actions, New repository secret:
   - `OPENROUTER_API_KEY`: your OpenRouter key.
   - `C3_DATA_TOKEN`: a personal access token (fine-grained) with read access to `pasilun/c3-data` (Contents: read).
4. If the workflow lives in `pasilun/c3-data` itself, skip `C3_DATA_TOKEN` and set the input `data_repo` to `same`.

## Start a run

Actions tab, Govern cities, Run workflow. Fill in:

- `saves`: file names from the game data, one per line or separated by commas (default: the 21-40 save).
- `years` (5), `model`, `review_model` (empty means the same), `reasoning` (low), `max_dollars` (per city, default 3).
- `branch`: the branch of `pasilun/augustus` to build (default `empire-step2`).

Each city runs at the same time. A run stops by itself at the dollar limit.

## Results

- The run page shows the tables and totals (calls, tokens, dollars, minutes) under Summary.
- Artifact `governor-runs` (30 days): for each city `run/` (`summary.txt`, `journal.json`, `driver.jsonl` with tokens and cost
  per model call, `trace.jsonl` with every message, `history.jsonl`, `predictions.json`) and `playbook/` (`notes.json`
  with the notes the model added). Saved games and game files are left out.
