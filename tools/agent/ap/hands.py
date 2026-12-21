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
def gods(text, yearly=False, treasury=None, yearly_reserve=1200, months_since_limit=12):
    """Festivals (survival). A god's mood falls with the months since its last festival and a low mood gathers wrath (Ceres' wrath
    cursed Lugdunum's farms and wiped the city). Emergency: any god under mood 40, or under 55 a year after its last festival.
    Yearly (yearly=True, once a year in the loop): the lowest-mood god, unless it is content (mood >= 75, no wrath bolts, festival
    within 24 months), and only when the treasury (if given) is at least yearly_reserve."""
    gods = [(int(m[2]), m[1], int(m[4]), int(m[3])) for m in re.finditer(
        r"- (Ceres|Neptune|Mercury|Mars|Venus): mood (\d+)/100, coverage \d+%, wrath bolts (\d+), (\d+) months since a festival", text)]
    # gods holds (mood, name, months, bolts)
    out, seen = [], set()
    for mood, god, months, bolts in sorted(gods):
        if mood < 40 or (mood < 55 and months >= months_since_limit):
            out.append(Cand("festival %s (mood %d)" % (god, mood), "survival", 250, 0, 100.0 - mood,
                            [{"do": "festival", "god": god.lower(), "size": "small"}]))
            seen.add(god)
    if yearly and gods and (treasury is None or treasury >= yearly_reserve):
        mood, god, months, bolts = min(gods)
        if god not in seen and not (mood >= 75 and bolts == 0 and months < 24):
            out.append(Cand("festival %s (yearly, mood %d)" % (god, mood), "survival", 250, 0, 100.0 - mood,
                            [{"do": "festival", "god": god.lower(), "size": "small"}]))
    return out
GIFT_SIZES = ("lavish", "generous", "modest")
def favour(fav, target, month, last_gift, gifts=True):
    """Gifts (survival). Caesar's army comes at favour <= 10. Sentinel: favour <= 25 and no gift in the last 3 months. Yearly
    (month % 12 == 6): favour under max(40, target + 10) (with gifts off: max(40, target)). The order {"do": "gift_best"} is
    run by the loop as the largest of lavish, generous, modest that Caesar's savings allow; gifts are paid from his savings,
    not the treasury, so cost is 0."""
    if fav is None:
        return []
    why = None
    if gifts and fav <= 25 and month - last_gift >= 3:
        why = "sentinel"
    elif month % 12 == 6 and fav < max(40, (target or 0) + (10 if gifts else 0)):
        why = "yearly"
    if not why:
        return []
    return [Cand("gift (favour %d, %s)" % (fav, why), "survival", 0, 0, 100.0 - fav, [{"do": "gift_best"}])]
CHAINS = {"Pottery": ("clay_pit", "pottery_workshop"), "Oil": ("olives_farm", "oil_workshop"),
          "Furniture": (None, "furniture_workshop"), "Weapons": ("iron_mine", "weapons_workshop")}
def _site(look, name):
    for ln in look("sites", name).splitlines():
        m = re.match(r"- \((\d+),(\d+)\): fits now, road beside it", ln)
        if m:
            return int(m[1]), int(m[2])
    return None
def chains(look, tried):
    """A good that houses use and the city makes none of (growth): the raw producer first, then the workshop, each on a plot
    with a road beside it. `tried` is a set of (good, building) the loop has already built or refused for a reason other than money."""
    out = []
    for ln in look("supply").splitlines():
        m = re.match(r"- (\w+): raw \w+ \((\d+) producers.*?; (\d+) workshops", ln)
        if not m or m[1] not in CHAINS or "HOUSES USE IT" not in ln:
            continue
        raw, work = CHAINS[m[1]]
        for need, b in ((int(m[2]) == 0 and "the land has none" not in ln, raw), (int(m[3]) == 0, work)):
            if need and b and (m[1], b) not in tried:
                xy = _site(look, b)
                if xy:
                    out.append(Cand("chain %s: %s at (%d,%d)" % (m[1], b, xy[0], xy[1]), "growth", 60, 0, 5.0,
                                    [{"do": "build", "what": b, "x": xy[0], "y": xy[1]}], key=(m[1], b)))
    return out
FLOOR_GOODS = ("pottery", "furniture", "oil", "wine")
def exports(look, floor_months=2):
    """Export floor (gating). A good houses use (and wait for: 'supplies of <good>' on the housing screen) that is being exported
    keeps `floor_months` of this year's use in the warehouses: the trade is set to export only what is above that floor (the
    order's amount). It never stops the export outright, so a surplus still earns money."""
    sup, hou = look("supply"), look("housing").lower()
    out = []
    for ln in sup.splitlines():
        g = re.match(r"- (\w+):", ln)
        if not (g and "HOUSES USE IT" in ln and "; export," in ln and g[1].lower() in FLOOR_GOODS
                and re.search(r"supplies of %s" % g[1].lower(), hou)):
            continue
        u = re.findall(r"; (\d+) in warehouses; made (\d+), used (\d+)", ln)
        used = int(u[-1][2]) if u else 0
        floor = max(2, -(-used * floor_months // 12))
        out.append(Cand("export floor %s: keep %d (used %d this year)" % (g[1], floor, used), "gating", 0, 0, 3.0,
                        [{"do": "trade", "good": g[1].lower(), "set": "export", "amount": floor}]))
    return out
def imports(look, last_net, treasury, reserve=1500):
    """A raw material the land lacks, which a route sells, with workshops idle for lack of it (growth): import 15 loads a year.
    Only when last year's net was above 0 (a bought good bankrupted Lugdunum at -24,524) and the treasury is above `reserve`;
    one good per call, the one with the most idle workshops. Food is not handled here (4.13)."""
    if last_net is None or last_net <= 0 or treasury <= reserve:
        return []
    best = None
    for ln in look("supply").splitlines():
        for good, prod, rest in re.findall(r"raw (\w+) \((\d+) producers, (\d+) in warehouses[^)]*a route sells it\)", ln):
            idle = re.search(r"(\d+) workshops \((\d+) idle for lack of raw material", ln)
            if int(prod) == 0 and idle and int(idle[2]) > 0 and int(rest) < 15 and (best is None or int(idle[2]) > best[0]):
                best = (int(idle[2]), good.lower())
    if not best:
        return []
    return [Cand("import %s (%d workshops idle)" % (best[1], best[0]), "growth", 100, 0, float(best[0]),
                 [{"do": "trade", "good": best[1], "set": "import", "amount": 15}])]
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
