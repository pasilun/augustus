#!/usr/bin/env python3
"""runsum.py <dir>: one row per game year (and the start) from the agent server's own records
(history.jsonl, one line per advance; calls.log: tool, chars in, chars out, month of governorship, year).
Exports and theft are that game year's books (the year's total once the next year has begun, else so far)."""
import json, os, sys

def label(y):
    return "%d BC" % -y if y < 0 else "%d AD" % y if y else "0"

def main():
    d = sys.argv[1] if len(sys.argv) > 1 else os.environ.get("FORK_AGENT_DIR", "")
    hp = os.path.join(d, "history.jsonl")
    if not d or not os.path.exists(hp):
        print("usage: runsum.py <agent dir> (no history.jsonl there)", file=sys.stderr)
        return 1
    rows = [json.loads(l) for l in open(hp) if l.strip()]
    calls = {}
    cp = os.path.join(d, "calls.log")
    if os.path.exists(cp):
        for l in open(cp):
            p = l.rstrip("\n").split("\t")
            if len(p) >= 5:
                c = calls.setdefault(int(p[4]), [0, 0])
                c[0] += 1
                c[1] += int(p[1]) + int(p[2])
    hdr = "%-8s %5s %6s %7s %9s %5s %6s %5s %8s %7s %6s %9s"
    print(hdr % ("year", "month", "level", "people", "treasury", "mood", "favour", "food", "exports", "theft", "calls", "chars"))
    fmt = "%-8s %5d %6.2f %7d %9d %5d %6d %5d %8s %7s %6s %9s"
    start = [r for r in rows if r.get("start")]
    if start:
        r = start[0]
        print(fmt % ("start", r["gm_month"], r["level"], r["people"], r["treasury"], r["mood"], r["favour"], r["food"], "-", "-", "-", "-"))
    row_years = sorted({r["year"] for r in rows if not r.get("start")})
    for y in sorted(calls):  # calls made in a year with no advance count towards the next row
        later = [ry for ry in row_years if ry >= y]
        if later and later[0] != y:
            c = calls.pop(y)
            t = calls.setdefault(later[0], [0, 0])
            t[0] += c[0]
            t[1] += c[1]
    years = sorted({r["year"] for r in rows if not r.get("start")} | {r["year"] for r in rows if r.get("start")})
    for y in years:
        ins = [r for r in rows if r["year"] == y and not r.get("start")]
        if not ins:
            continue
        r = ins[-1]
        nxt = [x for x in rows if x["year"] == y + 1]
        ex, th = (nxt[0]["last_exports"], nxt[0]["last_theft"]) if nxt else (r["exports"], r["theft"])
        c = calls.get(y, [0, 0])
        print(fmt % (label(y), r["gm_month"], r["level"], r["people"], r["treasury"], r["mood"], r["favour"], r["food"], ex, th, c[0], c[1]))
    return 0

sys.exit(main())
