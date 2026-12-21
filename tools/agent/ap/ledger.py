"""ledger.py: one row per quarter in ledger.jsonl: what the city looks like (ratings, money, housing, food) and the
named incidents of the quarter. The arbiter (step 5) and an LLM directive writer read these rows, not raw screens."""
import json
from . import screens, incidents
def row(m, rat_t, fin_t, hou_t, msgs, new):
    r, f, h = screens.ratings(rat_t), screens.finance(fin_t), screens.housing(hou_t)
    return {"m": m, "people": (r["population"] or (None, None))[0], "target_people": (r["population"] or (None, None))[1],
            "culture": r["culture"][0] if r.get("culture") else None, "prosperity": r["prosperity"][0] if r.get("prosperity") else None,
            "peace": r["peace"][0] if r.get("peace") else None, "favour": r["favour"][0] if r.get("favour") else None,
            "treasury": f["treasury"], "tax": f["tax"], "net": f["net"], "food_months": h["food_months"], "level": h["level"],
            "worst_group": max(h["groups"], key=lambda g: g["people"])["need"][:60] if h["groups"] else None,
            "incidents": [x["name"] for x in new]}
def append(fh, rw):
    fh.write(json.dumps(rw) + "\n"); fh.flush()
