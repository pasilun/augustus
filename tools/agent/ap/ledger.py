"""ledger.py: one row per quarter in ledger.jsonl: what the city looks like (ratings, money, housing, food) and the
named incidents of the quarter. The arbiter (step 5) and an LLM directive writer read these rows, not raw screens."""
import json, re
from . import screens, incidents, land, balance
GODS = ("ceres", "neptune", "mercury", "mars", "venus")
# which housing groups a service answers (matched against the group's need text, lower case)
SERVICE_WORDS = {"water": ("water",), "market": ("market", "food"), "health": ("health", "doctor", "clinic", "hospital", "barber", "bath"),
                 "education": ("education", "library", "school", "academy"), "entertainment": ("entertainment",)}
def workers(lab_t):
    """Per sector {need, have, priority} and the unemployed, from the labour screen."""
    w = {n.strip(): {"need": int(a), "have": int(b), "priority": p == "priority"}
         for n, p, a, b in re.findall(r"^- ([A-Za-z &/]+?): (priority|no priority), need (\d+), have (\d+)", lab_t, re.M)}
    un = re.search(r"(\d+) unemployed", lab_t)
    return {"sectors": w, "unemployed": int(un[1]) if un else None}
def gods(rel_t):
    """Per god {mood, coverage, wrath, since} from the religion screen."""
    return {g.lower(): {"mood": int(a), "coverage": int(b), "wrath": int(c), "since": int(d)}
            for g, a, b, c, d in re.findall(r"^- (\w+): mood (\d+)/100, coverage (\d+)%, wrath bolts (\d+), (\d+) months since a festival", rel_t, re.M)}
def risk(risk_t):
    """Worst fire and damage values (fire at 100, collapse at 200) and the URGENT count."""
    out = {"fire_max": None, "damage_max": None, "urgent": None}
    if not risk_t.strip():
        return out
    sec, urgent = None, 0
    for ln in risk_t.splitlines():
        if ln.startswith("Fire risk"):
            sec = "fire_max"; out[sec] = 0
        elif ln.startswith("Damage"):
            sec = "damage_max"; out[sec] = 0
        m = re.search(r"(\d+) URGENT", ln)
        if m:
            urgent += int(m[1])
        m = re.match(r"- .* at \(\d+,\d+\): (\d+)", ln)
        if m and sec:
            out[sec] = max(out[sec], int(m[1]))
    out["urgent"] = urgent
    return out
def coverage(h, g, rk):
    """0-100 per service: the share of people whose house is NOT held back by that need (housing groups), the religion
    coverage per god, and fire and damage as the room left below the worst building (fire at 100, collapse at 200)."""
    tot = h["people"] or 0
    cov = {}
    for svc, words in SERVICE_WORDS.items():
        held = sum(x["people"] for x in h["groups"] if any(w in x["need"].lower() for w in words))
        cov[svc] = round(100 * (1 - held / tot)) if tot else None
    for god in GODS:
        cov[god] = g[god]["coverage"] if god in g else None
    cov["fire"] = None if rk["fire_max"] is None else max(0, 100 - rk["fire_max"])
    cov["damage"] = None if rk["damage_max"] is None else max(0, 100 - rk["damage_max"] // 2)
    return cov
def future(scen_t):
    """Scripted invasions and visible requests from the scenario screen."""
    inv = [{"year": int(y), "month": int(mo), "soldiers": [int(lo), int(hi)]}
           for y, mo, lo, hi in re.findall(r"Scenario invasion: year (-?\d+) month (\d+), (\d+)-(\d+) soldiers", scen_t)]
    return {"invasions": len(inv), "next_invasion": inv[0] if inv else None, "requests": len(re.findall(r"^Scenario request:", scen_t, re.M))}
def row(m, rat_t, fin_t, hou_t, msgs, new, lab_t="", rel_t="", risk_t="", scen_t="", grid=None, pop_t=""):
    r, f, h = screens.ratings(rat_t), screens.finance(fin_t), screens.housing(hou_t)
    g, rk = gods(rel_t), risk(risk_t)
    room, mig = re.search(r"room for (\d+) more", pop_t), re.search(r"Migration (-?\d+)%", pop_t)
    return {"land": land.summary(land.survey(grid)) if grid else None, "workers": workers(lab_t), "coverage": coverage(h, g, rk), "gods": g, "risk": rk, "future": future(scen_t), "room": int(room[1]) if room else None, "migration": int(mig[1]) if mig else None,
            "culture_of": r.get("culture"), "prosperity_of": r.get("prosperity"), "m": m, "people": (r["population"] or (None, None))[0], "target_people": (r["population"] or (None, None))[1],
            "culture": r["culture"][0] if r.get("culture") else None, "prosperity": r["prosperity"][0] if r.get("prosperity") else None,
            "peace": r["peace"][0] if r.get("peace") else None, "favour": r["favour"][0] if r.get("favour") else None,
            "treasury": f["treasury"], "tax": f["tax"], "net": f["net"], "food_months": h["food_months"], "level": h["level"],
            "worst_group": max(h["groups"], key=lambda g: g["people"])["need"][:60] if h["groups"] else None,
            "incidents": [x["name"] for x in new]}
def for_arbiter(rw, treasury=None, directive=None):
    """What the arbiter reads from a ledger row: treasury, unemployed, last_net. A net above -300 counts as break-even; no
    finance reading leaves last_net None (unknown)."""
    net = rw.get("net")
    return {"treasury": rw.get("treasury") if treasury is None else treasury, "unemployed": (rw.get("workers") or {}).get("unemployed") or 0,
            "last_net": None if net is None else (net if net < -300 else 0),
            "surplus": net, "needs": balance.needs(rw, directive)}
def append(fh, rw):
    fh.write(json.dumps(rw) + "\n"); fh.flush()
