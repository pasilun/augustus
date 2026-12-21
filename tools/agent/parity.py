#!/usr/bin/env python3
"""parity.py: old against new, per city, at the end of the run: built, refused, people, treasury, favour, culture, prosperity.
Prints a line per city and DIFF markers for any value more than 10% apart."""
import json, os
def last(d):
    r = [json.loads(l) for l in open(os.path.join(d, "autopilot.jsonl"))]
    h = [json.loads(l) for l in open(os.path.join(d, "history.jsonl"))]
    e = h[-1]
    return {"built": sum(x["built"] for x in r[-1:]), "refused": r[-1]["refused"], "people": e["people"], "treasury": e["treasury"],
            "favour": e["favour"], "culture": e["culture"], "prosperity": e["prosperity"], "fin": os.path.exists(os.path.join(d, "DONE"))}
for city in ("Lugdunum", "Mediolanum", "Tarsus", "Valentia", "Syracusae"):
    try:
        o, n = last("/tmp/nm/parity-old-" + city), last("/tmp/nm/parity-new-" + city)
    except Exception as e:
        print(city, "missing:", e); continue
    diffs = [k for k in ("built", "people", "treasury", "favour", "culture", "prosperity") if abs(n[k] - o[k]) > 0.1 * max(abs(o[k]), 1)]
    print("%-11s old %s | new %s | %s" % (city, " ".join("%s=%s" % (k, o[k]) for k in ("built", "refused", "people", "treasury", "favour", "culture", "prosperity")),
          " ".join("%s=%s" % (k, n[k]) for k in ("built", "refused", "people", "treasury", "favour", "culture", "prosperity")), ("DIFF " + ",".join(diffs)) if diffs else "same within 10%"))
