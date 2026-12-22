#!/usr/bin/env python3
"""apscore.py DIR...: one row per autopilot run: house level / people at years 5, 10, 20, the last ratings, criteria met of 5."""
import re, json, os, sys
def main():
    tot, debt, n = 0, 0, 0
    coll = [0]; unfinished = [0]
    growth = []      # (people at the start, at year 10) of each scored run that reached it
    print("%-26s %5s %5s %5s | %6s %4s %4s %4s %4s | %6s %s" % ("run", "L5", "L10", "L20", "people", "cult", "pros", "peac", "favr", "treas", "met"))
    for d in sys.argv[1:]:
        hp = os.path.join(d, "history.jsonl")
        if not os.path.exists(hp):
            print("%-26s no history" % os.path.basename(d)); continue
        if not os.path.exists(os.path.join(d, "DONE")):
            print("%-26s UNFINISHED (no DONE file): not scored" % os.path.basename(d)); unfinished[0] += 1; continue
        h = [json.loads(l) for l in open(hp) if l.strip()]
        if not h:
            continue
        gm = [x.get("gm_month") for x in h if x.get("gm_month") is not None]
        yrs = re.search(r"finished (\d+) years", open(os.path.join(d, "DONE")).read())
        if any(b <= a for a, b in zip(gm, gm[1:])) or (yrs and len(h) > int(yrs[1]) * 12 + 1):
            print("%-26s INVALID: %d history months, game months not rising: two games wrote here; not scored" % (os.path.basename(d), len(h)))
            unfinished[0] += 1; continue
        base = h[0]["gm_month"] - 1 if h[0].get("gm_month", 1) > 1 else 0
        def at(y):
            m = [r for r in h if r["gm_month"] - base <= y * 12]
            return m[-1] if len(m) and h[-1]["gm_month"] - base >= y * 12 - 1 else None
        L = [(at(y) or {}).get("level") for y in (5, 10, 20)]
        e = h[-1]
        if at(10):
            growth.append((h[0]["people"], at(10)["people"]))
        t = json.load(open(os.path.join(d, "targets.json"))) if os.path.exists(os.path.join(d, "targets.json")) else {}
        met = sum([e["people"] >= t.get("Population", 1e9), e["culture"] >= t.get("Culture", 1e9), e["prosperity"] >= t.get("Prosperity", 1e9),
                   e["peace"] >= t.get("Peace", 1e9), e["favour"] >= t.get("Favour", 1e9)])
        dead = e["people"] < 0.5 * h[0]["people"]
        if dead:
            met = 0; coll[0] += 1
        n += 1; tot += met; debt += 1 if min(r["treasury"] for r in h) < -300 else 0
        f = lambda v: "%5s" % ("-" if v is None else v)
        print("%-26s %s %s %s | %6d %4d %4d %4d %4d | %6d %d/5" % (os.path.basename(d.rstrip("/")), f(L[0]), f(L[1]), f(L[2]), e["people"], e["culture"],
              e["prosperity"], e["peace"], e["favour"], e["treasury"], met))
    for d in [x for x in sys.argv[1:] if os.path.isdir(x)]:
        f = os.path.join(d, "incidents.jsonl")
        if not os.path.exists(f):
            continue
        rows = [json.loads(l) for l in open(f)]
        kinds = {}
        for r in rows:
            if r.get("serious"):
                kinds[r["msg"]] = kinds.get(r["msg"], 0) + 1
        falls = [r["cause"] for r in rows if "cause" in r]
        print("  incidents %-18s serious: %s; population falls: %d%s" % (os.path.basename(d.rstrip("/")), ", ".join("%s x%d" % kv for kv in sorted(kinds.items())) or "none", len(falls), (" (" + falls[0] + ")") if falls else ""))
    if unfinished[0]:
        print("NO TOTAL: %d run(s) unfinished or invalid. Wait until every run has a DONE file (pgrep -f autopilot.py is empty)." % unfinished[0]); return
    if growth and len(growth) == n:
        print("GROWTH people %d to %d over %d runs; smallest change %+d%%" % (sum(a for a, b in growth), sum(b for a, b in growth), n,
              min((100 * (b - a)) // a for a, b in growth)))
    print("TOTAL criteria met %d over %d runs; runs that went into debt: %d; collapsed (people under half the start, scored 0): %d" % (tot, n, debt, coll[0]))
main()
