#!/usr/bin/env python3
"""benchsum.py DIR...: per run, one line of people and treasury by year, then its districts and the top rejection reasons."""
import collections, json, os, re, sys


def rows(d, name):
    p = os.path.join(d, name)
    return [json.loads(l) for l in open(p) if l.strip()] if os.path.exists(p) else []


for d in sys.argv[1:]:
    h = rows(d, "history.jsonl")
    if not h:
        continue
    print("%s\n  people   %s\n  treasury %s\n  level    %s" % (os.path.basename(d.rstrip("/")),
          *[" ".join(str(x[k]) for x in h[::12]) for k in ("people", "treasury", "level")]))
    ev = collections.Counter((e["event"] + (" after paying" if e.get("paid") else "")) for e in rows(d, "districts.jsonl"))
    why = collections.Counter(re.sub(r"\d+", "#", e["reason"])[:70] for e in rows(d, "districts.jsonl") if e.get("reason"))
    rej = collections.Counter((re.split(r"[ :(]", n)[0], w) for x in rows(d, "decisions.jsonl") for n, w in x["rejected"])
    print("  districts %s; reasons %s\n  rejected %s" % (dict(ev), dict(why.most_common(4)),
          ", ".join("%s %s x%d" % (*k, v) for k, v in rej.most_common(6))))
