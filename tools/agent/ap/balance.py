"""balance.py: what the city lacks most. needs(row, directive) rates each thing the hands can supply from 0 (fine) to 1
(badly short), from one ledger row. The arbiter takes the candidates of a class in this order. The scenario's targets only
weigh what matters (criterion_weights); they are not the aim."""
from . import directive as _d
def _clip(x, hi=1.0):
    return max(0.0, min(hi, x))
def _gap(rw, key, name, weights):
    """How far a rating is under its target (0-1), weighted."""
    v = rw.get(key)
    if not v or not v[1]:
        return 0.0
    return _clip((v[1] - v[0]) / v[1]) * weights.get(name, 1)
def needs(rw, directive=None):
    d = directive or _d.DEFAULT
    w, floor = d["criterion_weights"], d["coverage_floor"]
    cov, land_w = rw.get("coverage") or {}, rw.get("workers") or {}
    people, un = rw.get("people") or 0, land_w.get("unemployed") or 0
    have = sum(s["have"] for s in (land_w.get("sectors") or {}).values())
    pct = 100 * un / (have + un) if have + un else 0
    jobs = _clip((pct - 5) / 15)
    if (rw.get("migration") or 0) < 0 and pct > 5:
        jobs = 1.0                                   # people are leaving for want of work
    # housing: little room left is the need; a population under target weighs it up, idle hands put it off
    room = rw.get("room")
    short = _clip(1 - room / (0.15 * people)) if room is not None and people else 0.0
    target = rw.get("target_people")
    under = _clip((target - people) / target) * w.get("Population", 1) if target else 0.0
    housing = short * _clip(0.5 + 2 * under) * (1 - jobs)
    months = rw.get("food_months")
    food = 0.4 * _clip((3 - months) / 3) if months is not None else 0.0
    # a service under its floor (water, gods; the worst building for fire and damage), or culture under target
    water = [("water", "water"), ("fire", "fire"), ("damage", "damage")]
    under_floor = [floor[f] - cov[c] / 100 for f, c in water if f in floor and cov.get(c) is not None]
    under_floor += [floor["gods"] - cov[g] / 100 for g in ("ceres", "neptune", "mercury", "mars", "venus") if "gods" in floor and cov.get(g) is not None]
    services = max(_clip(max(under_floor, default=0), 0.4), _clip(_gap(rw, "culture_of", "Culture", w), 0.5))
    net = rw.get("net")
    money = 0.4 if net is not None and net < -300 else 0.0
    prosperity = _clip(2 * _gap(rw, "prosperity_of", "Prosperity", w), 0.8)          # a rating, not a blocker
    return {"housing": round(housing, 2), "jobs": round(jobs, 2), "food": round(food, 2), "services": round(services, 2),
            "money": money, "prosperity": round(prosperity, 2)}
def ranked(n):
    return sorted(n, key=lambda k: -n[k])
