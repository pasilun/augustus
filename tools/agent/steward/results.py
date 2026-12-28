"""Asks as results: the governor says what he wants to have ("make oil 40"), one ask a line, and the steward works out how.
Every ask goes the same way, each month until it is reached: the figure now, what stands, what is missing, whether hands and money suffice, places
by the one search. Nothing is begun that can't be staffed and paid. The answer is one line: done, under way, or what stopped him, with the figure."""
import collections, json, math, os, re
from ap import hands as monthly, search
from . import blocks, facts, hands, places
SERVED = {"temple of " + n.split("_")[1] if n.startswith("temple_") else n.replace("_", " "): n for n in search.SERVICES if n not in ("prefecture", "engineers_post")}
ALIAS = {"clinic": "doctor", "bath": "baths", "bathhouse": "baths", "theatre": "theater", "amphitheatre": "amphitheater", "water": "fountain", "libraries": "library",
         "academies": "academy", "temple": "temples", "gods": "temples", "religion": "temples"}
NAMES = {**{k.replace(" of ", " "): n for k, n in SERVED.items()}, "temples": "temples", **{k: SERVED.get(n, n) for k, n in ALIAS.items()}}
RAW = {raw_good: search.MADE_OF[good][0] for good, raw_good in search.STUFF.items()}
LAND = [raw for raw, _ in search.MADE_OF.values()] + list(monthly.FARMS) + ["dock"]       # these stand where the land takes them
GOODS = list(search.MADE_OF) + list(RAW)
A_SHOP, A_MINE, A_FARM, A_FIELD = 4.8, 9.6, 5.8, 8.0       # loads a year: a workshop, a pit or yard, a farm for a workshop, a farm for food (without a figure of its own)
A_LOT, A_MOUTH, AT_WORK = 8, .06, .4                      # people a new house lot gets room for, loads of food a person eats a year, the share of people who work
ENOUGH = .9                                                # of what was asked counts as reached
WALKS = 3                                                  # months until a new building's walkers and goods show in the figures
OF_A_KIND = 3                                              # more of one service than this doesn't make houses better in a year
A_BLOCK, LIVED_IN, A_HOME, LEAST = 200, .7, 4, 400         # people from which new homes are a block of their own, the share of its lots taken before the next, Dn a person with all he needs, Dn for the smallest block
GARDENS, DECENT = 300, 4                                   # Dn for beauty at a time; the level a new part of the city is made fair enough to pass
NO_WORK = 15                                               # per cent of the people without work from which no more are called in
STOCK = 15                                                 # loads of a food he buys to have in store; a higher limit brought no more (15, 30, 60 and none, a year in Tarsus)
A_ROUTE = 20                                               # loads a year the ships or caravans of a city bring, all goods together: far less than it would sell
LYING = .25                                                # of a year's sale in the warehouses: then it is the sale that is short, not the making
NEEDS = {shop: raw for raw, shop in search.MADE_OF.values()}
GATHER = 100                                               # workers he will find homes for, for one ask; more is the governor's decision
FILLER = set("for of loads load a year every house houses home people person the more in to per all abroad dn and please up at least with room".split())
FORMS = (("homes N", "room for N more people"), ("make GOOD N", "N loads made a year"), ("sell GOOD N", "N loads a year sold abroad; he opens the route if need be"),
         ("food N", "farms, or food bought abroad, that feed N people in all: not loads, and not N more"), ("SERVICE", "it reaches every house; or SERVICE 70, for 70% of the people"),
         ("better houses", "what most houses wait for, until the average house stands half a level higher; or better houses 10, to level 10"),
         ("safety", "no building about to burn or fall, no house where criminals appear"), ("tax N", "the tax, per cent"), ("wages N", "the wages, Dn"))
Step = collections.namedtuple("Step", "what near")
Food = collections.namedtuple("Food", "good city open cost brought most price ordered comes")      # Dn to open the route, loads this year, the most a year, Dn a load, whether they come or only would, how many a year


class Stop(Exception):
    """Why an ask can't be done, in words."""


class Ask:
    def __init__(self, line, kind, what=None, n=None, most=None):
        self.line, self.kind, self.what, self.n, self.most = line, kind, what, n, most
        self.first, self.now, self.stop, self.spent, self.month = None, None, None, 0, 0
        self.built, self.counts, self.more, self.last = collections.Counter(), [], collections.Counter(), -99
        self.placed = []                 # (what, x, y, month)
        self.lots, self.block = set(), None        # where he has laid out new parts of the city, and the plan of the next
        self.link = ""                   # the chain of goods as it stood when he last found a link short
        self.no_farm, self.people = None, 0        # why no farm can stand, and those who live here now


def menu():
    """What can be asked, for the governor."""
    return "\n".join(["One ask a line, the most important first. Each may end with: max N (the most Dn it may cost)."] + ["  %-14s %s" % f for f in FORMS] +
                     ["GOOD: " + ", ".join(g.lower() for g in GOODS), "SERVICE: " + ", ".join(list(SERVED) + ["temples"])])


def add(asks, more):
    """One list of both; an ask for the same thing once more is the same ask, with the newest figure and all he has done for it."""
    for a in more:
        same = next((b for b in asks if (type(b), b.kind, getattr(b, "what", "")) == (type(a), a.kind, getattr(a, "what", ""))), None)
        if not same:
            asks.append(a)
            continue
        most = getattr(a, "most", None)
        same.line, same.most, same.stop = a.line, most + same.spent if most else None, None
        same.n = same.n if a.n is None else a.n
    return asks


def read(text):
    """The asks and the settings {tax, wages} in a text. ValueError names the line it can't understand and what can be asked."""
    asks, settings = [], {}
    for raw in text.splitlines():
        line = raw.strip(" -*.\t")
        if not line:
            continue
        s = re.sub(r"(?<=\d),(?=\d{3})", "", line.lower())
        most = re.search(r"\bmax(?:imum)? (\d+)", s)
        words = re.findall(r"[a-z]+|\d+(?:\.\d+)?", s.replace(most[0], "") if most else s)
        numbers = [float(w) for w in words if w[0].isdigit()]
        better = words[:1] == ["better"]
        kind, *rest = [w for w in words if not w[0].isdigit() and (w not in FILLER or w == "homes")] or [""]
        what = " ".join(rest)
        n = numbers[0] if len(numbers) == 1 else None
        service = " ".join([kind] + rest)
        service = next((NAMES[w] for w in (service, service.rstrip("s"), service + "s") if w in NAMES), None)
        whole = n is not None and n == int(n) and n > 0
        most = int(most[1]) if most else None
        if len(numbers) > 1:
            raise ValueError('not understood: "%s": one number an ask. What can be asked:\n%s' % (line, menu()))
        if kind in ("tax", "wages") and not what and n is not None and n == int(n):
            settings[kind] = int(n)
        elif kind in ("homes", "food") and not what and whole:
            asks.append(Ask(line, kind, None, int(n), most))
        elif kind in ("make", "sell") and what.capitalize() in GOODS and whole:
            asks.append(Ask(line, kind, what.capitalize(), int(n), most))
        elif better and not what:
            asks.append(Ask(line, "better", None, n, most))
        elif kind == "safety" and not what and n is None:
            asks.append(Ask(line, kind, None, 0, most))
        elif service and (n is None or 0 < n <= 100):
            asks.append(Ask(line, "service", service, int(n or 95), most))
        else:
            raise ValueError('not understood: "%s". What can be asked:\n%s' % (line, menu()))
    return add([], asks), settings


# ---- the figures: what the game says there is now
def count(ask, this, last):
    """Adds what a counter that starts again each January has gained since the month before; returns a year's worth of the last half year."""
    if ask.counts:
        was, _, total = ask.counts[-1]
        ask.counts.append((this, last, total + (this - was if this >= was else max(0, last - was) + this)))
    else:
        ask.counts.append((this, last, 0))
    span = min(6, len(ask.counts) - 1)
    return (ask.counts[-1][2] - ask.counts[-1 - span][2]) * 12 / span if span >= WALKS else None


def a_year(city, this, last):
    """What a counter comes to in a year, before he has watched it himself."""
    month = city.history()[-1]["month"]
    return max(last, this * 12 / month if month >= 6 else 0)


def made(city, good):
    m = re.search(r"- %s: .*?made (\d+)" % good, city.look("trade"))
    screen = re.search(r"made (\d+) this year, (\d+) last", city.look("chain", good.lower()).split("\n")[0])
    return (int(screen[1]), int(screen[2])) if screen else (int(m[1]) if m else 0, 0)


def grown(city):
    return tuple(sum(n) for n in zip(*(made(city, f.capitalize()) for f in facts.FOODS)))


def bought(city):
    """Loads of food the open routes have brought this year."""
    return sum(f.brought for f in foods_abroad(city) if f.open)


def works(city, good):
    """Those who make a good: [(workers, of how many)]."""
    return [(int(a), int(b)) for a, b in re.findall(r"^- %s (?:producer|workshop) at .*?workers (\d+)/(\d+)" % good, city.look("chain", good.lower()), re.M)]


def buyers(city, good):
    """The trade cities that buy a good: [(name, open, Dn to open it, by sea, sold this year, the most a year)], open ones first."""
    out = []
    for name, way, rest in re.findall(r"^- (.+?) \((land|sea) route\): (.*)$", city.look("routes"), re.M):
        m, cost = re.search(r"Buys:.*?\b%s (\d+)/(\d+)" % good, rest), re.search(r"costs (\d+) Dn", rest)
        if m:
            out.append((name, rest.startswith("open"), int(cost[1]) if cost else 0, way == "sea", int(m[1]), int(m[2])))
    return sorted(out, key=lambda b: (not b[1], b[2]))


def reached(city, what):
    """{house: whether the service reaches it}, by the overlay's own figure."""
    grid = city.grid("water" if what in search.WATERS else search.SHOWN.get(what, what))
    lacks = "0w?" if what == "fountain" else "0?"
    return {h: grid.get((h.x, h.y), "0") not in lacks for h in facts.houses(city)}


def hot(city):
    """Where a building is about to burn or fall, or criminals appear with no prefecture near: [(what helps, x, y)]."""
    fire, _, damage = city.look("risk").partition("Damage:")
    urgent = lambda text, what: [(what, int(x), int(y)) for x, y in re.findall(r"- URGENT .*? at \((\d+),(\d+)\)", text)]
    posts = [k for k, c in city.grid().items() if c == "P"]
    return urgent(fire, "prefecture") + urgent(damage, "engineers_post") + [
        ("prefecture", x, y) for (x, y), c in sorted(city.grid("crime").items()) if c.isdigit() and int(c) >= 5 and
        not any(abs(x - a) + abs(y - b) < 12 for a, b in posts)]


def housing(city):
    return int(re.search(r"Housing for (\d+)", city.look("population"))[1])


def figure(city, ask):
    """Where the ask stands today, in its own unit."""
    k = ask.kind
    if k == "homes":
        ask.first = housing(city) if ask.first is None else ask.first
        return housing(city) - ask.first
    if k in ("make", "food"):
        now = grown(city) if k == "food" else made(city, ask.what)
        if k == "food":
            now, ask.people = (now[0] + bought(city), now[1]), city.history()[-1].get("people", 0)
        rate = count(ask, *now)
        rate = (a_year(city, *now) if k == "food" or works(city, ask.what) else 0) if ask.first is None else ask.now * (A_MOUTH if k == "food" else 1) if rate is None else rate
        out = round(rate / A_MOUTH) if k == "food" else round(rate)
    elif k == "sell":
        rows = [b for b in buyers(city, ask.what) if b[1]]
        rate = count(ask, sum(b[4] for b in rows), 0)
        full = sum(b[4] for b in rows) >= sum(b[5] for b in rows) > 0
        out = 0 if rate is None else round(max(rate, ask.counts[-1][2] if len(ask.counts) > 12 else 0, sum(b[4] for b in rows) if full else 0))
    elif k == "service":
        if ask.what == "temples":        # of the god who has fewest believers in reach
            ask.what = min((n for n in search.SERVICES if n.startswith("temple_")), key=lambda n: sum(h.people for h, yes in reached(city, n).items() if yes))
        r = reached(city, ask.what)
        out = round(100 * sum(h.people for h, yes in r.items() if yes) / max(1, sum(h.people for h in r)))
    elif k == "better":
        hs = facts.houses(city)
        out = round(sum(h.people * h.level for h in hs) / max(1, sum(h.people for h in hs)), 2)
    else:
        out = len(hot(city))
    if ask.first is None:
        ask.first = out
    return out


def done(ask):
    if ask.kind == "safety":
        return ask.now <= 1              # one now and then is chance
    return ask.now >= (ask.n if ask.kind == "better" else ask.n - 5 if ask.kind == "service" else ask.n * ENOUGH)


# ---- what is missing, as steps
def promised(ask, what, x, y, away=12, months=99):
    """Whether he built one there, this year or so lately that it can't show yet."""
    return any(w == what and abs(x - a) + abs(y - b) < away and ask.month - m < months for w, a, b, m in ask.placed)


def fed(city):
    """How many people the farms there are feed, those not harvested yet too."""
    farms, rate = int((re.search(r"(\d+) farms or wharves", city.look("housing")) or [0, 0])[1]), a_year(city, *grown(city))
    return (farms * (min(12, max(A_FIELD, rate / farms)) if farms else 0) + sum(f.comes for f in foods_abroad(city) if f.ordered)) / A_MOUTH


def more_food(city, ask, farms):
    """Steps to more food: farms while the land takes them, else what the trade cities sell of it and a year's surplus pays."""
    if farms <= 0:
        return []
    if not ask.no_farm and not farms_here(city):
        ask.no_farm = "the game offers no farm here"
    if not ask.no_farm:
        return [Step("farm", None)] * farms
    sold = [f for f in foods_abroad(city) if not f.ordered]
    if not sold:
        if any(w.startswith("buy ") and ask.month - m < 2 * WALKS for w, _, _, m in ask.placed):
            return []                    # on its way
        raise Stop("%s, and %s" % (ask.no_farm, all_bought(city)))
    f = sold[0]
    dn, can = f.cost + min(f.most, farms * A_FIELD) * f.price, max(0, hands.purse(city) - reserve(city)) // 2 + yearly(city)
    if dn > can:
        raise Stop("%s; %s from %s would cost %d Dn a year, the city can find %d" % (ask.no_farm, f.good.lower(), f.city, dn, can))
    return [Step("route " + f.city, f.cost)] * (not f.open) + [Step("buy " + f.good, dn - f.cost)]


def all_bought(city):
    """Why no more food can be bought."""
    came = ["%s has sold all its %s for this year (%d loads)" % (f.city, f.good.lower(), f.most) if f.brought >= f.most else
            "%s has brought %d loads of %s so far this year, about %d of its %d come in a year" % (f.city, f.brought, f.good.lower(), f.comes, f.most)
            for f in foods_abroad(city) if f.ordered]
    return "all food sold abroad is ordered already, more than the ships and caravans carry doesn't come: " + "; ".join(came) if came else "no trade city sells more food"


def foods_abroad(city):
    """The foods trade cities sell, those on open routes and cheap ones first. Ordered: he buys it already, up to STOCK or more."""
    text, out = city.look("routes"), []
    imports = {g: int(n) or STOCK for g, n in re.findall(r"^- (\w+): .*; import up to (\d+)", city.look("trade"), re.M)}       # 0 is without a limit
    for name, rest in re.findall(r"^- (.+?) \((?:land|sea) route\): (.*)$", text, re.M):
        cost, is_open = re.search(r"costs (\d+) Dn", rest), rest.startswith("open")
        goods = re.findall(r"(\w+) (\d+)/(\d+)", rest.split("Sells:")[1].split("Buys:")[0]) if "Sells:" in rest else []
        for good, n, most in goods:
            price_ = re.search(r"\b%s (\d+)/\d+" % good, text.split("Prices")[-1])
            if good.lower() in facts.FOODS and price_:
                share = A_ROUTE / len({good} | {g for g, _, _ in goods if g in imports})
                out.append(Food(good, name, is_open, int(cost[1]) if cost else 0, int(n), int(most), int(price_[1]),
                                is_open and imports.get(good, 0) >= STOCK, max(int(n), min(int(most), share))))
    return sorted(out, key=lambda f: (not f.open, f.cost, f.price))


def feeds_more(city, ask):
    """Whether food for a new part of the city is in reach; else a Stop that says so. What is ordered abroad is in fed(), as far as it comes."""
    has, room = fed(city), housing(city)
    if has >= room + A_BLOCK:
        return
    if not ask.no_farm:
        found = [search.find(city, f, alone=True) for f in farms_here(city)]       # a granary comes with it if need be
        ask.no_farm = None if any(orders for orders, _ in found) else "no place for a farm (%s)" % (
            found[0][1] if found else "Rome allows none here")
    more = sum(f.comes for f in foods_abroad(city) if not f.ordered) / A_MOUTH if ask.no_farm else 0
    if ask.no_farm and has + more < room + A_BLOCK:
        raise Stop("there is food for %d people and room for %d; %s, and %s" % (
            has, room, ask.no_farm, "food for %d more is all that can be bought abroad" % more if more else all_bought(city)))
    more_food(city, ask, math.ceil(A_BLOCK * A_MOUTH / A_FIELD))


def empty_markets(city):
    return sum(k[0] == "market" and why == "no stock" for k, why in facts.idle(city.look("idle")).items())


def homes_steps(city, ask):
    """Few homes stand beside the old ones. More become new parts of the city, block after block: the next when people live in the last and there is food,
    and what the new houses wait for comes before it."""
    lacks = ask.n - ask.now - sum(A_LOT for w, _, _, m in ask.placed if w == "housing" and ask.month - m <= WALKS)
    if lacks < A_BLOCK and not ask.lots:
        return [Step("housing", None)] * math.ceil(max(0, lacks) / A_LOT)
    hs, free = facts.houses(city), hands.spare(city)
    new = [h for h in hs if (h.x, h.y) in ask.lots]
    lacks_food = math.ceil(max(0, max(housing(city), sum(h.people for h in hs)) - fed(city)) * A_MOUTH / A_FIELD)
    try:
        steps = more_food(city, ask, lacks_food if ask.lots else 0)
    except Stop:                         # said before the next block
        steps = []
    waits = collections.defaultdict(list)
    for h in sorted(new, key=lambda h: -h.people):
        waits[hands.service_for(h.text.split("\n")[0])].append(h)
    for what, those in sorted(((w, hs) for w, hs in waits.items() if w), key=lambda x: -sum(h.people for h in x[1]))[:3]:
        at = those[0]
        if not (what == "market" and empty_markets(city)) and not promised(ask, what, at.x, at.y, search.STEPS, 2 * WALKS):
            steps.append(Step(what, (at.x, at.y)))
    if any("desirab" in h.text.split("\n")[0] for h in new):
        steps.append(Step("gardens", None))
    can = [s for s in steps if price(city, s)[1] <= max(0, free)]
    if lacks <= 0 or sum(h.size ** 2 for h in new) < LIVED_IN * len(ask.lots):
        return can
    out = int(re.search(r"unemployed \((\d+)%", city.look("labour"))[1])
    money = hands.purse(city) - reserve(city)
    can_pay = money + yearly(city)
    if money < LEAST and not can:
        raise Stop("a new part of the city costs %d Dn or more, %d can be spent and %d is kept back" % (LEAST, max(0, money), reserve(city)))
    if lacks * A_HOME > 3 * can_pay:
        raise Stop("costs about %d Dn, the city can find %d in a year%s" % (lacks * A_HOME, max(0, can_pay), "; homes %d is in reach" % (
            can_pay // A_HOME // 100 * 100) if can_pay >= A_HOME * 100 else ""))
    try:
        feeds_more(city, ask)
    except Stop:                         # what those who live there wait for goes on
        if can:
            return can
        raise
    orders, lots, dn = blocks.plan(city) if out <= NO_WORK and money >= LEAST else (None, "%d%% of the people have no work" % out, 0)
    if not orders:
        if can:
            return can
        raise Stop(lots)
    ask.block = orders, lots, dn
    return can + [Step("block", None)]


def goods_steps(city, ask, good, n):
    """What a year's n loads of a good still lack, by the chain as it stands: raw material in store counts as made, and the workshops it can feed come
    before more of it. The check after some months adds one where the figure stays low."""
    parent = good if good in search.MADE_OF else next(g for g, r in search.STUFF.items() if r == good)
    raw, shop = search.MADE_OF[parent]
    c = facts.chains(city.look("supply")).get(parent)
    if not c:
        raise Stop("there is no way to make %s here" % good.lower())
    a_raw = A_FARM if raw.endswith("_farm") else A_MINE
    stuff, shops = search.STUFF[parent], 0
    if good == parent:
        shops, loads = math.ceil(n / A_SHOP) - c["shops"], n
    else:
        loads = n + A_SHOP * c["shops"]
    if ask.month >= WALKS and ask.month - ask.last >= 2 * WALKS and not done(ask):       # all stands and it is still too little
        lacks = sum(b - a for a, b in works(city, good))
        if lacks:
            raise Stop("those who make it lack %d workers, %d are free" % (lacks, max(0, hands.spare(city))))
        ask.more["raw" if c["idle"] and not c["rawstock"] or good != parent else "shop"] += 1
        ask.last = ask.month
    lying = c["rawstock"] if good == parent else 0
    raws = max(0, math.ceil((loads - lying) / a_raw) - c["raw"] + ask.more["raw"])
    if c["none"]:
        if not any(re.search(r"Sells:.*\b%s \d" % stuff, ln) and ": open" in ln for ln in city.look("routes").splitlines()):
            raise Stop("the land has no %s and no open route sells it" % stuff.lower())
        raws = 0
        city.do([{"do": "trade", "good": stuff.lower(), "set": "import", "amount": 2 * max(1, c["shops"] + shops)}])
    shops = max(0, shops + ask.more["shop"])
    fed = shops if c["none"] else min(shops, max(0, int((c["raw"] * a_raw + lying) / A_SHOP) - c["shops"]))
    if raws or shops:
        ask.link = "%s: %d loads of %s in store, %d workshops, %d of them waiting for it, %d loads made last year and %d this year; short of %s" % (
            (parent.lower(), c["rawstock"], stuff.lower(), c["shops"], c["idle"]) + made(city, good)[::-1] +
            (" and ".join(["%d %s" % (k, w.replace("_", " ")) for k, w in ((shops, shop), (raws, raw)) if k]),))
    return [Step(shop, None)] * fed + [Step(raw, None)] * raws + [Step(shop, None)] * (shops - fed)


def sell_steps(city, ask):
    rows, can, steps = buyers(city, ask.what), 0, []
    if not rows:
        raise Stop("no trade city buys %s" % ask.what.lower())
    for name, is_open, cost, sea, _, most in rows:     # (the route is paid when the goods are under way)
        if can >= ask.n * ENOUGH:
            break
        can += most
        if not is_open:
            steps.append(Step("route " + name, cost))
        if sea and not docks(city) and "dock" not in ask.built and Step("dock", None) not in steps:
            steps.append(Step("dock", None))
    if can < ask.n * ENOUGH:
        raise Stop("the trade cities buy at most %d loads of %s a year" % (sum(r[-1] for r in rows), ask.what.lower()))
    line = re.search(r"^- %s: (.*)$" % ask.what, city.look("trade"), re.M)
    used = int((re.search(r"used (\d+)", line[1]) or [0, 0])[1]) if line and ask.what in search.MADE_OF else 0
    if line and "export" not in line[1].replace("can export", ""):
        steps.append(Step("export", None))
    lying = int((re.search(r"(\d+) in warehouses", line[1]) or [0, 0])[1]) if line else 0
    if lying >= ask.n * LYING:
        ask.link = "%d loads of %s lie in the warehouses, %d sold this year of the %d the open routes take: the sale is short, not the making" % (
            lying, ask.what.lower(), sum(r[4] for r in rows if r[1]), sum(r[5] for r in rows if r[1]))
        if not steps and ask.month - max(0, ask.last) >= WALKS:
            raise Stop("nothing to build")
        return steps[::-1]
    if city.history()[-1]["month"] < 6:          # too early in the year to tell what the houses take: at most what was made
        used = max(used, made(city, ask.what)[1])
    n = ask.n + a_year(city, used, used) if ask.what in search.MADE_OF else ask.n
    return goods_steps(city, ask, ask.what, n) + steps[::-1]


def docks(city):
    grid = city.grid()
    by_sea = [k for k, c in grid.items() if c == "b" and any(grid.get((k[0] + dx, k[1] + dy)) == "~" for dx, dy in places.SIDES)]
    return any(city.look("building", *k).startswith("Dock") for k in by_sea)


def food_steps(city, ask):
    farms = int((re.search(r"(\d+) farms or wharves", city.look("housing")) or [0, 0])[1])
    a_farm = min(12, max(A_FIELD, ask.now * A_MOUTH / farms)) if farms else A_FIELD
    young = sum(w in monthly.FARMS and ask.month - m < 2 * WALKS for w, _, _, m in ask.placed)       # not harvested yet
    return more_food(city, ask, math.ceil((ask.n - ask.now) * A_MOUTH / a_farm) - young)


def service_steps(city, ask):
    """As few buildings as reach the houses that lack the service: each time the spot by the road with most such people within a walk."""
    grid, r = city.grid("roads"), reached(city, ask.what)
    street = {k for k, c in grid.items() if c == "="}
    people = sum(h.people for h in r)
    wait = {(h.x, h.y): h.people for h, yes in r.items() if not yes and not promised(ask, ask.what, h.x, h.y, search.STEPS, WALKS)}
    left, steps = sum(wait.values()) - people * (100 - ask.n) / 100, []
    near = {}
    for hx, hy in wait:
        side = search.WATERS.get(ask.what)
        near[(hx, hy)] = places.square(hx - side, hy - side, 2 * side + 1) & street if side else \
            set(search.spread([z for z in places.square(hx - 2, hy - 2, 5)], street, search.STEPS * .6))
    while left > 0 and wait:
        at = collections.Counter()
        for h, tiles in near.items():
            for z in tiles:
                at[z] += wait[h]
        if not at:
            break
        z, _ = at.most_common(1)[0]
        got = [h for h in near if z in near[h]]
        steps.append(Step(ask.what, max(got, key=wait.get)))
        for h in got:
            left -= wait.pop(h)
            del near[h]
    helper = {"theater": "actor_colony", "amphitheater": "gladiator_school"}.get(ask.what)
    if steps and helper and not any(r.values()) and helper not in ask.built:
        steps.insert(0, Step(helper, steps[0].near))
    return steps


def better_steps(city, ask):
    """What the three largest groups of houses wait for: a service, beauty, or a good of which the city makes too little."""
    steps = []
    for g in sorted((g for g in monthly.groups(city.look("housing")) if g["xy"]), key=lambda g: -g["people"])[:3]:
        what, good = hands.service_for(g["need"]), re.search(r"supplies of (\w+)", g["need"])
        if "desirab" in g["need"].lower():
            steps += [Step("gardens", None)] if not promised(ask, "gardens", 0, 0, months=WALKS) else []
        elif what:
            kinds = [what] + ["theater"] * (what == "amphitheater")
            steps += [Step(k, g["xy"][0]) for k in kinds if ask.built[k] < OF_A_KIND and not promised(ask, k, *g["xy"][0])][:1]
        elif good and good[1].capitalize() in search.MADE_OF and not promised(ask, good[1], 0, 0, months=2 * WALKS):
            this, last = made(city, good[1].capitalize())
            ask.placed.append((good[1], 0, 0, ask.month))
            steps += goods_steps(city, ask, good[1].capitalize(), a_year(city, this, last) + 10)
    return steps


def safety_steps(city, ask):
    steps = []
    for what, x, y in hot(city):
        if not promised(ask, what, x, y, search.STEPS) and not any(s.what == what and abs(s.near[0] - x) + abs(s.near[1] - y) < search.STEPS for s in steps):
            steps.append(Step(what, (x, y)))
    return steps


STEPS = dict(homes=homes_steps, make=lambda city, ask: goods_steps(city, ask, ask.what, ask.n), sell=sell_steps, food=food_steps, service=service_steps,
             better=better_steps, safety=safety_steps)


# ---- carrying them out
def price(city, step, ask=None):
    """(Dn, workers) of a step; a building's own figures from the game."""
    if step.what == "block":             # those who move in staff it
        return ask.block[2], 0
    if step.what.startswith(("route ", "buy ")):
        return step.near, 0
    fixed = dict(housing=(15, 0), gardens=(GARDENS, 0), export=(0, 0)).get(step.what)
    if fixed:
        return fixed
    m = offered(city, step.what)
    if not m:
        raise Stop("the game offers no %s here" % step.what.replace("_", " "))
    return m[0] + 20, m[1]               # and some road


def offered(city, what):
    """(Dn, workers) of a building if Rome allows it here."""
    for name in monthly.FARMS if what == "farm" else (what,):
        m = re.search(r"\(\dx\d, (\d+) Dn, (\d+) workers", city.look("overlay", "fit_" + name, 0, 0, 0, 0))
        if m:
            return int(m[1]), int(m[2])


def farms_here(city):
    """The farms Rome allows here."""
    return [f for f in monthly.FARMS if offered(city, f)]


def put(city, what, near, keep):
    """Builds one thing: (what stands now, why nothing does). A workplace with no store in reach gets one."""
    if what == "farm":
        said = []
        for farm in farms_here(city):
            new, why = put(city, farm, near, keep)
            if new or "money" in why:
                return new, why
            said.append(why)
        return [], said[0] if said else "Rome allows no farm here"
    empty = empty_markets(city) if what == "market" else 0
    if empty > 1:
        return [], "%d markets stand empty, there is too little food" % empty
    new, why = places.place(city, what, near=near, reserve=keep)
    if new or what in search.SERVICES or "money" in why:
        return new, why
    store = "granary" if what in monthly.FARMS else "warehouse"
    if what in LAND:                     # the land decides where; its store follows
        new, _ = places.place(city, what, reserve=keep, alone=True)
        return (new + places.place(city, store, reserve=keep)[0], None) if new else (new, why)
    if store in why:
        new, _ = places.place(city, store, reserve=keep)
        more, why = places.place(city, what, reserve=keep) if new else ([], why)
        new += more
    return new, why


def carry(city, ask, name):
    """One step for one ask, whatever it is: [(what, x, y)] or a Stop."""
    keep = reserve(city)
    if name.what.startswith("route "):
        if "opened" not in city.order([{"do": "open_route", "city": name.what[6:]}]):
            raise Stop("the route to %s could not be opened" % name.what[6:])
        return [(name.what, 0, 0)]
    if name.what.startswith("buy "):
        city.do([{"do": "trade", "good": name.what[4:].lower(), "set": "import", "amount": STOCK}])
        return [(name.what, 0, 0)]
    if name.what == "export":
        city.do([{"do": "trade", "good": ask.what.lower(), "set": "export", "amount": 2 if ask.what in search.MADE_OF else 0}])
        return []
    if name.what == "block":
        orders, lots, _ = ask.block
        if city.do(orders):
            ask.lots |= set(lots)
            return [("block", *lots[0])]
        return []
    if name.what == "gardens":
        grid = city.grid()
        hs = [h for h in facts.houses(city, grid) if not ask.lots or (h.x, h.y) in ask.lots]
        chosen = places.beauty(city, 20, hs, grid, DECENT if ask.lots else 0, GARDENS)
        places.beautify(city, chosen, grid)
        return [("gardens", 0, 0)] * bool(chosen)
    new, why = put(city, name.what, name.near, keep)
    if not new:
        if name.what == "farm" and "money" not in why:
            ask.no_farm = "no more farms: " + why
        raise Stop("%s: %s" % (name.what.replace("_", " "), why))
    return [(b.what, b.x, b.y) for b in new]


def costs_a_year(city):
    """(what came in last year, what had to be paid: all but buildings and imports, which can wait)."""
    m = re.search(r"Last year: .*? = (\d+); spending (.*?) = ", city.look("finance"))
    return (int(m[1]), sum(int(n) for k, n in re.findall(r"(\w+) (\d+)", m[2]) if k not in ("imports", "construction"))) if m else (0, 0)


def reserve(city):
    """What stays in the treasury: what two months cost."""
    return max(500, costs_a_year(city)[1] // 6)


def yearly(city):
    income, paid = costs_a_year(city)
    return max(0, income - paid)


def month(city, asks):
    """One month's work on all the asks, the first first; hands promised to one are not free for the next."""
    free = hands.spare(city)
    for ask in asks:
        ask.now = figure(city, ask)
        if ask.kind == "better" and ask.n is None:
            ask.n = round(ask.first + .5, 2)
        if done(ask) and not ask.lots:
            ask.stop = None
            continue
        try:
            free -= begin(city, ask, free)
        except Stop as e:
            ask.stop = str(e)


def begin(city, ask, free):
    """Does what is missing if hands and money allow the whole of it, else says so; returns the hands it takes."""
    ask.stop, steps, hired = None, STEPS[ask.kind](city, ask), 0
    if not steps:
        return 0
    costs = {s.what: price(city, s, ask) for s in set(steps)}
    begun = any(n for w, n in ask.built.items() if w != "house lots")
    whole = steps[:1] if begun or ask.kind in ("better", "safety") or ask.lots else steps        # what is begun is finished as far as it goes
    dn, need = (sum(costs[s.what][i] for s in whole) for i in (0, 1))
    have = hands.purse(city) - reserve(city)
    money = have if ask.most is None else min(have, ask.most - ask.spent)
    why = ["costs about %d Dn, %s" % (dn, "the limit leaves %d" % money if money < have else "%d can be spent and %d is kept back" %
                                      (max(0, have), reserve(city)))] if dn > money else []
    if why:
        month_ = yearly(city) / 12
        why[0] += " (max %d would do)" % (ask.spent + dn) if money < have and dn <= have else ", which the city earns in %d months" % math.ceil((dn - have) / month_) if month_ > 20 else ""
    if need > max(0, free):
        why.insert(0, "needs %d workers, %d are free%s" % (need, max(0, free), more_hands(city, need - max(0, free))))
        if len(why) == 1:
            gather(city, ask, need - max(0, free), money - dn)
    if why:
        raise Stop("; ".join(why))
    lots = sum(s.what == "housing" for s in steps)
    if lots and steps[0].what == "housing":
        return house(city, ask, min(lots, max(1, money // 15)))
    failed = {}                          # of a chain of goods: a link that finds no place doesn't stop those that help without it
    for s in (s for s in steps if s.what != "housing"):
        if s.what in failed or NEEDS.get(s.what) in failed or failed and s.what.startswith("route "):
            continue
        cost, hands_ = costs[s.what]
        if hands_ > max(0, free - hired):
            raise Stop("needs %d workers more, %d are free" % (hands_, max(0, free - hired)))
        before = hands.purse(city)
        if cost > money:
            raise Stop("costs about %d Dn more, %d can be spent" % (cost, max(0, money)))
        try:
            new = carry(city, ask, s)
        except Stop as e:
            if ask.kind not in ("make", "sell"):
                raise
            failed[s.what], new = e, []
        for what, x, y in new:
            ask.placed.append((what, x, y, ask.month))
            ask.built[what] += 1
            ask.last = ask.month
        paid = before - hands.purse(city)
        ask.spent, money, hired = ask.spent + paid, money - paid, hired + (0 if s.what in failed else hands_)
    if failed:
        raise Stop("; ".join(map(str, failed.values())))
    return hired


def more_hands(city, short):
    """What would bring the workers that are missing."""
    room = int((re.search(r"room for (\d+) more", city.look("population")) or [0, 0])[1])
    lacks = math.ceil(short / AT_WORK - room)
    return ("; homes %d would bring them" % (math.ceil(lacks / 100) * 100) if lacks > 0 else "; there is room for them, they come in time")


def house(city, ask, lots):
    before = hands.purse(city)
    new, why = places.place(city, "housing", lots)
    for b in new:
        ask.placed.append(("housing", b.x, b.y, ask.month))
    ask.built["house lots"] += len(new)
    ask.spent += before - hands.purse(city)
    ask.last = ask.month if new else ask.last
    if len(new) < lots:
        raise Stop("%s for %d more people beside the old houses; homes %d or more is built as a new part of the city" % (why, (lots - len(new)) * A_LOT, A_BLOCK))
    return 0


def gather(city, ask, short, money):
    """Homes for the workers an ask lacks, once, if they are few and there is no room for them yet."""
    room = int((re.search(r"room for (\d+) more", city.look("population")) or [0, 0])[1])
    lots = math.ceil((short / AT_WORK - room) / A_LOT)
    if 0 < short <= GATHER and lots > 0 and money >= lots * 15 and not ask.built["house lots"]:
        house(city, ask, lots)


SAID = dict(homes="room for %s more people", make="%s loads made a year", sell="%s loads sold a year", food="food for %s people a year", service="it reaches %s%% of the people",
            better="the average house stands at level %s", safety="%s buildings about to burn or fall, or with criminals and no prefecture near")


def answer(ask):
    """One line for the governor."""
    state = "done" if done(ask) else "stopped" if ask.stop else "under way"
    ago = ask.month - ask.last
    if state == "under way":
        state += ", the last of it built %s" % ("this month" if ago < 1 else "%d months ago" % ago) if ask.last >= 0 else ", though nothing is missing that he can build"
    first = " (%s at first%s)" % (ask.first, "; %d live here" % ask.people if ask.kind == "food" else "") if ask.kind not in ("homes", "sell") else ""
    if state == "done" and ask.kind != "safety" and not ask.built:
        state += ", he had it before" if ask.kind != "food" or ask.n >= ask.people else ", but %d is fewer than live here: food N counts people, not loads" % ask.n
    built = ", ".join(w if w.startswith(("buy ", "route ")) else "%d %s" % (n, w.replace("_", " ")) for w, n in ask.built.items() if n)
    return "%s: %s: %s%s%s%s%s" % (ask.line, state, "" if done(ask) or not ask.stop else ask.stop + "; ", SAID[ask.kind] % (max(0, ask.now) if ask.kind == "homes" else ask.now), first,
                                 "; built %s for %d Dn" % (built, ask.spent) if built else "", "; as he found it: " + ask.link if ask.link and not done(ask) else "")


def cared(city, since):
    """What had stopped and what he did about it since a month of play, a line each: what the monthly care noted down."""
    found, path = collections.Counter(), os.path.join(city.dir, "fixes.jsonl")
    if os.path.exists(path):
        with open(path) as f:
            for r in map(json.loads, f):
                if r["kind"] == "idle" and "set going" in r["outcome"] and r["month"] >= since:
                    found[(r["key"].replace("_", " "), r["reason"], r["outcome"])] += 1
    fixed = {"shut": "opened", "workshops wait for it": "built"}
    return ["he looked after: %s, %s: %s%s" % (what, why, fixed.get(why, "takes goods again") if done == "set going" else done, " (%d)" % n if done == "set going" and n > 1 else "")
            for (what, why, done), n in found.items()]


def year(city, asks, settings, start, months, each=None):
    """A year (or what is left of it) under a list of asks; returns (month, facts, the answers). each(month) is called after every month."""
    orders = [{"do": k, "value": v} for k, v in settings.items()]
    for m in range(start, start + months):
        if orders:
            city.order(orders)
        month(city, asks)
        city.step(m + 1)
        for a in asks:
            a.month += 1
        if each:
            each(m + 1)
    for a in asks:
        a.now = figure(city, a)
    f = facts.facts(city)
    facts.log(city, f, start + months)
    return start + months, f, [answer(a) for a in asks] + cared(city, start)
