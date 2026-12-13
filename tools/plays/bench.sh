#!/bin/bash
# bench.sh: 60 months of the plays governor on 4 saves x choosers (rule, tryout), in parallel, one row per run.
# Run saves go to /home/claude/c3runs; logs to $BENCH_DIR (default /tmp/bench).
root=$(cd "$(dirname "$0")/../.." && pwd)
out=${BENCH_DIR:-/tmp/bench}; mkdir -p "$out" /home/claude/c3runs
for sv in 21-25 21-30 21-40 21-43; do for ch in rule tryout; do
  mkdir -p "$out/h-$sv-$ch"
  ( env FORK_PLAYS_RECIPES=$root/tools/plays/recipes.json FORK_SIMULATE="Syracusae 03-12-26 $sv.svx" FORK_SIM_MONTHS=60 \
      FORK_SIM_GOVERNANCE=plays FORK_SIM_CHOOSER=$ch FORK_SIM_SAVE_OUT=/home/claude/c3runs/bench-$sv-$ch.svx \
      FORK_LOGIC_ONLY=1 SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=dummy FORK_PLAYLOG=0 HOME=$out/h-$sv-$ch \
      timeout 900 $root/build/augustus /home/claude/c3game > $out/$sv-$ch.jsonl 2>/dev/null ) &
done; done
wait
python3 - "$out" <<'PY'
import json,sys,glob,os
print("%-5s %-6s %-30s %7s %6s %5s %4s %4s %7s" % ("save","chooser","house level y0..y5","treasury","people","favr","pros","","exports"))
for sv in ("21-25","21-30","21-40","21-43"):
  for ch in ("rule","tryout"):
    q=[];hl=[];last=None;ex=0
    try:
      for l in open("%s/%s-%s.jsonl"%(sys.argv[1],sv,ch)):
        if not l.startswith("{"): continue
        try: j=json.loads(l)
        except Exception: continue
        if "people" in j and "treasury" in j: q.append(j)
        if "house_level" in j: hl.append(j["house_level"])
        if "books" in j: ex=j["books"].get("exports",ex)
    except Exception: pass
    if not q: print("%-5s %-6s no result"%(sv,ch)); continue
    l=q[-1]; ys=hl
    print("%-5s %-6s %-30s %7d %6d %5d %4d %4s %7d"%(sv,ch,"/".join("%.2f"%h for h in ys),l["treasury"],l["people"],l.get("favour",0),l.get("prosperity",0),"",ex))
PY
