"""Looks after what stands: once a month the game's screen of buildings that do nothing ("look idle"). One that lacks a road or a store
gets it, once; one that stays idle all the same is pulled down, and its kind isn't built there again. What only waits for hands or food is left alone.
What was stopped (shut, a store that refuses, workshops whose pits or farms are gone) he sets going again, or says why he can't."""
import json, os, re
from . import hands, search
OLD = 3                 # of those that stood idle before he came, how many he takes up a month
USELESS = ("no houses in reach", "no road to the city")      # what fell and was no use for one of these stays down
STORE = "no storage on its roads"
SHUT, REFUSES, NO_RAW = STOPPED = ("shut", "refuses all that the city makes or eats", "workshops wait for it")
WATCHED, AGAIN = 2, 6   # months something is stopped before he acts, and before he tries again what he couldn't do
FEEDS = {"farm": 1.2}   # workshops a farm keeps busy; a pit, mine or yard two
KEEPS = 500             # Dn he leaves in the treasury
PATIENCE = {STORE: 1, "no road to the city": 1, "no stock": 6}      # months in a row before he acts, else two: a market that works sells out now and then


def failed(folder, what):
    """Where a building of this kind was pulled down for want of use."""
    path = os.path.join(folder, "failed.json")
    if not os.path.exists(path):
        return []
    with open(path) as f:
        return [(x, y) for kind, x, y in json.load(f) if kind == what]


def remember(folder, gone):
    path = os.path.join(folder, "failed.json")
    known = []
    if os.path.exists(path):
        with open(path) as f:
            known = json.load(f)
    with open(path + ".t", "w") as f:
        json.dump(known + [list(k) for k in gone], f)
    os.rename(path + ".t", path)


def waits(why, labour, housing):
    """Whether time mends it: the city is short of hands, or its granaries are empty."""
    if why == "no workers":
        return any(int(have) < int(need) for name, need, have in re.findall(r"^- ([^:\n]+): [^,\n]*, need (\d+), have (\d+)", labour, re.M) if name != "Military")
    return why == "no stock" and "Food: 0 months" in housing


def mend(city, name, x, y, why, asked):
    """Orders that may help, or none. asked: the stores ordered this month, one of a kind for all that lack it."""
    if why == "no road to the city":
        size = re.search(r"(\d)x\1", city.look("building", x, y))
        return search.join(city, x, y, int(size[1]) if size else 3)
    kind = "granary" if name.endswith(("wheat_farm", "vegetable_farm", "vegetables_farm", "fruit_farm", "pig_farm", "wharf")) else "warehouse"
    if why == STORE and kind not in asked:
        asked.add(kind)
        return search.find(city, kind)[0] or []
    return []


def lacking(supply):
    """The raw materials that workshops wait for while too few pits or farms make them: [the building that makes it]."""
    out = []
    for good, made, stock, note, shops, idle in re.findall(r"^- (\w+): raw \w+ \((\d+) producers, (\d+) in warehouses(.*?)\); (\d+) workshops \((\d+) idle", supply, re.M):
        raw = search.MADE_OF.get(good, ("",))[0]
        if raw and "none" not in note and int(idle) and stock == "0" and int(made) * FEEDS.get(raw[-4:], 2) < int(shops):
            out.append(raw)
    return out


def stopped(city, idle, before):
    """What stands but was stopped, as {(name, x, y, why): () -> (orders that set it going, or none; why not)}. before: shut when he came, so on purpose."""
    out, labour = {}, city.look("labour")
    free = hands.spare_workers(labour, int((re.search(r"(\d+) unemployed", labour) or [0, 0])[1]))

    def open_it(x, y):
        need = re.search(r"workers \d+/(\d+)", city.look("building", x, y))
        return ([{"do": "switch", "x": x, "y": y, "on": True}], "") if not need or free >= int(need[1]) else ([], "no workers are free")

    def build(what):
        orders, why = search.find(city, what, reserve=KEEPS)
        return orders or [], why
    for name, x, y in (k for k, why in idle.items() if why == SHUT and k not in before):
        out[(name, x, y, SHUT)] = lambda x=x, y=y: open_it(x, y)
    goods = dict(re.findall(r"^- (\w+): \d+ in warehouses(, \d+ in granaries)?", city.look("trade"), re.M))
    for kind, x, y, orders in re.findall(r"^(Granary|Warehouse) \d+ at \((\d+),(\d+)\).*\n- Orders:(.*)", city.look("stores"), re.M):
        takes = {g for g, food in goods.items() if food or kind == "Warehouse"} - set(re.findall(r"refuses (\w+)", orders))
        if goods and not takes:
            out[(kind.lower(), int(x), int(y), REFUSES)] = lambda x=int(x), y=int(y): ([{"do": "storage", "x": x, "y": y, "good": "all", "set": "accept"}], "")
    for raw in lacking(city.look("supply")):
        out[(raw, 0, 0, NO_RAW)] = lambda raw=raw: build(raw)
    return out


def set_going(city, act, state, idle):
    """One round over what was stopped: [(name, x, y, why, "set going" | "not set going: why")]."""
    before = state.setdefault("shut", {k for k, why in idle.items() if why == SHUT})
    seen, out, now = state.get("stopped", {}), [], stopped(city, idle, before)
    state["stopped"] = {k: seen.get(k, 0) + 1 for k in now}
    for key, orders_for in now.items():
        if state["stopped"][key] < WATCHED:
            continue
        orders, why = orders_for()
        if orders:
            act(orders)
        else:
            state["stopped"][key] = WATCHED - AGAIN
        out.append((*key, "set going" if orders else "not set going: " + why))
    return out


def monthly(city, act, state):
    """One round; returns what was done as [(name, x, y, why, "idle" | "mended" | "pulled down" | "not cleared")]."""
    rows = {r[:3]: r[3] for r in hands.idle(city.look("idle"))}
    going = set_going(city, act, state, rows)
    rows = {k: why for k, why in rows.items() if why != SHUT}
    fallen = set(hands.fallen(city.look("ruins")))
    seen, old = state.setdefault("seen", {}), state.setdefault("old", set(rows))
    state["useless"] = ({k for k, s in seen.items() if s["why"] in USELESS} | state.get("useless", set())) & fallen
    state["seen"], out, asked, gone, taken = {}, [], set(), [], 0
    screens = (city.look("labour"), city.look("housing")) if rows else ()
    for key, why in rows.items():
        s = seen.get(key)
        state["seen"][key] = s = s or dict(why=why, months=0, mended=False)
        if s["why"] != why:
            s.update(why=why, months=0)
        if waits(why, *screens):
            continue
        s["months"] += 1
        if s["months"] < (2 if s["mended"] else PATIENCE.get(why, 2)):
            continue
        if key in old and not s["mended"]:
            if taken >= OLD:
                continue
            taken += 1
        name, x, y = key
        done = "idle"
        if not s["mended"]:
            s.update(mended=True, months=1)
            orders = mend(city, name, x, y, why, asked)
            if orders:
                act(orders)
                done = "mended"
        else:
            reply = act([{"do": "drag", "what": "clear_land", "x1": x, "y1": y, "x2": x, "y2": y}])
            done = "pulled down" if "done for" in reply else "not cleared"
            gone += [key] if done == "pulled down" else []
        out.append((*key, why, done))
    if gone:
        remember(city.folder, gone)
    return going + out
