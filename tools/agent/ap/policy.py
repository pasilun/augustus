"""policy.py: how the city is governed, as one short list of settings a player would recognise. The defaults are today's behaviour;
--policy FILE (or C3_POLICY) names a JSON object with the settings to change. The policy in force is written to RUNDIR/policy.json.
The rules on workers, the way in and putting back what fell are not settings."""
import json, os
# name: (default, lowest, highest, in plain words). None as a default: left as the city has it. Whole numbers unless the default is a fraction.
SETTINGS = {
    "reserve": (3000, 0, 20000, "Dn kept for problems; new services and growth are paid from what is above it"),
    "payback_years": (1.0, 0.25, 10.0, "years of surplus a new building may cost, while money is not idle"),
    "services_a_quarter": (3, 1, 12, "how many new services a quarter in good years (one in others)"),
    "growth_a_quarter": (3, 1, 12, "how many farms, workshops and culture buildings a quarter in good years (one in others)"),
    "growth_first": (0, 0, 1, "1: growth is paid before better services"),
    "people_waiting": (0, 0, 1000, "how many people must wait for a service before it is built"),
    "labour_slack": (0.02, -0.1, 0.2, "share of all jobs that may stand empty before services wait for workers; below 0: that many are kept free"),
    "wages_over_rome": (None, -8, 12, "wages, Dn above what Rome pays"),
    "homes_a_quarter": (0, 0, 40, "house lots added a quarter beside the old ones when workers are short and few homes stand empty"),
    "tax_max": (10, 4, 20, "the highest tax rate a loss year may lead to"),
    "tax_cut_above": (None, 0, 100000, "Dn in the treasury above which a year in profit lowers the tax by one"),
    "festivals_a_year": (1, 0, 6, "festivals a year for the least content god, besides those for an angry one"),
    "export_floor_months": (2, 0, 24, "months of the city's own use kept in store before a good is exported"),
    "jobs_above_unemployment": (10, 0, 50, "percent unemployed above which workshops are built"),
    "food_months": (3, 0, 12, "months of food in store under which farms are built"),
}
DEFAULT = {k: v[0] for k, v in SETTINGS.items()}


def check(d):
    """The full policy from the settings that differ from the default; ValueError for an unknown name or a bad value."""
    if not isinstance(d, dict):
        raise ValueError("a policy is a JSON object")
    out = dict(DEFAULT)
    for k, v in d.items():
        if k not in SETTINGS:
            raise ValueError("unknown setting %s; the names are %s" % (k, ", ".join(SETTINGS)))
        default, low, high, _ = SETTINGS[k]
        if v is None and default is None:
            continue
        kinds = (int, float) if isinstance(default, float) else (int,)
        if isinstance(v, bool) or not isinstance(v, kinds) or not low <= v <= high:
            raise ValueError("%s must be a %snumber from %s to %s, not %r" % (k, "" if float in kinds else "whole ", low, high, v))
        out[k] = v
    return out


def load(path=None):
    path = path or os.environ.get("C3_POLICY")
    if not path:
        return dict(DEFAULT)
    with open(path) as f:
        return check(json.load(f))


def into_directive(p, directive):
    """The directive with the policy's settings in it (used when no directive file is given; a file has the last word)."""
    order = ["survival", "safety", "growth", "gating"] if p["growth_first"] else directive["class_order"]
    return dict(directive, reserve_dn=p["reserve"], tax_max=p["tax_max"], export_floor_months=p["export_floor_months"], class_order=order)


def festival_months(n):
    """The months of the year (0-11 since the start) with a planned festival: the fourth, and the others spread evenly."""
    return {(3 + 12 * k // n) % 12 for k in range(n)}
