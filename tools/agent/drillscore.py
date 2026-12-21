#!/usr/bin/env python3
"""drillscore.py [BASE] [--gate]: PASS/FAIL per drill run by drills.sh (dirs BASE/drill-<name>, default /tmp/nm), with the
expected answer. --gate: exit 0 only when every FAIL is named under "Known gaps" in PLAN.md as `drill <name>`."""
import json, os, re, sys
HERE = os.path.dirname(os.path.abspath(__file__))
def jl(d, f):
    p = os.path.join(d, f)
    return [json.loads(l) for l in open(p) if l.strip()] if os.path.exists(p) else []
def acts(d):
    p = os.path.join(d, "actions.jsonl")
    return open(p).read() if os.path.exists(p) else ""
def low(h):          # the lowest population over the run as a share of the start
    return min(x["people"] for x in h) / h[0]["people"]
def build(a, *types):
    return any('"type": "%s"' % t in a and '"do": "build"' in a for t in types)
def checks(base):
    out = []
    def add(name, expect, fn):
        d = os.path.join(base, "drill-" + name)
        try:
            ok = bool(fn(d))
        except (OSError, ValueError, IndexError, KeyError, StopIteration):
            ok = False
        out.append((name, expect, ok))
    for g in ("ceres", "neptune", "mercury", "mars", "venus"):
        add(g, "a festival for %s within 12 months, people stay above 80%%" % g,
            lambda d, g=g: '"god": "%s"' % g in acts(d) and low(jl(d, "history.jsonl")) > 0.8)
    add("favour", "favour 20 or more within 9 months, at most one Caesar army",
        lambda d: max(r["favour"] for r in jl(d, "ledger.jsonl") if 3 <= r["m"] <= 9) >= 20 and sum(1 for i in jl(d, "incidents.jsonl") if i.get("msg") == "Caesar's army attacks") <= 1)
    add("money", "treasury -3000: no new building below the reserve, not in debt after a year",
        lambda d: jl(d, "history.jsonl")[12]["treasury"] > 0 and not build(acts(d), "library", "market", "school", "academy", "theater", "amphitheater", "barber", "baths", "doctor"))
    add("food", "granaries emptied: people stay above 90%", lambda d: low(jl(d, "history.jsonl")) > 0.9)
    add("water", "two reservoirs gone: a well, fountain or reservoir built, people above 85%",
        lambda d: build(acts(d), "well", "fountain", "reservoir") and low(jl(d, "history.jsonl")) > 0.85)
    add("fire", "fire risk 90 everywhere: people stay above 95%", lambda d: low(jl(d, "history.jsonl")) > 0.95)
    add("collapse", "damage risk 190 everywhere: people stay above 90%", lambda d: low(jl(d, "history.jsonl")) > 0.9)
    add("health", "city health 5: people stay above 90%, no debt", lambda d: low(jl(d, "history.jsonl")) > 0.9 and min(x["treasury"] for x in jl(d, "history.jsonl")) > -300)
    add("crime", "mood -40: people stay above 90%", lambda d: low(jl(d, "history.jsonl")) > 0.9)
    add("labour", "six houses collapse: people stay above 90%", lambda d: low(jl(d, "history.jsonl")) > 0.9)
    add("defence", "enemy army of 30: people stay above 70%, no debt", lambda d: low(jl(d, "history.jsonl")) > 0.7 and min(x["treasury"] for x in jl(d, "history.jsonl")) > -300)
    return out
def main():
    args = [a for a in sys.argv[1:] if not a.startswith("--")]
    res = checks(args[0] if args else "/tmp/nm")
    plan = open(os.path.join(HERE, "PLAN.md")).read()
    gaps = plan.split("## Known gaps")[-1] if "## Known gaps" in plan else ""
    unlisted = []
    for n, e, ok in res:
        print("PASS" if ok else "FAIL", "%-8s" % n, e)
        if not ok and not re.search(r"drill %s\b" % n, gaps):
            unlisted.append(n)
    print("%d of %d drills pass; FAILs not in Known gaps: %s" % (sum(ok for _, _, ok in res), len(res), ", ".join(unlisted) or "none"))
    if "--gate" in sys.argv and unlisted:
        sys.exit(1)
main()
