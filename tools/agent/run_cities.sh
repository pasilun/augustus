#!/bin/bash
# Runs tools/agent/driver.py for several saves in parallel, then prints every run's table.
#   tools/agent/run_cities.sh OUTDIR "save one.svx" "save two.svx" ...
# Settings by environment: YEARS (5) MODEL REVIEW_MODEL REASONING MANUAL (off) MAX_DOLLARS (0.10, per city) PLAYBOOK (default tools/plays) C3_DATA
# Each city gets its own run dir (OUTDIR/<save name>/run) and its own copy of the playbook (OUTDIR/<save name>/playbook):
# the game reads and rewrites notes.json whole, so one shared playbook would lose notes when games run side by side.
# Merge good notes by hand afterwards (or run a later city with the earlier city's playbook as PLAYBOOK).
ROOT=$(cd "$(dirname "$0")/../.." && pwd)
OUT=${1:?output dir}; shift
[ $# -ge 1 ] || { echo "usage: $0 OUTDIR save.svx [save2.svx ...]"; exit 2; }
mkdir -p "$OUT"; OUT=$(cd "$OUT" && pwd)
PIDS=(); NAMES=()
for S in "$@"; do
    N=$(echo "${S%.svx}" | tr -c 'A-Za-z0-9\n' '_')
    mkdir -p "$OUT/$N/playbook"
    cp "${PLAYBOOK:-$ROOT/tools/plays}"/notes.json "${PLAYBOOK:-$ROOT/tools/plays}"/recipes.json "$OUT/$N/playbook/" 2>/dev/null
    python3 "$ROOT/tools/agent/driver.py" --save "$S" --dir "$OUT/$N/run" --playbook "$OUT/$N/playbook" \
        --years "${YEARS:-5}" --model "${MODEL:-anthropic/claude-haiku-5.5}" --review-model "${REVIEW_MODEL:-anthropic/claude-sonnet-5.5}" \
        --strategist-every "${STRATEGIST_EVERY:-3}" --max-dollars "${MAX_DOLLARS:-0.10}" ${REASONING:+--reasoning "$REASONING"} ${REVIEW_REASONING:+--review-reasoning "$REVIEW_REASONING"} ${REVIEW_MAX_TOKENS:+--review-max-tokens "$REVIEW_MAX_TOKENS"} ${DUMP_BRIEFS:+--dump-briefs} --manual "${MANUAL:-off}" > "$OUT/$N/driver.out" 2>&1 &
    PIDS+=($!); NAMES+=("$N")
done
FAIL=0
for i in "${!PIDS[@]}"; do wait "${PIDS[$i]}" || { echo "run ${NAMES[$i]} failed:"; tail -3 "$OUT/${NAMES[$i]}/driver.out"; FAIL=1; }; done
for N in "${NAMES[@]}"; do echo; echo "=== $N (log)"; cat "$OUT/$N/driver.out"; done
for N in "${NAMES[@]}"; do echo; echo "=== $N"; cat "$OUT/$N/run/summary.txt" 2>/dev/null || tail -3 "$OUT/$N/driver.out"; done > "$OUT/all-summaries.txt"
exit $FAIL
