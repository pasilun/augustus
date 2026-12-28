"""One way to find a place, the same for every building. What differs between them is the table NEEDS: whose goods a building takes in, where its
own go, or that its walkers serve houses. The rest is the game's own answer: the overlay "roads" (which are joined to the city, where a new one can go), the overlay
fit_NAME (where the land takes it, its size, price and effect on the surroundings) and "check" (the plan tried on a copy of the city)."""
import collections, heapq, re
SIDES = ((1, 0), (-1, 0), (0, 1), (0, -1))
WALK, CLEAR = 4, 6                       # Dn for a tile of new road, and for one through trees; a tile of walk to a supplier counts as much
FAR = 40                                 # road tiles a cart goes and is back in time for the next load
STEPS = 20                               # road tiles a walker is counted on to go (DUTY_STEPS)
LONGEST = 160                            # Dn for one building's own road; a walker's way must stay short
LAID, CROSSED = "+t", "#:"               # the overlay "roads": where a new road can go (t: trees first), and what carts pass that is no road, as stairs
LOOKS = 1                                # Dn for a point of beauty given to a house or taken from it
TRIES = 12                               # plans tried on the copy
WORTH = 20                               # Dn for a house tile that gets a service it lacks; a tenth for one that has it
FOODS = ("wheat", "vegetables", "fruit", "fish", "meat")
MADE_OF = {"Pottery": ("clay_pit", "pottery_workshop"), "Oil": ("olives_farm", "oil_workshop"), "Wine": ("vines_farm", "wine_workshop"),
           "Furniture": ("timber_yard", "furniture_workshop"), "Weapons": ("iron_mine", "weapons_workshop")}
STUFF = {"Pottery": "Clay", "Oil": "Olives", "Wine": "Vines", "Furniture": "Timber", "Weapons": "Iron"}
STORES = {"granary": ("Granary", FOODS, "farm"), "warehouse": ("Warehouse", MADE_OF, "workshop or raw material")}
WATERS = {"well": 2, "fountain": 4}      # these serve the houses within so many tiles, without walkers
GROUND = {"fountain": ","}               # what the game takes anywhere but only works on this ground
SHOWN = {"baths": "bathhouse", "well": "water", "fountain": "water"}     # the overlay's name for a service, where it is another
SERVICES = ("market", "doctor", "hospital", "baths", "barber", "school", "library", "academy", "theater", "amphitheater", "temple_ceres", "temple_neptune",
            "temple_mercury", "temple_mars", "temple_venus", "prefecture", "engineers_post", "well", "fountain")


def workplaces(city, goods, kind):
    return [(int(x), int(y), 2 if kind == "workshop" else 3) for g in goods
            for x, y in re.findall(kind + r" at \((\d+),(\d+)\)", city.look("chain", g.lower()))]


def stores(city, kind, holding=""):
    return [(int(x), int(y), 3) for x, y in re.findall(kind + r" \d+ at \((\d+),(\d+)\)" + (r"[^\n]*Holds:[^\n]* %s (?:[4-9]|\d\d)" % holding if holding else ""),
                                                       city.look("stores"))]


def needs(city, what):
    """What a workplace must have within a cart's way, each group by its nearest: [(its name, [(x, y, size), ...])]; None for one that serves others."""
    for good, (raw, shop) in MADE_OF.items():
        if what == raw:
            return [("workshop or warehouse", stores(city, "Warehouse") + workplaces(city, [good], "workshop"))]
        if what == shop:
            return [(STUFF[good].lower(), stores(city, "Warehouse", STUFF[good]) + workplaces(city, [good], "producer")), ("warehouse", stores(city, "Warehouse"))]
    if what == "dock":
        return [("warehouse", stores(city, "Warehouse"))]
    return [("granary", stores(city, "Granary"))] if what.endswith("_farm") else None


def beside(x, y, s):
    """The tiles along the four sides of a building."""
    return [(x + i, y - 1) for i in range(s)] + [(x + i, y + s) for i in range(s)] + [(x - 1, y + i) for i in range(s)] + [(x + s, y + i) for i in range(s)]


def square(x, y, s):
    return {(x + i, y + j) for i in range(s) for j in range(s)}


def spread(starts, road, most=1e9):
    """How many road tiles it is from the starts to each tile of road."""
    dist = {z: 0 for z in starts if z in road}
    queue = collections.deque(dist)
    while queue:
        x, y = queue.popleft()
        if dist[(x, y)] >= most:
            continue
        for dx, dy in SIDES:
            z = (x + dx, y + dy)
            if z in road and z not in dist:
                dist[z] = dist[(x, y)] + 1
                queue.append(z)
    return dist


def cheapest(start, grid, free, most, ways=None, far=1e9):
    """From what each road tile costs to begin with, the cheapest way to every free tile by a new road: (cost, the tile before).
    ways: how far carts go to each of the first tiles; the whole way stays within `far`, and `ways` gets the length to each tile."""
    ways = {} if ways is None else ways
    dist, before, heap = dict(start), {}, [(c, k) for k, c in start.items()]
    base = dict(start)                   # what the way's first tile cost, so that the road's own price is known
    heapq.heapify(heap)
    while heap:
        c, k = heapq.heappop(heap)
        if c > dist[k]:
            continue
        for dx, dy in SIDES:
            z = (k[0] + dx, k[1] + dy)
            if z in free and z not in start:
                w = c + (CLEAR if grid[z] == "t" else WALK)
                if w < dist.get(z, 1e9) and w - base[k] <= most and ways.get(k, 0) < far:
                    dist[z], before[z], base[z], ways[z] = w, k, base[k], ways.get(k, 0) + 1
                    heapq.heappush(heap, (w, z))
    return dist, before


def looks(houses, points, reach, size):
    """What a building's effect on its surroundings is worth, by the tile of its corner."""
    out = collections.Counter()
    if points and reach:
        for hx, hy in houses:
            for i in range(-reach - size + 1, reach + 1):
                for j in range(-reach - size + 1, reach + 1):
                    d = max(-i - size + 1, i, -j - size + 1, j)
                    if d > 0:
                        out[(hx + i, hy + j)] += points * (reach + 1 - d) / reach
    return out


def path_to(gate, before):
    path = [gate]
    while path[-1] in before:
        path.append(before[path[-1]])
    return path[::-1]


def pieces(path, roads):
    """The way in the parts that are road or become it: what carts cross as it is, such as stairs, is left alone."""
    out = [[]]
    for z in path:
        if roads.get(z, "+") in CROSSED:
            out.append([])
        else:
            out[-1].append(z)
    return [p for p in out if any(roads.get(z, "+") in LAID for z in p)]


def drags(clear, *paths):
    """Orders that clear the trees, in runs along x, and lay the roads, a drag for each straight piece."""
    out = []
    for y in sorted({k[1] for k in clear}):
        xs = sorted(k[0] for k in clear if k[1] == y)
        first = last = xs[0]
        for x in xs[1:] + [None]:
            if x is not None and x == last + 1:
                last = x
            else:
                out.append({"do": "drag", "what": "clear_land", "x1": first, "y1": y, "x2": last, "y2": y})
                first = last = x
    for path in paths:
        start = path[0] if path else None
        for i in range(min(1, len(path) - 1), len(path)):        # (a single tile is a drag too)
            a, b, c = path[max(0, i - 1)], path[i], path[i + 1] if i + 1 < len(path) else None
            if c is None or i and (c[0] - b[0], c[1] - b[1]) != (b[0] - a[0], b[1] - a[1]):
                out.append({"do": "drag", "what": "road", "x1": start[0], "y1": start[1], "x2": b[0], "y2": b[1]})
                start = b
    return out


def spots(plots, size, grid, start, free, extra, most, stairs=(), ways=None, far=1e9):
    """Every plot with its cheapest way to the city's roads, the best first. Its road ends in a road, not on stairs."""
    dist, before = cheapest(start, grid, free, most, ways, far)
    for x, y in plots:
        gate = min((z for z in beside(x, y, size) if z in dist and z not in stairs), key=dist.get, default=None)
        if gate:
            yield dist[gate] + sum(2 for z in square(x, y, size) if grid[z] == "t") + extra(x, y), x, y, gate, before


def network(city):
    """The overlay of roads, without the tile of a warehouse that carts drive in on: no new road can begin there."""
    grid = city.grid()
    return {k: c for k, c in city.grid("roads").items() if grid.get(k) != "S"}


def passable(roads):
    """Where the way to a new place can go besides the city's own streets: the game's own answer."""
    return {k for k, c in roads.items() if c in LAID + CROSSED + "-"}


def knows(what):
    """Whether the search knows whom the building works for."""
    return what in SERVICES or what in STORES or what.endswith("_farm") or any(what in pair for pair in MADE_OF.values())


def find(city, what, near=None, reserve=0, alone=False):
    """The best place the game accepts: (orders, x, y), or (None, why there is none). alone: the first of its kind, its suppliers and stores come after it."""
    head = city.look("overlay", "fit_" + what, 0, 0, 0, 0)
    m = re.search(r"\((\d)x\d, (\d+) Dn, \d+ workers, desirability (-?\d+) within (\d+)", head)
    if not m:
        return None, "the game offers no %s here" % what.replace("_", " ")
    size, price, points, reach = map(int, m.groups())
    if price > int(re.search(r"treasury (-?\d+)", city.look("finance"))[1]) - reserve:
        return None, "not enough money"
    grid, roads = city.grid(), network(city)
    road = {k for k, c in roads.items() if c in "=#"}
    street = {k for k in road if roads[k] == "="}
    plots = [k for k, c in city.grid("fit_" + what).items() if c != "." and grid[k] in GROUND.get(what, grid[k])]
    if not plots:
        return None, "no land here suits it"
    bad = city.failed(what)
    plots = [(x, y) for x, y in plots if not any(max(abs(x - a), abs(y - b)) < size for a, b in bad)]
    houses = [k for k, c in grid.items() if c in "hHg"]
    if what in WATERS and near in houses:           # water has no walkers: from further off it does not reach the house that asked
        plots = [(x, y) for x, y in plots if max(abs(x - near[0]), abs(y - near[1])) <= WATERS[what]]
        if not plots:
            return None, "no free place within %d tiles of the house" % WATERS[what]
    beauty = looks(houses, points, reach, size)
    free, stairs, ways, name = passable(roads), {k for k, c in roads.items() if c in CROSSED}, None, None
    groups = [] if alone else needs(city, what)
    if what in STORES:
        kind, goods, name = STORES[what]
        work, most = workplaces(city, goods, "(?:producer|workshop)"), LONGEST
        served, ways = for_workplaces(work, stores(city, kind), road), spread([z for p in work for z in beside(*p) if z in road], road, FAR)
        start, why = {k: -served[k] for k in road if k in served}, "no %s within %d tiles by road" % (name, FAR)
    elif groups is None:
        served, most = for_houses(city, what, near, houses, street), 8 * WALK
        start, why = {k: -v for k, v in served.items()}, "no houses within %d tiles by road" % STEPS
    else:
        start, ways, why, most = {k: 0 for k in road}, collections.Counter(), None, LONGEST
        for works_with, places in groups:
            to = spread([z for p in places for z in beside(*p) if z in road], road, FAR)
            start = {k: c + WALK * to[k] for k, c in start.items() if k in to}
            ways = {k: max(ways[k], to[k]) for k in start}
            if not start and why is None:
                why = "no %s %s" % (works_with, "within %d tiles by road" % FAR if places else "for it to work with")
        name = " and ".join(g for g, _ in groups)
    if not start:
        return None, why
    first, beauties = dict(ways or {}), lambda x, y: -LOOKS * beauty[(x, y)]
    taken, last = [], None
    for _, x, y, gate, before in sorted(spots(plots, size, grid, start, free, beauties, most, stairs, ways, FAR if name else 1e9), key=lambda s: s[:3]):
        path, plot = path_to(gate, before), square(x, y, size)
        if plot & set(path) or any(max(abs(x - a), abs(y - b)) < size for a, b in taken):
            continue
        new = [z for z in path if roads[z] in LAID]
        orders = drags({z for z in plot | set(new) if grid[z] == "t"}, *pieces(path, roads)) + [{"do": "build", "what": what, "x": x, "y": y}]
        lines = city.plan(orders)
        if not any("nothing" in ln for ln in lines) and lines and re.search(r"built .* at \(%d,%d\)" % (x, y), lines[-1]):
            return orders, (x, y)
        last = re.sub(r"^\S+ ", "", lines[-1]) if lines else "no answer"
        if "money" in last:
            return None, "not enough money for it and its road"
        taken.append((x, y))
        if len(taken) >= TRIES:
            break
    if last:
        return None, "the game refused the best plots: " + last
    return None, short(what, plots, size, grid, roads, {k: 0 for k in street}, start, first, most // WALK, name)


def short(what, plots, size, grid, roads, street, start, ways, most, name):
    """Why none of the plots will do, in figures: how many there are, how many a road can join to the city at all, and what the nearest lacks."""
    free, stairs = passable(roads), {k for k, c in roads.items() if c in CROSSED}
    say = "%d places suit a %s" % (len(plots), what.replace("_", " "))
    found = list(spots(plots, size, grid, dict({k: 0 for k, c in roads.items() if c in "=#"}), free, lambda x, y: 0, 1e9, stairs))
    if not found:
        away = lambda p: min((abs(p[0] - x) + abs(p[1] - y) for x, y in street), default=0)
        return say + (", the nearest at (%d,%d); none can be joined to the city by road" % min(plots, key=away) if plots else " (one was pulled down on every other)")
    say += ", %d can be joined to the city by road" % len(found)
    near = sorted(spots(plots, size, grid, start, free, lambda x, y: 0, 1e9, stairs, ways), key=lambda s: s[:3])
    new = lambda s: sum(roads[z] in LAID for z in path_to(s[3], s[4]))
    ok = [s for s in near if new(s) <= most and (not name or ways[s[3]] <= FAR)]
    if ok or not near:
        return say + ", %d of them near enough, but no road there leaves room for it" % len(ok)
    _, x, y, gate, _ = near[0]
    if new(near[0]) > most:
        return say + "; the nearest, at (%d,%d), needs %d tiles of new road, he builds at most %d" % (x, y, new(near[0]), most)
    return say + "; the nearest, at (%d,%d), is %d tiles by road from its %s, at most %d will do" % (x, y, ways[gate], name, FAR)


def join(city, x, y, size):
    """Orders for the shortest road from a building that stands to the city's streets, or none."""
    grid, roads = city.grid(), network(city)
    dist, before = cheapest({k: 0 for k, c in roads.items() if c in "=#"}, grid, passable(roads), LONGEST)      # over a road that joins nothing it goes too
    gate = min((z for z in beside(x, y, size) if z in dist and roads[z] not in CROSSED), key=dist.get, default=None)
    path = path_to(gate, before) if gate else []
    return drags({z for z in path if grid[z] == "t"}, *pieces(path, roads))


INWAY = {"/": "stairs", "#": "a highway", "^": "rock", "~": "water", "t": "trees to clear", "b": "a cliff or a building", "x": "rubble", ".": "ground that takes no road"}


def stretch(city, a, b):
    """The way for a road from tile a to tile b by the game's own answer: the shortest over what takes a road or is crossed without one, else the one with
    the least in its way. As runs of tiles, [(what stands there or None, whether carts cross it, tiles)]. Trees are not cleared: the road tool doesn't."""
    grid, roads = city.grid(), city.grid("roads")
    fits = lambda z: roads.get(z, ".") in "+=-" and grid.get(z) != "S"
    crossed = lambda z: roads.get(z) in CROSSED
    cost = lambda z: 1 if fits(z) or crossed(z) else 1000
    dist, before, heap = {a: cost(a)}, {}, [(cost(a), a)]
    while heap:
        c, k = heapq.heappop(heap)
        if k == b:
            break
        for dx, dy in SIDES if c <= dist[k] else ():
            z = (k[0] + dx, k[1] + dy)
            if z in grid and c + cost(z) < dist.get(z, 1e9):
                dist[z], before[z] = c + cost(z), k
                heapq.heappush(heap, (dist[z], z))
    out = []
    for z in path_to(b, before):
        kind = (None, False) if fits(z) else (INWAY.get(grid.get(z), "a building"), crossed(z))
        if not out or out[-1][:2] != kind:
            out.append((*kind, []))
        out[-1][2].append(z)
    return out


def for_houses(city, what, near, houses, street):
    """What a walker's round from each tile of street is worth: the houses it reaches that lack the service, those round `near` before all others."""
    has, worth = city.grid(SHOWN.get(what, what)), collections.Counter()
    for hx, hy in houses + ([near] if near and near not in houses else []):
        w = WORTH * (1 if has.get((hx, hy), "0") in "0w?" else .1) * (10 if near and max(abs(hx - near[0]), abs(hy - near[1])) <= 2 else 1)
        if what in WATERS:
            r = WATERS[what]
            for z in square(hx - r, hy - r, 2 * r + 1) & street:
                worth[z] += w
        else:
            for z, d in spread([z for z in square(hx - 2, hy - 2, 5)], street, STEPS).items():
                worth[z] += w * (1 - d / (2 * STEPS))
    return worth


def for_workplaces(places, stores, road):
    """The same for a store: the workplaces whose carts have a shorter way to each tile than to the stores there are, by the tiles they save."""
    have, worth = spread([z for p in stores for z in beside(*p)], road), collections.Counter()
    for p in places:
        gates = [z for z in beside(*p) if z in road]
        now = min([have[z] for z in gates if z in have] + [2 * FAR])
        for z, d in spread(gates, road, FAR).items():
            worth[z] += WALK * max(0, now - d)
    return worth
