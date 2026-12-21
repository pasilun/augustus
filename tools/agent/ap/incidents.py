"""incidents.py: names what happened to a city from its message list, so a death is explained without reading code.
Message types are from src/city/message.h."""
from . import screens
NAMES = {
    11: ("riot", "crime"), 12: ("fire", "fire"), 13: ("collapse", "collapse"), 14: ("destroyed building", "collapse"),
    16: ("city in debt", "money"), 17: ("city in debt again", "money"), 18: ("city still in debt", "money"),
    19: ("Caesar's wrath", "caesar"), 22: ("local uprising", "invasion"), 23: ("barbarian attack", "invasion"),
    24: ("Caesar's army attacks", "caesar"), 26: ("enemies closing", "invasion"), 27: ("enemies at the door", "invasion"),
    33: ("request refused", "caesar"), 34: ("request refused, overdue", "caesar"), 36: ("unemployment", "labour"),
    37: ("workers needed", "labour"), 41: ("wrath of Ceres", "god"), 42: ("wrath of Neptune (no sea trade)", "god"),
    43: ("wrath of Mercury", "god"), 44: ("wrath of Mars (no military)", "god"), 45: ("wrath of Venus", "god"),
    46: ("people disgruntled", "mood"), 47: ("people unhappy", "mood"), 48: ("people angry", "mood"),
    49: ("not enough food", "food"), 50: ("food not delivered", "food"), 52: ("theft", "money"),
    55: ("gods unhappy", "god"), 62: ("earthquake", "scenario"), 63: ("gladiator revolt", "scenario"),
    70: ("contaminated water", "health"), 81: ("wrath of Neptune", "god"), 82: ("wrath of Mars", "god"),
    101: ("gods wrathful", "god"), 103: ("disease", "health"), 114: ("enemy army attack", "invasion"),
    28: ("Caesar requests goods", "caesar"), 29: ("Caesar requests money", "caesar"), 30: ("Caesar requests army", "caesar"),
    65: ("land trade disrupted", "trade"), 66: ("sea trade disrupted", "trade"), 67: ("land trade disrupted", "trade"),
    151: ("looting", "crime"), 155: ("sickness", "health"),
    122: ("soldiers starving", "defence"), 156: ("Caesar's anger", "caesar"),
}
SERIOUS = {151, 155, 11, 12, 13, 16, 19, 22, 23, 24, 27, 41, 42, 43, 44, 45, 62, 63, 70, 81, 82, 101, 103, 114, 156}
QUIET = {89, 96,97,98,99,100,125,133,134, 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 31, 32, 35, 38, 39, 40, 68, 69, 126, 127, 128, 129, 130, 160}  # population milestones, festivals, wages, reminders, quarterly letters
def named(msgs):
    """Every message is named; a type not in NAMES is kept as 'unknown message N' and counted as serious, so a new kind of
    disaster is never silent."""
    out = []
    for m in msgs:
        n = NAMES.get(m["type"])
        if n:
            out.append({**m, "name": n[0], "kind": n[1], "serious": m["type"] in SERIOUS})
        elif m["type"] not in QUIET:
            out.append({**m, "name": "unknown message %d" % m["type"], "kind": "unknown", "serious": True})
    return out
def new_since(msgs, seen):
    """seen = set of (type, year, month, p1, p2) already reported; returns the new named messages, updating seen."""
    out = []
    for m in named(msgs):
        key = (m["type"], m["year"], m["month"], m["p1"], m["p2"])
        if key not in seen:
            seen.add(key); out.append(m)
    return out
def cause(msgs, people_before, people_now):
    """One line: the likely cause of a population fall, from the newest serious messages."""
    if not people_before or people_now >= 0.9 * people_before:
        return None
    ser = [m for m in named(msgs) if m["serious"]]
    if not ser:
        return "people fell %d%% with no serious message" % round(100 * (1 - people_now / people_before))
    kinds = sorted({m["name"] for m in ser[:6]})
    return "people fell %d%%; recent: %s" % (round(100 * (1 - people_now / people_before)), ", ".join(kinds))
