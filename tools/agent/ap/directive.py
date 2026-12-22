"""directive.py: the arbiter's priorities as plain JSON. The default is written from the manual and plan v4's rules;
an LLM may later write the same JSON (validated here) and nothing else."""
import json
CLASSES = ["survival", "safety", "gating", "growth"]
DEFAULT = {"reserve_dn": 3000, "class_order": CLASSES,
           "coverage_floor": {"fire": 0.9, "damage": 0.9, "water": 0.95, "gods": 1.0},
           "criterion_weights": {"Population": 1, "Culture": 1, "Prosperity": 1, "Peace": 1, "Favour": 1},
           "festival_months": 12, "tax_max": 10, "tax_mood_min": 70, "export_floor_months": 2,
           "loss_year_blocks": ["gating", "growth"], "max_picks": {"survival": 9, "safety": 2, "gating": 1, "growth": 1},
           "hands_off": ["fire_collapse"],   # hands that never run; fire_collapse is off because the bench fell from 16 to 14 with one collapse (s1)
           "allow_villas": False, "standing_orders": [], "note": "default"}
def validate(d):
    """Returns (directive, problems). Unknown keys are dropped, bad values fall back to the default; never raises."""
    out, bad = json.loads(json.dumps(DEFAULT)), []
    if not isinstance(d, dict):
        return out, ["not an object"]
    for k, v in d.items():
        if k not in DEFAULT:
            bad.append("unknown key %s" % k); continue
        if k == "class_order":
            if sorted(v) != sorted(CLASSES) or v[0] != "survival":
                bad.append("class_order must list all four classes with survival first"); continue
        elif k == "reserve_dn":
            if not isinstance(v, (int, float)) or not 0 <= v <= 20000:
                bad.append("reserve_dn out of range 0..20000"); continue
        elif k == "festival_months":
            if not isinstance(v, int) or not 1 <= v <= 48:
                bad.append("festival_months out of range 1..48"); continue
        elif k == "allow_villas":
            if not isinstance(v, bool):
                bad.append("allow_villas must be true or false"); continue
        elif k == "tax_max":
            if not isinstance(v, int) or not 0 <= v <= 25:
                bad.append("tax_max out of range"); continue
        elif k == "hands_off":
            if not isinstance(v, list) or any(not isinstance(x, str) for x in v):
                bad.append("hands_off must be a list of hand names"); continue
        elif k == "standing_orders":
            if not isinstance(v, list) or any(not isinstance(o, dict) or "do" not in o for o in v):
                bad.append("standing_orders must be a list of {do: ...}"); continue
        out[k] = v
    return out, bad
