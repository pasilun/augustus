"""hands.py: sentinels that read a screen and return Candidates (with orders) for the arbiter. Pure: text in, candidates out.
Every candidate says why it exists in its name, so decisions.jsonl reads like a log."""
import re
from .arbiter import Cand
CRITICAL = {"Food Production": "food", "Prefectures": "fire", "Engineering": "collapse", "Water Services": "water",
            "Health and Education": "health"}
def labour(text):
    """A critical sector short of workers and without priority gets priority (survival): a farm without workers starves the city."""
    out = []
    for name, state, need, have in re.findall(r"^- ([A-Za-z &/]+?): (priority|no priority), need (\d+), have (\d+)", text, re.M):
        if name in CRITICAL and state == "no priority" and int(need) > int(have):
            out.append(Cand("labour priority %s (%s of %s)" % (name, have, need), "survival", 0, 0, 10.0,
                            [{"do": "labour", "sector": CRITICAL[name], "priority": 2}]))
    return out
def gods(text, months_since_limit=12):
    """Each god under mood 40, or under 55 with a festival more than a year ago, gets a small festival (survival)."""
    out = []
    for god, mood, months in re.findall(r"- (Ceres|Neptune|Mercury|Mars|Venus): mood (\d+)/100, coverage \d+%, wrath bolts \d+, (\d+) months since a festival", text):
        mood, months = int(mood), int(months)
        if mood < 40 or (mood < 55 and months >= months_since_limit):
            out.append(Cand("festival %s (mood %d)" % (god, mood), "survival", 250, 0, 100.0 - mood,
                            [{"do": "festival", "god": god.lower(), "size": "small"}]))
    return out
def crime(overlay_text, x0=0, y0=0):
    """The house with the highest crime risk (5 or more) gets a prefecture beside it (safety)."""
    best = None
    for m in re.finditer(r"^y\s*(\d+) (.*)$", overlay_text, re.M):
        for dx, ch in enumerate(m[2]):
            if ch.isdigit() and int(ch) >= 5 and (best is None or int(ch) > best[0]):
                best = (int(ch), x0 + dx, int(m[1]))
    if not best:
        return []
    return [Cand("prefecture for crime %d at (%d,%d)" % best, "safety", 30, 6, float(best[0]),
                 [{"do": "build", "type": "prefecture", "x": best[1], "y": best[2], "reach": True}])]
def health(text, sickness_messages, grp_xy):
    """Sickness messages in the quarter and a health advice about baths or clinics: build one beside the largest house group (safety)."""
    out = []
    m = re.search(r"city health (\d+)/100", text)
    h = int(m[1]) if m else 100
    if grp_xy is None or (sickness_messages < 2 and h >= 60):
        return out
    adv = text.lower()
    b = "baths" if "bath" in adv else "doctor" if ("clinic" in adv or "doctor" in adv) else "hospital" if "hospital" in adv else None
    if b:
        out.append(Cand("%s for health %d, %d sickness messages" % (b, h, sickness_messages), "safety", 100, 8, 5.0,
                        [{"do": "build", "type": b, "x": grp_xy[0], "y": grp_xy[1], "reach": True}]))
    return out
def food(housing_text, labour_text):
    """Houses short of food with farms short of workers: handled by labour(); with farms fully staffed and food at 0 months the
    answer is a granary or imports, which needs a route: reported as a candidate-less alert string."""
    m = re.search(r"Food: (\d+) months in store; .*?(\d+) farms or wharves \((\d+) fully staffed\)", housing_text)
    if m and int(m[1]) == 0 and int(m[3]) < int(m[2]):
        return ["farms %s of %s staffed with 0 months of food" % (m[3], m[2])]
    return []
