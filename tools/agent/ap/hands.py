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
def housing_strip(grid):
    """Best 2-wide strip (length 3-6, either way) of clear tiles with a road along a long side, near houses, away from industry."""
    best, bs = None, 0
    ok = ".,x"
    for (x, y), ch in list(grid.items()):
        if ch not in ok:
            continue
        for w, h in ((2, 3), (2, 4), (2, 5), (2, 6), (3, 2), (4, 2), (5, 2), (6, 2)):
            tiles = [(x + i, y + j) for i in range(w) for j in range(h)]
            if any(grid.get(t) not in tuple(ok) for t in tiles):
                continue
            ring = [(x + i, y + j) for i in range(-1, w + 1) for j in range(-1, h + 1) if (i, j) not in [(a, b) for a in range(w) for b in range(h)]]
            letters = [grid.get(t, "?") for t in ring]
            if any(c in "IfbPRSG" for c in letters):
                continue
            side = [(x + i, y - 1) for i in range(w)] + [(x + i, y + h) for i in range(w)] if w > h else [(x - 1, y + j) for j in range(h)] + [(x + w, y + j) for j in range(h)]
            if sum(grid.get(t) == "=" for t in side) < max(w, h):
                continue
            near = sum(grid.get((x + i, y + j)) in ("h", "H", "g") for i in range(-4, w + 4) for j in range(-4, h + 4))
            if near < 4:
                continue
            sc = len(tiles) + 2 * sum(grid[t] == "," for t in tiles) + near / 4 - sum(grid[t] == "x" for t in tiles) * 0.5
            if sc > bs:
                best, bs = (x, y, x + w - 1, y + h - 1), sc
    return best
def housing(look, scan, tried_strips, target, mood, treasury, bk, reserve=3000):
    """Housing strips (growth): when the city has little room left, people are below the population target, unemployment is
    under 10%, mood is 50 or more, the treasury is above max(reserve, half last year's spending) and last year's net was
    not worse than -300: up to 3 strips of vacant lots (a 2-wide strip with a road along a long side near houses), dragged as
    housing. One candidate holds all strips; key = ("strips", (strip, ...)) so the loop remembers them."""
    pop, lab = look("population"), look("labour")
    room = re.search(r"room for (\d+) more", pop)
    un = re.search(r"(\d+) unemployed \((\d+)%\)", lab)
    pm = re.search(r"(\d+) people in", pop)
    room = int(room[1]) if room else 999
    un = int(un[2]) if un else 0
    people = int(pm[1]) if pm else 0
    dyn = max(reserve, (bk[1] // 2) if bk else 0)
    if not (room < max(150, 0.1 * people) and (not target or people < target) and un < 10 and mood >= 50 and treasury > dyn and (not bk or bk[2] >= -300)):
        return []
    grid = scan()
    strips = []
    for _ in range(6):
        st = housing_strip(grid)
        if not st or st in tried_strips or st in strips:
            break
        strips.append(st)
        if len(strips) >= 3:
            break
        for x in range(st[0], st[2] + 1):
            for y in range(st[1], st[3] + 1):
                grid[(x, y)] = "h"
    if not strips:
        return []
    return [Cand("housing strips %s (room %d of %d people)" % (strips, room, people), "growth", 0, 0, 10.0,
                 [{"do": "drag", "what": "housing", "x1": s_[0], "y1": s_[1], "x2": s_[2], "y2": s_[3]} for s_ in strips],
                 key=("strips", tuple(strips)))]
def jobs(look, treasury, reserve=3000):
    """Unemployment over 10% (growth): a workshop whose raw material the city makes but that has none yet (Weapons from Iron,
    Furniture from Timber), on a plot with a road beside it. One candidate per good."""
    un = re.search(r"(\d+) unemployed \((\d+)%\)", look("labour"))
    if not un or int(un[2]) <= 10 or treasury <= reserve:
        return []
    sup, out = look("supply"), []
    for good, prodre, wk in (("Weapons", r"Weapons: raw Iron \((\d+) producers", "weapons_workshop"),
                             ("Furniture", r"Furniture: raw Timber \((\d+) producers", "furniture_workshop")):
        m = re.search(prodre, sup)
        line = next((l for l in sup.splitlines() if l.startswith("- " + good)), "")
        idle = re.search(r"workshops \((\d+) idle", line)
        if m and int(m[1]) > 0 and idle and int(idle[1]) == 0:
            xy = _site(look, wk)
            if xy:
                out.append(Cand("jobs: %s at (%d,%d), %s%% unemployed" % (wk, xy[0], xy[1], un[2]), "growth", 60, 0, float(un[2]),
                                [{"do": "build", "what": wk, "x": xy[0], "y": xy[1]}]))
    return out
NEEDS = [  # (text in the group's description, buildings to try in order)
    ("religious", ["temple_ceres", "temple_venus", "temple_mercury", "temple_mars", "temple_neptune"]),
    ("bath", ["baths"]), ("school", ["school"]), ("library", ["library"]), ("academy", ["academy"]),
    ("barber", ["barber"]), ("doctor", ["doctor"]), ("clinic", ["doctor"]), ("hospital", ["hospital"]),
    ("amphitheater", ["amphitheater"]), ("theater", ["theater"]), ("market", ["market"]), ("water", ["well"]),
    ("fountain", ["fountain"]),
]
def groups(text):
    out, cur = [], None
    for ln in text.splitlines():
        m = re.match(r"- (\d+) houses, (\d+) people: (.*)", ln)
        if m:
            cur = {"houses": int(m[1]), "people": int(m[2]), "need": m[3], "xy": []}; out.append(cur)
        elif cur is not None and "Houses at" in ln:
            cur["xy"] = [(int(a), int(b)) for a, b in re.findall(r"\((\d+),(\d+)\)", ln)]
    return out
WATER_NONE = "primitive of water"
def water(housing_text, tried, banned, q, m):
    """Water (survival): houses that 'do not have access to even the most primitive of water supplies' will decline and
    the city's health with them: a well beside the largest such group. Groups that only need better water (a fountain to
    evolve) stay with services (gating)."""
    out = []
    for g in sorted(groups(housing_text), key=lambda g: -g["people"]):
        if WATER_NONE in g["need"].lower() and g["xy"]:
            c = _want(g["people"], "water-" + g["need"][:30], ["well"], g["xy"], "service", tried, banned, q, m)
            if c:
                c.cls = "survival"; c.cost = 5; c.name = "water: " + c.name
                out.append(c)
    return out
def _want(people, key, opts, xys, kind, tried, banned, q, m):
    """One build want as a candidate, or None when every anchor was tried this two years or is banned after a failed outcome."""
    live = [(x, y) for (x, y) in xys[:3]
            if (key, x, y, m // 24) not in tried and not banned.get((key if kind != "entertainment" else "entertainment", x, y), 0) > q]
    if not live:
        return None
    cls = "growth" if kind == "culture" else "gating"
    return Cand("%s %s@%d,%d" % (kind, opts[0], live[0][0], live[0][1]), cls, 60, 0, float(people),
                [{"do": "want", "key": key, "kind": kind, "opts": list(opts), "xys": live, "people": people}])
def services(housing_text, tried, banned, q, m, ent=True):
    """What the largest stuck housing groups wait for (gating): temple, baths, school, library, academy, barber, doctor,
    hospital, amphitheater, theater, market, well, fountain from NEEDS; groups that want entertainment get the bundle
    (amphitheater, actor colony, gladiator school, theater). One candidate per group, anchored at its houses. The loop's
    executor dry-runs each build with `check` first and records it for the two-quarter outcome test."""
    out = []
    for g in [g for g in sorted(groups(housing_text), key=lambda g: -g["people"]) if g["xy"]]:
        need = g["need"].lower()
        if WATER_NONE in need:
            continue                       # houses with no water at all are the water hand's (survival)
        if "entertainment" in need and ent:
            c = _want(g["people"], "entertainment", ["amphitheater", "actor_colony", "gladiator_school", "theater"], g["xy"], "entertainment", tried, banned, q, m)
        else:
            opts = next((b for k, b in NEEDS if k in need), None)
            c = _want(g["people"], need[:40], opts[:1] if opts[0] != "temple_ceres" else opts, g["xy"], "service", tried, banned, q, m) if opts else None
        if c:
            out.append(c)
    return out
CULTURE_WORDS = (("academ", "academy"), ("librar", "library"), ("school", "school"), ("theat", "theater"),
                 ("temple", "temple_mercury"), ("religio", "temple_neptune"))
def culture(ratings_text, housing_text, tried, banned, q, m):
    """Culture is a win criterion (growth): when it is under its target, build what the ratings advisor names in its reason
    (academy, library, school, theater, temple), anchored at the largest stuck housing group. One candidate per named building."""
    rl = ratings_text.lower()
    cm = re.search(r"culture (\d+)/(\d+)", rl)
    gs = [g for g in sorted(groups(housing_text), key=lambda g: -g["people"]) if g["xy"]]
    if not (gs and cm and int(cm[1]) < int(cm[2])):
        return []
    reason = rl.split("culture", 1)[1][:200]
    out = []
    for word, b in CULTURE_WORDS:
        if word in reason:
            c = _want(1, "cult-" + b, [b], gs[0]["xy"], "culture", tried, banned, q, m)
            if c:
                out.append(c)
    return out
def tax(finance_text, mood, tax_max=10, tax_mood_min=70, old_tax=True):
    """Tax (gating): after a loss year (net under 0) raise the tax rate by one, up to tax_max, when the people's mood is at least
    tax_mood_min (raising taxes angers them). old_tax=True raises whatever the share of people registered; False only when
    90% or more are registered (the tax-gate arm)."""
    t = re.search(r"tax (\d+)% \((\d+)% of people registered", finance_text)
    net = re.search(r"net (-?\d+)\.", finance_text)          # only a negative net matches: the sign of a positive one is "+"
    if not (t and net and int(net[1]) < 0):
        return []
    rate, reg = int(t[1]), int(t[2])
    if rate >= tax_max or mood < tax_mood_min or not (old_tax or reg >= 90):
        return []
    return [Cand("tax %d -> %d (net %s, %d%% registered, mood %d)" % (rate, rate + 1, net[1], reg, mood), "gating", 0, 0, 2.0,
                 [{"do": "tax", "value": rate + 1}])]
def forum(finance_text, look, scan):
    """Forum (gating): a loss year with under 90% of people registered for tax and 8 or more houses no collector reaches (the tax
    overlay shows 0): a forum on the nearest of 3 plots with a road beside it to the most crowded uncovered spot. The order
    first_of builds the first plot the game accepts."""
    t = re.search(r"\((\d+)% of people registered", finance_text)
    net = re.search(r"net (-?\d+)\.", finance_text)
    if not (t and net and int(net[1]) < 0 and int(t[1]) < 90):
        return []
    zeros = [xy for xy, ch in scan().items() if ch == "0"]
    if len(zeros) < 8:
        return []
    zs = set(zeros)
    ax, ay = max(zeros, key=lambda p: sum(((p[0] + i, p[1] + j) in zs) for i in range(-8, 9) for j in range(-8, 9)))
    cand = []
    for ln in look("sites", "forum", str(ax), str(ay)).splitlines():
        m = re.match(r"- \((\d+),(\d+)\): fits now, road beside it", ln)
        if m:
            cand.append((abs(int(m[1]) - ax) + abs(int(m[2]) - ay), int(m[1]), int(m[2])))
    if not cand:
        return []
    plots = sorted(cand)[:3]
    return [Cand("forum near (%d,%d), %d houses uncovered" % (ax, ay, len(zeros)), "gating", 100, 0, float(len(zeros)),
                 [{"do": "first_of", "orders": [{"do": "build", "what": "forum", "x": x, "y": y} for _, x, y in plots]}])]
def fire_collapse(look, tried, q, treasury):
    """Fire and collapse (safety). From `look risk`: a prefecture beside the worst building whose fire risk is URGENT or at 60% or
    more of the limit (100), an engineers post for damage likewise (limit 200). One building per kind per call; a 10x10 block
    that got one in the last 4 quarters is left alone. `tried` maps (building, x // 10, y // 10) to the quarter. Needs 400 Dn.
    The default directive lists it under hands_off (it cost criteria in the bench); the loop skips it unless that is changed."""
    if treasury < 400:
        return []
    txt, out = look("risk"), []
    for head, limit, b in (("Fire risk", 100, "prefecture"), ("Damage", 200, "engineers_post")):
        part = txt.split(head, 1)[1].split("\n\n")[0] if head in txt else ""
        part = part.split("Damage:")[0] if head == "Fire risk" else part
        for ln in part.splitlines():
            m = re.match(r"- (URGENT )?(.+?) at \((\d+),(\d+)\): (\d+)", ln)
            if not m or (not m[1] and int(m[5]) < 0.6 * limit):
                continue
            x, y = int(m[3]), int(m[4])
            if tried.get((b, x // 10, y // 10), -99) > q - 4:
                continue
            out.append(Cand("%s beside %s at (%d,%d), risk %s" % (b, m[2], x, y, m[5]), "safety", 30, 6 if b == "prefecture" else 5,
                            float(m[5]) / limit * 10, [{"do": "build", "type": b, "x": x, "y": y, "reach": True}],
                            key=("safety", b, x // 10, y // 10)))
            break
    return out
WRATH = {41: "ceres", 42: "neptune", 43: "mercury", 44: "mars", 45: "venus", 81: "neptune", 82: "mars"}
def curse(new_messages, treasury, look=None):
    """A god's wrath arrived this month (survival): a festival for that god at once (large when the treasury is 2,000 or more, else
    small), plus the god's own repair. Ceres stops the farms: a food import if the supply screen shows food short and a route sells
    one (needs `look`; allowed even with --imports off, a starving city is worse than a bought load). Mercury (warehouses and granaries
    lose goods) and Neptune (ships sink) have no repair in the game's orders: an alert candidate with no orders, so the decision is
    logged. Wrath of Mars with no military is an alert too."""
    out, seen = [], set()
    for msg in new_messages:
        god = WRATH.get(msg["type"])
        if not god or god in seen:
            continue
        seen.add(god)
        size = "large" if treasury >= 2000 else "small"
        out.append(Cand("wrath of %s: %s festival" % (god, size), "survival", 500 if size == "large" else 250, 0, 200.0,
                        [{"do": "festival", "god": god, "size": size}]))
        if god == "ceres" and look is not None:
            out += food(look, treasury, reserve=500)
        elif god in ("mercury", "neptune", "mars"):
            out.append(Cand("ALERT wrath of %s: no repair order exists (%s)" % (god, {"mercury": "stores lose goods", "neptune": "ships sink", "mars": "legions cursed"}[god]),
                            "survival", 0, 0, 1.0, []))
    return out
INVASION_MSGS = {22, 23, 26, 27, 114}
def defence(scenario_text, new_messages, year, month, labour_text, housing_text, military_text=""):
    """Defence (survival). Triggered by an invasion in `look scenario` due within 12 months, or this month's invasion messages
    (local uprising, barbarian attack, enemies closing / at the door, enemy army attack). Answer: labour priority for the
    Military sector (soldiers must be staffed) unless it has one, and a tower (150 Dn, 6 workers) beside the largest house group
    unless the military advisor already counts 2 or more towers. Forts and walls need placements the sites screen does not offer yet."""
    due = []
    for y, mo, lo, hi in re.findall(r"Scenario invasion: year (-?\d+) month (\d+), (\d+)-(\d+) soldiers", scenario_text):
        left = (int(y) - year) * 12 + (int(mo) - month)
        if 0 <= left <= 12 and int(hi) > 0:
            due.append((left, int(hi)))
    msgs = [x for x in new_messages if x["type"] in INVASION_MSGS]
    if not due and not msgs:
        return []
    why = ("invasion of up to %d soldiers in %d months" % (due[0][1], due[0][0])) if due else msgs[0]["name"]
    out = []
    if not re.search(r"- Military: priority", labour_text):
        out.append(Cand("defence (%s): military labour priority" % why, "survival", 0, 0, 100.0, [{"do": "labour", "sector": "military", "priority": 2}]))
    tw = re.search(r"(\d+) towers", military_text)
    gs = [g for g in sorted(groups(housing_text), key=lambda g: -g["people"]) if g["xy"]]
    if gs and not (tw and int(tw[1]) >= 2):
        x, y = gs[0]["xy"][0]
        out.append(Cand("defence (%s): tower at (%d,%d)" % (why, x, y), "survival", 150, 6, 50.0, [{"do": "build", "type": "tower", "x": x, "y": y, "reach": True}]))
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
def food(look, treasury, reserve=1500):
    """Food (survival). Only the supply screen's FOOD IS SHORT line counts (the housing line "0 months in store" is also 0 on
    cities whose granaries hold food). With farms short of workers the labour hand's priority is the answer, so nothing is
    added here; with the farms fully staffed and a route that sells a food: import 15 loads of it, when the treasury is above
    `reserve`. The loop runs this only when the --imports flag is on (off by default: imports bankrupted Lugdunum)."""
    short = re.search(r"FOOD IS SHORT[^.]*sells (\w+) at", look("supply"))
    if not short or treasury <= reserve:
        return []
    f = re.search(r"(\d+) farms or wharves \((\d+) fully staffed\)", look("housing"))
    if f and int(f[2]) < int(f[1]):
        return []
    g = short.group(1).lower()
    return [Cand("food import %s (food short, farms staffed)" % g, "survival", 0, 0, 50.0,
                 [{"do": "trade", "good": g, "set": "import", "amount": 15}])]
