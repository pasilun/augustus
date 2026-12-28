"""hands.py: sentinels that read a screen and return Candidates (with orders) for the arbiter. Pure: text in, candidates out.
Every candidate says why it exists in its name, so decisions.jsonl reads like a log."""
import re
from .arbiter import Cand
from . import land, planner, replies
SECTORS = {"Water Services": "water", "Prefectures": "fire", "Engineering": "collapse", "Food Production": "food", "Governance/Religion": "religion",
           "Health and Education": "health", "Industry and Commerce": "industry", "Entertainment": "entertainment"}      # what a city needs, first to last
def labour(text):
    """When hands are short, the sectors get them in the order of SECTORS (survival), so that no sector stands empty while a less needed one is full."""
    rows = {name: (int(need), int(have)) for name, need, have in re.findall(r"^- ([A-Za-z &/]+?): (?:no )?priority, need (\d+), have (\d+)", text, re.M)}
    rows = [(SECTORS[n], *rows[n]) for n in SECTORS if n in rows]
    short = next((i for i, (_, need, have) in enumerate(rows) if have < need), len(rows))
    if not any(have for _, _, have in rows[short + 1:]):
        return []
    return [Cand("labour: %s is short (%d of %d) while less needed work has hands" % (rows[short][0], rows[short][2], rows[short][1]), "survival", 0, 0, 10.0,
                 [{"do": "labour", "sector": n, "priority": 1} for n, _, _ in rows[::-1]], supplies="services")]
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
                            [{"do": "festival", "god": god.lower(), "size": "small"}], supplies="services"))
            seen.add(god)
    if yearly and gods and (treasury is None or treasury >= yearly_reserve):
        mood, god, months, bolts = min(gods)
        if god not in seen and not (mood >= 75 and bolts == 0 and months < 24):
            out.append(Cand("festival %s (yearly, mood %d)" % (god, mood), "survival", 250, 0, 100.0 - mood,
                            [{"do": "festival", "god": god.lower(), "size": "small"}], supplies="services"))
    return out
CHAINS = {"Pottery": ("clay_pit", "pottery_workshop"), "Oil": ("olives_farm", "oil_workshop"),
          "Furniture": (None, "furniture_workshop"), "Weapons": ("iron_mine", "weapons_workshop")}
def _site(look, name):
    for ln in look("sites", name).splitlines():
        m = re.match(r"- \((\d+),(\d+)\): fits now, road beside it", ln)
        if m:
            return int(m[1]), int(m[2])
    return None
def chains(look, tried):
    """Repair a chain the city half has (growth): a good houses use with workshops but no raw producer, or producers but no
    workshop, each missing part on a plot with a road beside it. `tried` is a set of (good, building) the loop has already built or refused for a reason other than money."""
    out = []
    for ln in look("supply").splitlines():
        m = re.match(r"- (\w+): raw \w+ \((\d+) producers.*?; (\d+) workshops", ln)
        if not m or m[1] not in CHAINS or "HOUSES USE IT" not in ln:
            continue
        raw, work = CHAINS[m[1]]
        if int(m[2]) == 0 and int(m[3]) == 0:        # no chain yet: that is the industry hand's job
            continue
        for need, b in ((int(m[2]) == 0 and "the land has none" not in ln, raw), (int(m[3]) == 0, work)):
            if need and b and (m[1], b) not in tried:
                xy = _site(look, b)
                if xy:
                    out.append(Cand("chain %s: %s at (%d,%d)" % (m[1], b, xy[0], xy[1]), "growth", 60, 0, 5.0,
                                    [_reach(b, *xy)], key=(m[1], b), supplies="jobs"))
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
                        [{"do": "trade", "good": g[1].lower(), "set": "export", "amount": floor}], supplies="money"))
    return out
def restock(look, treasury, reserve=1500, per_workshop=2):
    """A good houses use and wait for, its workshops standing for a raw material already set to import: the order's amount (the
    stock at which buying stops) is raised to `per_workshop` loads a workshop, so each can hold one and take the next."""
    sup, hou = look("supply"), look("housing").lower()
    trade, out = None, []
    for ln in sup.splitlines():
        g = re.match(r"- (\w+):", ln)
        w = re.search(r"(\d+) workshops \((\d+) idle for lack of raw material", ln)
        if not (g and w and int(w[2]) > 0 and "HOUSES USE IT" in ln and re.search(r"supplies of %s" % g[1].lower(), hou)) or treasury <= reserve:
            continue
        for raw in re.findall(r"raw (\w+) \(0 producers", ln):
            trade = trade or look("trade")
            o = re.search(r"- %s: .*; import up to (\d+)" % raw, trade)
            want = per_workshop * int(w[1])
            if o and int(o[1]) < want:
                out.append(Cand("restock %s: import up to %d, was %s (%s workshops idle)" % (raw.lower(), want, o[1], w[2]), "gating", 0, 0, float(w[2]),
                                [{"do": "trade", "good": raw.lower(), "set": "import", "amount": want}], supplies="jobs"))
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
                 [{"do": "trade", "good": best[1], "set": "import", "amount": 15}], supplies="jobs")]
def resident_earns(finance, labour, people):
    """What one more resident brings in a year, from last year's books: their tax less their share of the imports."""
    tax = re.search(r"Last year: income taxes (\d+)", finance)
    imp = re.search(r"spending imports (\d+)", finance)
    if not tax or not people:
        return 0.0
    return (int(tax[1]) - (int(imp[1]) if imp else 0)) / people
NEW_PER_LOT = 10      # residents a new lot is counted on for: an insula holds about 20, a new house starts smaller
# The most a district's water may cost, per lot: a lot is counted on for ten residents. A judgement, not measured; the dry
# runs of 8.8 asked 224-2,280 Dn, and districts have 25 lots or more (1,000 Dn and up).
WATER_DN_PER_LOT = 40


SITES_A_QUARTER = 5
PAUSE = 4             # quarters without a new district after a paid one failed


def _find_district(grid, area, kind, taken, cut=()):
    """The plan to try: a site whose fountains are already in a reservoir's range (its water is free) before one that needs
    a reservoir and an aqueduct; in the housing area before anywhere."""
    areas = [area, None] if area else [None]
    for a in areas:
        p = planner.district(grid, a, kind, taken=taken, pipes_ok=False)
        if p and p["water"] == "fountain" and len(p["lots"]) >= 25:
            return p
    plan = planner.district(grid, area, kind, taken=taken, cut=cut) if area else None
    if plan is None or len(plan["lots"]) < 25 or plan["water"] == "well":     # a fountain anywhere before wells here
        other = planner.district(grid, kind=kind, taken=taken, cut=cut)
        if other and (plan is None or len(plan["lots"]) < 25 or other["water"] == "fountain"):
            plan = other
    return plan


def _area(o):
    return (abs(o["x2"] - o["x1"]) + 1) * (abs(o["y2"] - o["y1"]) + 1)


def essential_failed(stage, orders, got):
    """Which of `orders` (the stage's, or those still to do), with the verdict on each, keep the stage from counting as
    done: a failed water order (stage 1), failed house lots while less than half of all the stage's lots are in (stage 2),
    a failed market (stage 3). Roads, the granary, the temple and the safety posts never hold a district back."""
    failed = [o for o, v in zip(orders, got) if v != replies.OK]
    name = stage["name"]
    if name == "road and water":
        return [o for o in failed if o.get("do") != "drag"]
    if name == "houses":
        drags = lambda of: sum(_area(o) for o in of if o.get("do") == "drag")
        return failed if 2 * drags(failed) > drags(stage["orders"]) else []
    if name == "market and temple":
        return [o for o in failed if o.get("type") == "market"]
    return []


def site_verdict(check, plan):
    """The game's dry run of all the stages together, before anything is paid: "ok"; "wait" (not enough money for the first
    stage now); "pass" (something essential is refused, or the water is dearer than the district is worth); "cut" (no
    aqueduct finds its way there)."""
    stages = plan["stages"]
    said = replies.steps(check([o for s in stages for o in s["orders"]])) if check else []
    if len(said) < sum(len(s["orders"]) for s in stages):
        return "ok"                                   # no full answer: the real orders will say
    k = 0
    for n, stage in enumerate(stages):
        mine = said[k:k + len(stage["orders"])]
        k += len(mine)
        got = [replies.verdict(r) for r in mine]
        for o, r, v in zip(stage["orders"], mine, got):
            if o.get("do") == "aqueduct":
                cost = re.search(r"(\d+) Dn", r)
                if cost and int(cost[1]) > WATER_DN_PER_LOT * len(plan["lots"]):
                    return "pass"
                if "no way from any" in r:
                    return "cut"
        if n == 0 and replies.MONEY in got:
            return "wait"
        if n == 0 and replies.REFUSED in got:       # the first stage is paid at once: nothing in it may be refused
            return "pass"
        # later stages are paid in later quarters: only what the land refuses counts there
        if essential_failed(stage, stage["orders"], [replies.OK if v == replies.MONEY else v for v in got]):
            return "pass"
    return "ok"


EXTRAS = ("statues",)            # the last stage: never a reason to drop a district
REBUILD_A_QUARTER = 6
STUCK = 4             # quarters a stage may wait to be paid for before the district is dropped
RETRIES = 2           # of a stage's missing essentials


def note(state, event, plan, **more):
    """For the run's districts.jsonl (the loop writes and empties state["log"])."""
    state.setdefault("log", []).append({"q": state.get("q", 0), "event": event, "id": plan.get("id"), **more})


def _clear_stage(state):
    state["since"] = state.get("q", 0)
    state.pop("todo", None)
    state.pop("tries", None)


def give_up(state, plan, reason=""):
    """Drop a plan and keep off its land. A plan already paid for also holds back the next one for a while."""
    state["taken"] |= set(plan["lots"] + plan["road"])
    paid = state.pop("paid", False)
    if paid:
        state["wait_until"] = state.get("q", 0) + PAUSE
    note(state, "abandoned" if state.get("plan") is plan else "rejected", plan, paid=paid, stage=state.get("stage", 0), reason=reason)
    state["plan"], state["stage"] = None, 0
    _clear_stage(state)
    if plan.get("kind") == "villa":
        state.pop("villa_box", None)


def _new_district(grid, state, kind, check):
    """Up to SITES_A_QUARTER sites, each dry-run before it is taken up."""
    area = land.survey(grid)["housing"]
    dear = set()                                      # too dear today: tried again another quarter
    for _ in range(SITES_A_QUARTER):
        plan = _find_district(grid, area, kind, state["taken"] | dear, state.get("cut", ()))
        if plan is None or plan["water"] == "well" and state.get("cut"):    # not wells only because the pipes were cut
            return None
        got = site_verdict(check, plan)
        if got == "ok":
            return plan
        if got == "wait":
            dear |= set(plan["lots"] + plan["road"])
            continue
        if got == "cut":
            pipe = next(o for o in plan["stages"][0]["orders"] if o.get("do") == "aqueduct")
            state["cut"] = set(state.get("cut", ())) | planner.clear_land(grid, (pipe["x"], pipe["y"]))
        give_up(state, plan, "dry run: " + got)
    return None


def district(look, scan, state, mood, directive=None, need=None, check=None, q=0):
    """The district's next stage, and the statues a finished district could not pay for (state["owed"], offered until in)."""
    out = _district_stage(look, scan, state, mood, directive, need, check, q) + rebuild(scan, state, q)
    for i, (orders, earns) in list(state.get("owed", {}).items())[:1]:
        out.append(Cand("district %s: statues owed" % i, "growth", 0, 0, 10.0, orders, key=("statues", i), earns=earns,
                        supplies="housing"))
    return out


def rebuild(scan, state, q):
    """What a finished district has lost. A lost safety post is rebuilt first (safety: a loss year does not stop it), also
    while the district is owed statues. Burnt and empty lots are cleared and housed again, a few a quarter (growth), once no
    statues are owed. For each of the two, one district a quarter, taking turns."""
    done = list(state.get("done", {}).values())
    if not done:
        return []
    grid = scan()
    gone = lambda p: grid.get(p) in ("x", ".", ",")
    clear = lambda ps: [planner._drag("clear", r) for r in planner.rectangles([p for p in ps if grid[p] == "x"])]
    done = done[q % len(done):] + done[:q % len(done)]
    out = []
    for plan in done:
        posts = [(n, plan["services"][n][0]) for n in ("prefecture", "engineers_post")
                 if n in plan.get("services", {}) and gone(plan["services"][n][0])]
        if posts:
            orders = clear([c for _, c in posts]) + [planner._build(n, c) for n, c in posts]
            out.append(Cand("district %s: %d safety posts lost" % (plan["id"], len(posts)), "safety", 0, 0, 10.0, orders,
                            key=("posts", plan["id"]), supplies="services"))
            break
    for plan in done:
        if plan["id"] in state.get("owed", {}):
            continue
        lots = sorted((p for p in plan["lots"] if gone(p)), key=lambda p: (grid[p] != "x", p[1], p[0]))[:REBUILD_A_QUARTER]
        if not lots:
            continue
        orders = clear(lots) + [planner._drag("housing", r) for r in planner.rectangles(lots)]
        out.append(Cand("district %s: rebuild %d lots" % (plan["id"], len(lots)), "growth", 0, 0, 10.0, orders,
                        key=("rebuild", plan["id"]), earns=plan.get("lot_earns", 0) * len(lots), supplies="housing"))
        break
    return out


def statues_done(state, i, each):
    """What was refused for money is owed still; the rest, in or refused for good, is not."""
    orders, earns = state["owed"].pop(i)
    left = [o for o, r in zip(orders, each) if replies.verdict(r) in (replies.MONEY, replies.NONE)]
    if left:
        state["owed"][i] = (left, earns)


def _district_stage(look, scan, state, mood, directive, need, check, q):
    """A housing district, one stage a quarter (growth). A new one is planned when the city has little room left (under 150
    or 10% of its people), unemployment is under 10% and mood 50 or more; an unfinished one carries on. `state` is kept by
    the loop: {"plan", "stage", "taken"}. Cost and workers come from the game's dry run. A district is for insulae; with
    allow_villas, one is for villas when the city lacks prosperity more than housing (`need`, balance.needs)."""
    state["q"] = q
    plan = state["plan"]
    if plan is None and (state.get("closed") or q < state.get("wait_until", 0)):    # closed: --no-districts
        return []
    if plan is None:
        pop, lab = look("population"), look("labour")
        room = re.search(r"room for (\d+) more", pop)
        un = re.search(r"(\d+) unemployed \((\d+)%\)", lab)
        pm = re.search(r"(\d+) people in", pop)
        people = int(pm[1]) if pm else 0
        if not (room and int(room[1]) < max(150, 0.1 * people) and (not un or int(un[2]) < 10) and mood >= 50):
            return []
        grid = scan()
        villa = bool(directive and directive.get("allow_villas") and not state.get("villa_box")
                     and need and need.get("prosperity", 0) > need.get("housing", 0))
        kind = "villa" if villa else "insula"
        plan = _new_district(grid, state, kind, check)
        if plan is None:
            return []
        state["plan"], state["stage"] = plan, 0
        _clear_stage(state)
        note(state, "planned", plan, lots=len(plan["lots"]))
        if plan["kind"] == "villa":
            state["villa_box"] = plan["box"]
        state["earns"] = resident_earns(look("finance"), lab, people) * NEW_PER_LOT * len(plan["lots"]) / len(plan["stages"])
        plan["lot_earns"] = state["earns"] * len(plan["stages"]) / max(1, len(plan["lots"]))
    elif q - state.get("since", q) >= STUCK:
        name = plan["stages"][state["stage"]]["name"]
        why = "stage %s not done in %d quarters" % (name, STUCK)
        if name == "statues":
            state.setdefault("owed", {})[plan["id"]] = (state.get("todo") or plan["stages"][-1]["orders"], state.get("earns", 0))
        # houses that stand and lack only their safety posts make a district too: rebuild() looks after it from now on
        posts_only = name == "houses" and state.get("paid") and state.get("todo") and not essential_failed(
            plan["stages"][state["stage"]], state["todo"], [replies.MONEY] * len(state["todo"]))
        if name in EXTRAS or posts_only:      # the district stands; only its posts or statues are missing
            finish(state, plan, why)
        else:
            give_up(state, plan, why)
        return []
    elif not state.get("paid"):                # nothing built yet: the price or the way may have changed
        got = site_verdict(check, plan)
        if got != "ok":
            if got != "wait":
                give_up(state, plan, "dry run: " + got)
            return []
    stage = plan["stages"][state["stage"]]
    cls = "growth"
    return [Cand("district %s: %s" % (plan["id"], stage["name"]), cls, 0, 0, 10.0, state.get("todo") or stage["orders"],
                 key=("district", plan["id"], state["stage"]), earns=state.get("earns", 0), supplies="housing")]
def district_done(state, each):
    """After a stage's orders were carried out (`each`: the game's reply to every one). The next stage only when its
    essentials are in; short of money, the rest is tried another quarter; refused, the missing essentials are tried RETRIES
    more times and then the district is given up."""
    plan = state["plan"]
    stage = plan["stages"][state["stage"]]
    orders = state.get("todo") or stage["orders"]
    got = [replies.verdict(r) for r in each]
    state["paid"] = state.get("paid", False) or replies.OK in got
    if all(v == replies.NONE for v in got):
        return
    left = essential_failed(stage, orders, got)
    if stage["name"] == "houses":       # a safety post that was only too dear is waited for: without it the houses burn
        left = left or [o for o, v in zip(orders, got) if o.get("do") == "build" and v == replies.MONEY]
    if replies.MONEY in got and (left or stage["name"] in EXTRAS):
        state["todo"] = [o for o, v in zip(orders, got) if v != replies.OK]
        return
    if left:
        state["tries"] = state.get("tries", 0) + 1
        if state["tries"] > RETRIES:
            why = next(r.strip()[:200] for o, r in zip(orders, each) if o in left)
            give_up(state, plan, "stage %s: %s" % (stage["name"], why))
        else:
            state["todo"] = left
        return
    state["stage"] += 1
    _clear_stage(state)
    if state["stage"] >= len(plan["stages"]):
        finish(state, plan)


def finish(state, plan, reason=""):
    note(state, "finished", plan, reason=reason)
    state.setdefault("done", {})[plan["id"]] = plan
    state["paid"] = False
    state["taken"] |= set(plan["lots"] + plan["road"])
    state["plan"], state["stage"] = None, 0
    _clear_stage(state)


def homes(look, scan, tried, most):
    """Homes (growth): with under 5% unemployed and room for few more people, up to `most` house lots on free ground beside the
    old houses and by a road, so their water and markets are near. `tried`: tiles built on or refused before. Off at 0."""
    if not most:
        return []
    pop, lab = look("population"), look("labour")
    room, pm = re.search(r"room for (\d+) more", pop), re.search(r"(\d+) people in", pop)
    un, people = re.search(r"(\d+) unemployed \((\d+)%\)", lab), int(pm[1]) if pm else 0
    if not (room and un and int(un[2]) < 5 and int(room[1]) < max(150, 0.1 * people)):
        return []
    grid = scan()
    near = lambda p, what: sum(grid.get(t, " ") in what for t in land._around(p, 2))
    free = [p for p, ch in grid.items() if ch in ".," and p not in tried and near(p, land.HOUSES) and near(p, land.ROAD)]
    lots = sorted(free, key=lambda p: (-near(p, land.HOUSES), p[1], p[0]))[:most]
    if not lots:
        return []
    return [Cand("homes: %d lots (%s%% unemployed, room for %s)" % (len(lots), un[2], room[1]), "growth", 0, 0, 10.0,
                 [planner._drag("housing", r) for r in planner.rectangles(lots)], key=("homes",),
                 earns=resident_earns(look("finance"), lab, people) * NEW_PER_LOT * len(lots), supplies="housing")]


def home_tiles(c):
    return [(x, y) for o in c.orders for x in range(o["x1"], o["x2"] + 1) for y in range(o["y1"], o["y2"] + 1)]


def wages(labour_text, over):
    """Wages kept `over` Dn above Rome's (survival, so nothing holds it back); None leaves them alone."""
    m = re.search(r"wages (\d+) Dn, Rome pays (\d+)", labour_text)
    want = int(m[2]) + over if m and over is not None else None
    if want is None or want == int(m[1]):
        return []
    return [Cand("wages %s -> %d (Rome pays %s)" % (m[1], want, m[2]), "survival", 0, 0, 1.0, [{"do": "wages", "value": want}], supplies="money")]


def tax_cut(finance_text, treasury, above):
    """After a year without a loss, with more than `above` Dn in the treasury: the tax one lower, not under 3%. None: never."""
    t, net = re.search(r"tax (\d+)% \(", finance_text), re.search(r"net ([+-]?\d+)\.", finance_text)
    if above is None or treasury <= above or not (t and net) or int(net[1]) < 0 or int(t[1]) <= 3:
        return []
    return [Cand("tax %s -> %d (%d Dn unused)" % (t[1], int(t[1]) - 1, treasury), "survival", 0, 0, 1.0,
                 [{"do": "tax", "value": int(t[1]) - 1}], supplies="money")]


def plots(look, name, max_road=3, min_houses=0, away=(), min_away=6):
    """Plots from `look sites NAME` that fit now, nearest first: (x, y, road, houses, warehouse) with the tiles to the road,
    the houses and a warehouse. `away` are planned house lots, kept `min_away` tiles off."""
    out = []
    for ln in look("sites", name).splitlines():
        m = re.match(r"- \((\d+),(\d+)\): fits now(, road beside it|; the nearest road is (\d+) tiles? away)", ln)
        if not m:
            continue
        x, y, road = int(m[1]), int(m[2]), 0 if "beside" in m[3] else int(m[4])
        hm, wm = re.search(r"houses (\d+) tiles", ln), re.search(r"warehouse (\d+) tiles", ln)
        houses, store = int(hm[1]) if hm else 99, int(wm[1]) if wm else 99
        if road <= max_road and houses >= min_houses and not any(max(abs(x - p), abs(y - q)) < min_away for p, q in away):
            out.append((x, y, road, houses, store))
    return out
def _reach(name, x, y):
    return {"do": "build", "type": name, "x": x, "y": y, "reach": True}
FARMS = ("wheat_farm", "vegetable_farm", "fruit_farm", "pig_farm")
def farms(look, state, q, district_plan=None, low=3):
    """Food: under `low` months in store, or fewer than a year ago, with every farm staffed: two farms on land that takes them, plus a granary for a district
    that has none. A house that lacks only food (state["grow_q"], this quarter or the last) counts as food being short. No months at all is survival; otherwise it needs idle hands. At most once a year."""
    hou = look("housing")
    months = re.search(r"Food: (\d+) months in store", hou)
    if not months:
        return []
    seen = state.setdefault("food_months", {})       # by quarter: the same season a year ago is the fair comparison
    seen[q] = int(months[1])
    falling = q - 4 in seen and seen[q] < seen[q - 4] or q - state.get("grow_q", -99) <= 1
    if q - state.get("farms_q", -99) < 4:
        return []
    lab = look("labour")
    staffed = re.search(r"(\d+) farms or wharves \((\d+) fully staffed\)", hou)
    if (int(months[1]) >= low and not falling) or (staffed and int(staffed[2]) < int(staffed[1])):
        return []
    empty = int(months[1]) == 0
    idle = re.search(r"(\d+) unemployed", lab)
    if not empty and not (idle and int(idle[1]) >= 20):
        return []
    for farm in FARMS:
        found = plots(look, farm, min_houses=4)[:2]
        if not found:
            continue
        orders = [_reach(farm, x, y) for x, y, _, _, _ in found]
        if district_plan and not district_plan.get("granary"):
            x1, y1, x2, y2 = district_plan["box"]
            orders.append(_reach("granary", (x1 + x2) // 2, (y1 + y2) // 2))
        return [Cand("farms: %d %s (food %s months)" % (len(found), farm, months[1]), "survival" if empty else "growth", 0, 0, 20.0,
                     orders, key=("farms", q), supplies="food")]
    return []
# a workshop makes about 40/100 of a load a month (resource.c production_per_month); what Rome's partners pay per load
EXPORT_PRICE = {"Pottery": 140, "Furniture": 150, "Oil": 140, "Wine": 160, "Weapons": 180}
LOADS_A_YEAR = 4.8
def industry(look, state, q, lots=(), above=10):
    """Jobs (growth): with unemployment over `above`% or people leaving, an industry block away from the houses: the raw producer if
    the land has none yet, one or two workshops, a warehouse when none is near, and the export order when a route buys the
    good. Picks a good a route buys first, then one houses use and the city lacks. At most once a year."""
    if q - state.get("industry_q", -99) < 4:
        return []
    lab, pop = look("labour"), look("population")
    un = re.search(r"(\d+) unemployed \((\d+)%\)", lab)
    mig = re.search(r"Migration (-?\d+)%", pop)
    if not (un and (int(un[2]) > above or (mig and int(mig[1]) < 0))):
        return []
    goods = []
    for ln in look("supply").splitlines():
        m = re.match(r"- (\w+): raw \w+ \((\d+) producers.*?; (\d+) workshops \((\d+) idle", ln)
        if not m or m[1] not in CHAINS or not CHAINS[m[1]][1]:
            continue
        good, producers, idle = m[1], int(m[2]), int(m[4])
        if idle > 0 or (producers == 0 and "the land has none" in ln):
            continue
        sells = "a route buys it" in ln
        if not (sells or "HOUSES USE IT" in ln):
            continue
        rank = 0 if sells else 1 if int(m[3]) == 0 else 2
        goods.append((rank, good, producers, sells))
    count = 2 if int(un[1]) >= 30 else 1
    for rank, good, producers, sells in sorted(goods):
        raw, work = CHAINS[good]
        sites = plots(look, work, min_houses=6, away=lots)[:count]
        raws = [] if producers or not raw else plots(look, raw, min_houses=6, away=lots)[:1]
        if not sites or (raw and not producers and not raws):
            continue
        orders = [_reach(raw, x, y) for x, y, _, _, _ in raws] + [_reach(work, x, y) for x, y, _, _, _ in sites]
        if sites[0][4] > 20:
            orders.append(_reach("warehouse", sites[0][0], sites[0][1]))
        if sells:
            orders.append({"do": "trade", "good": good.lower(), "set": "export", "amount": 4})
        earns = len(sites) * LOADS_A_YEAR * EXPORT_PRICE[good] if sells else 0
        return [Cand("industry %s: %d workshops, %s%% unemployed" % (good, len(sites), un[2]), "growth", 0, 0, float(un[2]),
                     orders, key=("industry", q), earns=earns, supplies="jobs")]
    return []
NEEDS = [  # (text in the group's description, buildings to try in order)
    ("religious", ["temple_ceres", "temple_venus", "temple_mercury", "temple_mars", "temple_neptune"]),
    ("other gods", ["temple_ceres", "temple_venus", "temple_mercury", "temple_mars", "temple_neptune"]),
    ("bath", ["baths"]), ("school", ["school"]), ("library", ["library"]), ("academy", ["academy"]),
    ("barber", ["barber"]), ("doctor", ["doctor"]), ("clinic", ["doctor"]), ("hospital", ["hospital"]),
    ("amphitheater", ["amphitheater"]), ("theater", ["theater"]), ("market", ["market"]), ("water", ["well"]),
    ("fountain", ["fountain"]),
]
def groups(text, declining=False):
    """The groups of houses by what they need next, or those that lose their level for lack of it."""
    out, cur = [], None
    for ln in text.splitlines():
        m = re.match(("- WILL DECLINE: " if declining else "- ") + r"(\d+) houses, (\d+) people: (.*)", ln)
        if m:
            cur = {"houses": int(m[1]), "people": int(m[2]), "need": m[3], "xy": []}; out.append(cur)
        elif ln.startswith("- "):
            cur = None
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
def decline(housing_text, spare, tried, banned, q, m):
    """What houses have lost or are about to lose their level for (survival): water, a market, a show, a doctor in reach again, with hands to spare
    for it (water can't wait for them). What the shops ran out of and what spoils the view isn't mended with a building."""
    out = []
    dry = [g for g in groups(housing_text) if WATER_NONE in g["need"].lower()]
    for g in sorted(dry + groups(housing_text, declining=True), key=lambda g: -g["people"]):
        need = g["need"].lower()
        opts = ["amphitheater", "theater"] if "entertainment" in need else next((b[:1] for k, b in NEEDS if k in need), None)
        if opts and g["xy"] and "run out of" not in need:
            c = _want(g["people"], "lost-" + need[:60], opts, g["xy"], "service", tried, banned, q, m)
            if c and (c.workers <= spare or WATER_NONE in need):
                c.cls, c.name, c.orders[0]["ask"] = "survival", "lost: " + c.name, True
                out.append(c)
    return out
# workers each building employs (the game's c3_model.txt); what is not listed employs nobody we count
WORKERS = {"amphitheater": 12, "theater": 8, "gladiator_school": 8, "actor_colony": 5, "school": 10, "academy": 30, "library": 20,
           "baths": 10, "barber": 2, "doctor": 5, "hospital": 30, "market": 5, "well": 1, "fountain": 4,
           **{"temple_" + g: 2 for g in ("ceres", "venus", "mercury", "mars", "neptune")}}
def spare_workers(lab_text, unemployed, slack=0.02):
    """Unemployed less what the standing buildings lack; a shortage up to `slack` of all jobs counts as none."""
    rows = [(int(n), int(h)) for n, h in re.findall(r"^- [^:\n]+: (?:priority|no priority)[^,\n]*, need (\d+), have (\d+)", lab_text, re.M)]
    return unemployed - sum(max(0, n - h) for n, h in rows) + int(slack * sum(n for n, _ in rows))
def _want(people, key, opts, xys, kind, tried, banned, q, m):
    """One build want as a candidate, or None when every anchor was tried this two years or is banned after a failed outcome."""
    live = [(x, y) for (x, y) in xys[:3]
            if (key, x, y, m // 24) not in tried and not banned.get((key if kind != "entertainment" else "entertainment", x, y), 0) > q]
    if not live:
        return None
    cls = "growth" if kind == "culture" else "gating"
    return Cand("%s %s@%d,%d" % (kind, opts[0], live[0][0], live[0][1]), cls, 60, sum(WORKERS.get(b, 0) for b in (opts if kind == "entertainment" else opts[:1])), float(people),
                [{"do": "want", "key": key, "kind": kind, "opts": list(opts), "xys": live, "people": people}], supplies="services")
# what only villas ask for (the game's info-panel texts): wine, or temples to more than one god. An insula district's houses
# stay grand insulae.
VILLA_ONLY = re.compile(r"wine|other gods")
def services(housing_text, tried, banned, q, m, ent=True, villa_box=None, waiting=0):
    """What the largest stuck housing groups wait for (gating): temple, baths, school, library, academy, barber, doctor,
    hospital, amphitheater, theater, market, well, fountain from NEEDS; groups that want entertainment get the bundle
    (amphitheater, actor colony, gladiator school, theater). One candidate per group, anchored at its houses. The loop's
    executor dry-runs each build with `check` first and records it for the two-quarter outcome test. Groups under `waiting` people wait."""
    out = []
    for g in [g for g in sorted(groups(housing_text), key=lambda g: -g["people"]) if g["xy"] and g["people"] >= waiting]:
        need = g["need"].lower()
        if WATER_NONE in need:
            continue                       # houses with no water at all are the water hand's (survival)
        if VILLA_ONLY.search(need) and not (villa_box and any(villa_box[0] <= x <= villa_box[2] and villa_box[1] <= y <= villa_box[3] for x, y in g["xy"])):
            continue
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
def tax(finance_text, mood, tax_max=10, tax_mood_min=65, old_tax=True, prev_mood=None):
    """Tax (gating): after a loss year (net under 0) raise the tax rate by one, when the people's mood is at least tax_mood_min
    and not falling since last year's look; up to tax_max, and up to 13 at mood 80 or more. Under mood 45 one step back.
    The step earns last year's income taxes / the rate, and hires nobody, so a loss year doesn't hold it back.
    old_tax=True raises whatever the share of people registered; False only when 90% or more are registered (the tax-gate arm)."""
    t = re.search(r"tax (\d+)% \((\d+)% of people registered", finance_text)
    if not t:
        return []
    rate, reg = int(t[1]), int(t[2])
    if 0 < mood < 45 and rate > 7:
        return [Cand("tax %d -> %d (mood %d)" % (rate, rate - 1, mood), "survival", 0, 0, 2.0,
                     [{"do": "tax", "value": rate - 1}], supplies="money")]
    net = re.search(r"net (-?\d+)\.", finance_text)          # only a negative net matches: the sign of a positive one is "+"
    if not (net and int(net[1]) < 0):
        return []
    top = max(tax_max, 13) if mood >= 80 and tax_max >= 10 else tax_max
    falling = prev_mood is not None and mood < prev_mood
    if rate >= top or mood < tax_mood_min or falling or not (old_tax or reg >= 90):
        return []
    taxes = re.search(r"Last year: income taxes (\d+)", finance_text)
    return [Cand("tax %d -> %d (net %s, %d%% registered, mood %d)" % (rate, rate + 1, net[1], reg, mood), "gating", 0, 0, 2.0,
                 [{"do": "tax", "value": rate + 1}], supplies="money", earns=int(taxes[1]) / rate if taxes and rate else 0)]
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
                 [{"do": "first_of", "orders": [{"do": "build", "what": "forum", "x": x, "y": y} for _, x, y in plots]}], supplies="money")]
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
                            key=("safety", b, x // 10, y // 10), supplies="services"))
            break
    return out
RUINS_FLOOR = 500       # Dn that putting ruins back leaves in the treasury
RUINS_FIRST = (("reservoir", "fountain", "well"), ("engineers_post", "prefecture"), ("farm", "granary", "market", "wharf"),
               ("forum", "workshop", "mine", "quarry", "pit", "timber", "warehouse", "dock"), ("housing",),
               ("temple", "doctor", "hospital", "bath", "barber", "school", "library", "academy", "theater", "colosseum", "gladiator", "lion", "actor", "chariot"))
def idle(text):
    """[(name, x, y, reason)] from `look idle`."""
    return [(n, int(x), int(y), why) for n, x, y, why in re.findall(r"^- (.+?) at \((\d+),(\d+)\): (.+?)\.?$", text or "", re.M)]
def fallen(text):
    """[(name, x, y)] from `look ruins`."""
    return [(n, int(x), int(y)) for n, x, y in re.findall(r"^- (.+?) at \((\d+),(\d+)\),", text or "", re.M)]
RETURNS = 3             # how often one that the game refused is tried again, by then on the best plot instead of the old one
def ruins(text, treasury, useless=(), owed={}):
    """Puts back what burnt or collapsed (survival), from `look ruins`: the game remembers what stood where until the rubble is cleared, so
    a deliberate removal is never undone, and what stood where no house or road reached it (`useless`) stays down. Water first, then the posts against fire and collapse, food, what earns money (tax and
    exports pay for the rest), houses, services;
    as much as the treasury pays for above RUINS_FLOOR, the others next month. `owed`: what was cleared but could not be built then (somebody stood
    there), {its line: how often it was tried}; the ruins no longer tell of it."""
    rows, tried = [], {}
    for line, n in owed.items():
        if line not in (text or ""):
            text = "%s\n%s" % (text, line)
        tried[tuple(fallen(line)[0])] = n
    for name, x, y, side, cost, workers in re.findall(r"^- (\S+) at \((\d+),(\d+)\), (\d+)x\d+: (\d+) Dn, (\d+) workers", text or "", re.M):
        if (name, int(x), int(y)) in useless:
            continue
        rank = next((i for i, names in enumerate(RUINS_FIRST) if any(n in name for n in names)), len(RUINS_FIRST))
        rows.append((rank, int(cost), name, int(x), int(y), int(side), int(workers)))
    left, orders, lines, n, hires = treasury - RUINS_FLOOR, [], [], 0, 0
    for rank, cost, name, x, y, side, workers in sorted(rows):
        again = tried.get((name, x, y), 0)
        if again > RETURNS:
            continue
        price = cost + 3 * side * side          # the rubble costs a little to clear
        if price > left:
            continue
        left -= price; n += 1; hires += workers
        box = {"x1": x, "y1": y, "x2": x + side - 1, "y2": y + side - 1}
        orders.append({"do": "drag", "what": "clear_land", **box})
        orders.append({"do": "drag", "what": "housing", **box} if name == "housing" else {"do": "build", "what": name, "x": x, "y": y} if again < 2 else
                      _reach(name, x, y))
        lines.append("- %s at (%d,%d), %dx%d: %d Dn, %d workers" % (name, x, y, side, side, cost, workers))
    if not orders:
        return []
    return [Cand("put back %d of %d ruins" % (n, len(rows)), "survival", treasury - RUINS_FLOOR - left, hires, 1000.0, orders, supplies="services",
                 key=("ruins", *lines))]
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
                        [{"do": "festival", "god": god, "size": size}], supplies="services"))
        if god == "ceres" and look is not None:
            out += food(look, treasury, reserve=500)
        elif god in ("mercury", "neptune", "mars"):
            out.append(Cand("ALERT wrath of %s: no repair order exists (%s)" % (god, {"mercury": "stores lose goods", "neptune": "ships sink", "mars": "legions cursed"}[god]),
                            "survival", 0, 0, 1.0, [], supplies="services"))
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
        out.append(Cand("defence (%s): military labour priority" % why, "survival", 0, 0, 100.0, [{"do": "labour", "sector": "military", "priority": 2}], supplies="peace"))
    tw = re.search(r"(\d+) towers", military_text)
    gs = [g for g in sorted(groups(housing_text), key=lambda g: -g["people"]) if g["xy"]]
    if gs and not (tw and int(tw[1]) >= 2):
        x, y = gs[0]["xy"][0]
        out.append(Cand("defence (%s): tower at (%d,%d)" % (why, x, y), "survival", 150, 6, 50.0, [{"do": "build", "type": "tower", "x": x, "y": y, "reach": True}], supplies="peace"))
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
                 [{"do": "build", "type": "prefecture", "x": best[1], "y": best[2], "reach": True}], supplies="peace")]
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
                        [{"do": "build", "type": b, "x": grp_xy[0], "y": grp_xy[1], "reach": True}], supplies="services"))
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
                 [{"do": "trade", "good": g, "set": "import", "amount": 15}], supplies="food")]
