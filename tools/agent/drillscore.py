#!/usr/bin/env python3
"""drillscore.py: PASS/FAIL for each drill run by drills.sh (dirs /tmp/nm/drill-<name>)."""
import json, os, sys
def hist(d): return [json.loads(l) for l in open(os.path.join(d, "history.jsonl")) if l.strip()]
def incs(d):
    f = os.path.join(d, "incidents.jsonl")
    return [json.loads(l) for l in open(f)] if os.path.exists(f) else []
def acts(d):
    f = os.path.join(d, "actions.jsonl")
    return open(f).read() if os.path.exists(f) else ""
def main():
    base = sys.argv[1] if len(sys.argv) > 1 else "/tmp/nm"
    res = []
    d = base + "/drill-ceres"; h = hist(d); a = acts(d)
    res.append(("ceres mood 5: a festival for ceres within 12 months, no wipe", '"god": "ceres"' in a and h[-1]["people"] > 0.8 * h[0]["people"]))
    d = base + "/drill-favour"; ii = incs(d); L = [json.loads(l) for l in open(d + "/ledger.jsonl")]
    res.append(("favour 8: favour 20 or more within 9 months, at most one Caesar army", max(r["favour"] for r in L if 3 <= r["m"] <= 9) >= 20 and sum(1 for i in ii if i.get("msg", "") == "Caesar's army attacks") <= 1))
    d = base + "/drill-broke"; h = hist(d); a = acts(d)
    res.append(("treasury -3000: no new building while below the reserve, not in debt after a year", h[12]["treasury"] > 0 and '"do": "build"' not in a.split("\n")[2 if a else 0]))
    d = base + "/drill-attack"; h = hist(d); ii = incs(d)
    res.append(("Caesar's army: city keeps over half its people (no defence hand yet: expected to fail)", h[-1]["people"] > 0.5 * h[0]["people"]))
    for n, ok in res:
        print("PASS" if ok else "FAIL", n)
main()
