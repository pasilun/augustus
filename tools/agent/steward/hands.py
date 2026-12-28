"""The steward's five hands behind a course: a yearly sum (Dn) for homes, work, food, houses and safety, with the tax and the wages.
The governor never sees what is below. Each hand gets the city and a sum, and returns (Dn spent, what it did or what stopped it)."""
import collections, re
from ap import hands as monthly
from . import facts, places, town, town2
AREAS = ("homes", "work", "food", "houses", "safety")
JOBS = dict(library=20, academy=30, school=10, amphitheater=12, theater=8, market=5, temple_ceres=2, doctor=5, hospital=30, baths=10, barber=2,
            prefecture=6, well=0, fountain=4)
TOWNS = (("east", 4500, town2.TOWN), ("west", 3500, town.TOWN))


def parse(text):
    """A course in words to {area: sum}."""
    course = {}
    for word in text.replace(",", " ").split():
        k, _, v = word.partition("=")
        if k not in AREAS + ("tax", "wages") or not re.fullmatch(r"\d+", v):
            raise ValueError('not understood: "%s". A course looks like: homes=0 work=0 food=0 houses=0 safety=0 tax=8 wages=30' % word)
        course[k] = int(v)
    return course


def spare(city):
    return facts.spare_workers(city.look("labour"))


def purse(city):
    return int(re.search(r"treasury (-?\d+)", city.look("finance"))[1])


def counted(names):
    return ["%d %s" % (n, k.replace("_", " ")) for k, n in names.items() if n]


def homes(city, money):
    done, out, spent = city.recall("towns") or [], [], 0
    for name, need, parts in TOWNS:
        if name in done or money - spent < need:
            continue
        if purse(city) < need:
            out.append("not enough money in the treasury for a new town (%d Dn)" % need)
            break
        cost = sum(x[3] for part in parts for x in city.do(part))
        spent += cost
        done.append(name)
        city.remember("towns", done)
        out.append("a new town for %d Dn" % cost if cost else "no free ground for a new town")
    if money - spent >= 100:
        lots, why = places.place(city, "housing", min(40, (money - spent) // 15))
        cost = sum(x.cost for x in lots)
        spent += cost
        out.append("single homes beside the old ones for %d Dn" % cost if lots else why + " for single homes")
    return spent, out


def work(city, money):
    """Fills what the open routes still buy, dearest gap first: raw material where workshops wait for it, else a workshop, or both."""
    buys, chain, last = facts.routes(city.look("routes")), facts.chains(city.look("supply")), city.recall("sold") or {}
    spent, built, free, short = 0, collections.Counter(), spare(city), False
    gaps = sorted(((buys[g][1] - last.get(g, 0)) * buys[g][2], g) for g in buys if g in places.MADE_OF)[::-1]
    for _, good in gaps + ([(0, "Furniture")] if "Furniture" in chain else []):
        c = chain.get(good)
        if not c or c["none"] or (good in buys and last.get(good, 0) >= .95 * buys[good][1] and c["idle"] == 0) or (good not in buys and c["stock"] > 10):
            continue
        raw, shop = places.MADE_OF[good]
        for what in [raw] * min(3, (c["idle"] + 1) // 2) if c["idle"] else [shop] * 2 if c["rawstock"] >= 8 else [raw, shop]:
            if money - spent < 60:
                break
            if free < 10:
                short = True
                break
            for b in places.place(city, what)[0]:
                spent += b.cost
                free -= 10
                built[what] += 1
        if good in buys:
            city.do([{"do": "trade", "good": good.lower(), "set": "export", "amount": 2}])
    return spent, counted(built) + (["stopped: no free workers"] if short else []) or \
        ["no more work to be had: the routes are full or there is no plot or money"]


def food(city, money):
    spent, out = 0, []
    if not city.recall("granaries") and money >= 200 and spare(city) >= 20:
        old = re.findall(r"Granary \d+ at \((\d+),(\d+)\)", city.look("stores"))
        new, _ = places.place(city, "granary", 2)
        if new:                          # the old ones, among the houses, fetch the food from them, eight loads at a time
            city.do([{"do": "storage", "x": int(x), "y": int(y), "good": f, "set": "get"} for x, y in old for f in ("wheat", "vegetables", "fruit")])
        city.remember("granaries", 1)
        spent += 100 * len(new)
        out.append("%d granaries beside the farms" % len(new))
    can = (money - spent) // 60
    n = min(can, max(0, spare(city) // 10))
    if can > 0 and n == 0:
        out.append("no free workers for farms")
    if n > 0:
        farms, why = places.place(city, places.FARM, min(n, 12))
        spent += sum(b.cost for b in farms)
        out.append("%d farms" % len(farms) if farms else why)
        if len(farms) < n:
            for line in city.look("routes").splitlines():
                if ": open." in line and "Sells:" in line:
                    for good in re.findall(r"(Fruit|Wheat|Vegetables|Fish|Meat) \d+/\d+", line.split("Buys:")[0]):
                        city.do([{"do": "trade", "good": good.lower(), "set": "import", "amount": 10}])
                        out.append(good.lower() + " bought from abroad")
    return spent, out


def service_for(need):
    """What a group of houses waits for, as a building, or None (beauty, or goods, which a market more doesn't make)."""
    if "supplies of" in need and "food" not in need:
        return None
    return next((b[0] for r, b in monthly.NEEDS if r in need.lower()), "amphitheater" if "entertain" in need.lower() else None)


def houses(city, money):
    grid = city.grid()
    chosen, cost, out, spent = [], 0, [], 0
    for c in places.beauty(city, 40, facts.houses(city, grid), grid):
        if cost + places.BEAUTY[c[0]][1] > money * .6:
            break
        cost += places.BEAUTY[c[0]][1]
        chosen.append(c)
    if chosen:
        places.beautify(city, chosen, grid)
        spent = cost
        out.append("%d gardens, statues and plazas" % len(chosen))
    built, free, lack = collections.Counter(), spare(city), set()
    for group in sorted(monthly.groups(city.look("housing")), key=lambda g: -g["people"])[:8]:
        what = service_for(group["need"])
        if not what or not group["xy"] or built[what]:
            continue
        for xy in group["xy"][:2]:
            if spent >= money:
                break
            if free < JOBS.get(what, 10):
                lack.add(what.replace("_", " "))
                break
            new, _ = places.place(city, what, near=xy)
            spent += sum(b.cost for b in new)
            built[what] += len(new)
            free -= len(new) * JOBS.get(what, 10)
    return spent, out + counted(built) + (["no free workers for " + ", ".join(sorted(lack))] if lack else [])


def safety(city, money):
    spent, n, near = 0, 0, []
    for _, x, y in sorted(((int(c), x, y) for (x, y), c in city.grid("crime").items() if c.isdigit() and int(c) >= 3), reverse=True):
        if spent + 30 > money:
            break
        if any(abs(x - a) + abs(y - b) < 12 for a, b in near):
            continue
        new, _ = places.place(city, "prefecture", near=(x, y))
        spent += sum(b.cost for b in new)
        n += len(new)
        near.append((x, y))
    return spent, ["%d prefectures where crime is highest" % n if n else "no place with much crime"]


HAND = dict(homes=homes, work=work, food=food, houses=houses, safety=safety)


def sums(area, left, quarter):
    """What an area may spend in this quarter of the year: work a quarter of the rest each time, houses in two parts, the others at once."""
    if left <= 0:
        return 0
    if area == "work":
        part = left / max(1, 4 - quarter)
    elif area == "houses":
        part = left / 2 if quarter == 1 else left if quarter == 3 else 0
    else:
        part = left if quarter == 0 else 0
    return int(max(part, min(left, 130))) if part else 0


def year(city, course, start, months):
    """One year (or what is left of it) under a course; returns (month, facts, the steward's report)."""
    spent, did, sold = collections.Counter(), collections.defaultdict(list), {}
    settings = [{"do": k, "value": course[k]} for k in ("tax", "wages") if k in course]
    left, month = {a: course.get(a, 0) for a in AREAS}, start
    order = ("food", "work", "homes", "houses", "safety") if course.get("homes", 0) >= 3500 else AREAS
    while month < start + months:
        n, quarter = min(3 - (month + 1) % 3, start + months - month), (month - start) // 3
        if settings:
            city.order(settings)
        for area in order:
            money = sums(area, left[area], quarter)
            if money:
                cost, words = HAND[area](city, money)
                left[area] -= cost
                spent[area] += cost
                did[area] += words
        month += n
        city.step(month)
        for good, r in facts.routes(city.look("routes")).items():
            sold[good] = max(sold.get(good, 0), r[0])
    city.remember("sold", sold)
    f = facts.facts(city)
    facts.log(city, f, month)
    return month, f, ["%s: %d Dn: %s" % (a, spent[a], ", ".join(dict.fromkeys(did[a])) or "nothing") for a in AREAS if course.get(a)]


def play(city, courses, years, month=0):
    """Some years from `month` under one course a year, the last one again when they run out; returns the facts, first today's, and the reports."""
    told, said = [facts.facts(city)], []
    for y in range(years):
        month, f, report = year(city, parse(courses[min(y, len(courses) - 1)]), month, 12 if month else 11)
        told.append(f)
        said.append(report)
    return told, said
