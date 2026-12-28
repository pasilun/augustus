"""A new part of the city on open ground, one block at a time: a ring of street around four rows of lots, with fountains, a market and a temple among
them. plan() finds where a home costs least, trees, streets and pipes counted, and tries it on a copy of the city."""
import functools, itertools, re
from ap import planner, replies, search
from . import places
PIPE, BASIN, PLOT, FIELD = 10, 80, 12, 8        # Dn for a tile of aqueduct, a reservoir, a lot with its share of services; what a tile of farmland counts
RANGE = planner.RESERVOIR_RANGE
AWAY = 2                                 # Dn a road tile between the block and the nearest granary counts as
WELL = 12                                # Dn more a lot where there are only wells: such a home holds half as many people
TRIES = 6                                # blocks tried on the copy of the city
LENGTHS = (16, 14, 12, 10, 9, 8, 7, 6)   # lots in a row
ROOM = 164                               # tiles, a side of the map at most


@functools.lru_cache(None)
def template(n):
    """A block with rows of n lots, in its own tiles (planner._place puts it on the map)."""
    middle = n // 2 if n > 9 else (n + 1) // 2 + 1
    temple = {"temple": planner._square(middle, 3, 2)} if n > 9 else {}
    s = dict({"market": planner._square(middle, 1, 2), "prefecture": [(1, 4)], "engineers_post": [(n, 4)]}, **temple)
    fountains = [(4, 1), (n - 3, 1)] if n > 9 else [(middle - 1, 1)]
    used = set(fountains) | {z for c in s.values() for z in c}
    return dict(road=ring(0, 0, n + 2, 6), lots=[(u, v) for v in range(1, 5) for u in range(1, n + 1) if (u, v) not in used], fountains=fountains, services=s, granary=[])


class Sums:
    """How many of some tiles lie in a rectangle, without counting them again."""
    def __init__(self, tiles, size=ROOM):
        self.s, tiles = [[0] * (size + 1)], set(tiles)
        for y in range(size):
            row, n = [0], 0
            for x in range(size):
                n += (x, y) in tiles
                row.append(self.s[-1][x + 1] + n)
            self.s.append(row)

    def __call__(self, x, y, w, h):
        s = self.s
        return s[y + h][x + w] - s[y][x + w] - s[y + h][x] + s[y][x]


def rings(grid, streets, taken):
    """Every place a block fits, with what it costs at least (its street and its water may still be far): [(Dn a lot, x, y, turned, inner)], cheapest first."""
    free = {k for k, c in grid.items() if c in places.OPEN and k not in taken}
    bad = Sums({(x, y) for x in range(ROOM) for y in range(ROOM)} - free - streets)
    dirty, trees = Sums(planner._within(grid, planner.INDUSTRY, planner.AWAY - 1)), Sums(k for k in free if grid[k] == "t")
    old, field, out = Sums(streets), Sums(k for k in free if grid[k] == "m"), []
    for inner, turned in itertools.product(LENGTHS, (False, True)):
        w, h = (6, inner + 2) if turned else (inner + 2, 6)
        lots = len(template(inner)["lots"])
        for y in range(1, ROOM - 1 - h):
            for x in range(1, ROOM - 1 - w):
                if not (bad(x, y, w, h) or old(x + 1, y + 1, w - 2, h - 2) or dirty(x + 1, y + 1, w - 2, h - 2)):
                    dn = search.WALK * (2 * (w + h) - 4 - old(x, y, w, h)) + 2 * trees(x, y, w, h) + FIELD * field(x, y, w, h)
                    out.append((dn / lots + PLOT, x, y, turned, inner))
    return sorted(out)


def ring(x, y, w, h):
    return [(x + i, y + j) for i in range(w) for j in range(h) if i in (0, w - 1) or j in (0, h - 1)]


def pipes(grid, taken):
    """The way for an aqueduct from the reservoirs there are: (Dn to each tile, the tile before). It goes over streets, and through trees that are cleared first."""
    ours = {k: 0 for k, c in grid.items() if c == "R"}
    free = {k for k, c in grid.items() if c in places.OPEN + "=a" and k not in taken}
    return search.cheapest(ours, {k: "." for k in grid}, free, 4 * 120)


def basins(grid, way, taken):
    """What a reservoir costs at each spot where it would have water, and the least one costs within reach of each tile."""
    shore, dry = planner._within(grid, "~", 1), Sums({(x, y) for x in range(ROOM) for y in range(ROOM)} - {k for k, c in grid.items() if c in places.OPEN and k not in taken})
    cost = {}
    for x, y in grid:
        if x < ROOM - 3 and y < ROOM - 3 and not dry(x, y, 3, 3):
            cells = places.square(x, y, 3)
            dn = 0 if cells & shore else min((way[z] for z in cells if z in way), default=1e9) * PIPE / search.WALK
            if dn < 1e9:
                cost[(x, y)] = BASIN + dn
    span, near = range(-RANGE - 2, RANGE + 1), {}
    for k in ((0, 1), (1, 0)):           # row by row, then column by column
        near = {(x, y): min((near if near else cost).get((x + i * k[1], y + i * k[0]), 1e9) for i in span) for x, y in grid}
    return cost, near


def basin(d, cost):
    """The cheapest spot for a reservoir that waters all the block's fountains and stands clear of it: (Dn, x, y) or None."""
    used = set(d["road"] + d["lots"] + d["fountains"]) | {z for c in d["services"].values() for z in c}
    (ax, ay), (bx, by) = d["fountains"][0], d["fountains"][-1]
    spots = ((cost[(x, y)], x, y) for x in range(max(ax, bx) - RANGE - 2, min(ax, bx) + RANGE + 1) for y in range(max(ay, by) - RANGE - 2, min(ay, by) + RANGE + 1) if (x, y) in cost)
    return next((s for s in sorted(spots) if not places.square(s[1], s[2], 3) & used), None)


def wells(d):
    """The same block with wells instead of fountains, as few as reach every lot."""
    lots, spots, r = set(d["lots"] + d["fountains"]), [], search.WATERS["well"]
    left = set(lots)
    while left:
        spots.append(max(sorted(lots - set(spots)), key=lambda z: len(places.square(z[0] - r, z[1] - r, 2 * r + 1) & left)))
        left -= places.square(spots[-1][0] - r, spots[-1][1] - r, 2 * r + 1)
    return dict(d, lots=sorted(lots - set(spots)), fountains=[], wells=spots)


def cheapest(city, grid, taken):
    """The block whose homes cost least: (its plan, its reservoir or None, the ways to it for a street and for pipes), or None."""
    roads = search.network(city)
    street = {k for k, c in roads.items() if c == "=" and grid.get(k) == "="}
    ground = {k for k, c in roads.items() if c in search.LAID + search.CROSSED} - taken
    far = search.spread([z for p in search.stores(city, "Granary") for z in search.beside(*p)], {k for k, c in roads.items() if c in "=#"})
    way, before = search.cheapest({k: AWAY * far.get(k, 3 * search.FAR) for k, c in roads.items() if k in street or c == "#"}, grid, ground, search.LONGEST)
    stairs = {k for k, c in roads.items() if c in search.CROSSED}
    piped, best = pipes(grid, taken), None
    cost, near = basins(grid, piped[0], taken)
    for least, x, y, turned, inner in rings(grid, street, taken):
        if best and least >= best[0]:
            break
        d = planner._place(template(inner), x, y, turned)
        gate, lots = min((way[z] for z in d["road"] if z in way), default=None), len(d["lots"])
        water = min(WELL * lots, max(near[f] for f in d["fountains"])) if any(grid[f] != "," for f in d["fountains"]) else 0
        if gate is None or best and least + (gate + water) / lots >= best[0]:
            continue
        pool = basin(d, cost) if water else (0,)
        if not pool or pool[0] > WELL * lots:
            d, pool = wells(d), (WELL * lots,)
        dn = least + (gate + pool[0]) / lots
        if best is None or dn < best[0]:
            d["turned"] = turned
            best = dn, d, pool if len(pool) > 1 else None
    return best and (best[1], best[2], way, before, piped[1], stairs)


def orders_for(grid, d, pool, way, before, piped, stairs=()):
    """All of a block as orders: trees, streets, water, the posts, homes, and the market and temple in their midst."""
    gate = min((z for z in d["road"] if z in way), key=way.get)
    d["connect"] = [z for z in search.path_to(gate, before) if grid[z] != "=" and z not in stairs]
    extra = [{"x": pool[1], "y": pool[2]}] if pool else []
    planner._posts_outside(grid, d, (), extra)
    body = set(d["road"] + d["lots"] + d["fountains"] + d["connect"] + d.get("wells", [])) | {z for c in d["services"].values() for z in c}
    water = [planner._build("fountain", f) for f in d["fountains"]] + [planner._build("well", w) for w in d.get("wells", ())]
    if pool:
        _, x, y = pool
        cells = places.square(x, y, 3)
        wet = cells & planner._within(grid, "~", 1)
        body |= cells
        if not wet:
            pipe = search.path_to(min((z for z in cells if z in piped), key=lambda z: (len(search.path_to(z, piped)), z)), piped)
            body |= set(pipe)
        water = [{"do": "build", "what": "reservoir", "x": x + 1, "y": y + 1} if wet else {"do": "aqueduct", "from": "reservoir", "to": "reservoir", "x": x, "y": y}] + water
    clear = [planner._drag("clear_land", r) for r in planner.rectangles({z for z in body if grid.get(z) == "t"})]
    road = [planner._drag("road", s) for side in planner._ring_sides(d["road"]) for s in planner._segments(side)] + \
        ([planner._drag("road", s) for s in planner._segments(d["connect"])] if d["connect"] else [])
    s = d["services"]
    return clear + road + water + [planner._build(n, s[n][0]) for n in ("prefecture", "engineers_post", "market")] + \
        [planner._build("temple_ceres", c[0]) for n, c in s.items() if n == "temple"] + [planner._drag("housing", r) for r in planner.rectangles(d["lots"])]


def tiles(o):
    """The tiles an order is about."""
    if "x1" in o:
        return {(x, y) for x in range(min(o["x1"], o["x2"]), max(o["x1"], o["x2"]) + 1) for y in range(min(o["y1"], o["y2"]), max(o["y1"], o["y2"]) + 1)}
    if o["do"] == "aqueduct":
        return places.square(o["x"], o["y"], 3)
    return places.square(o["x"] - 1, o["y"] - 1, 3) if o.get("what") == "reservoir" else {(o["x"], o["y"])}      # (the game's tool holds it by its middle)


def plan(city):
    """The block to build now: (its orders, its lots, Dn), or (None, why there is none, 0). Ground the game refuses is left out of the next try."""
    grid, taken, why = city.grid(), set(), "no open ground for a new part of the city"
    for _ in range(TRIES):
        found = cheapest(city, grid, taken)
        if not found:
            break
        orders = orders_for(grid, *found)
        said = replies.steps(city.order([{"do": "check", "plan": orders}]))
        bad = next(((o, r) for o, r in zip(orders, said) if replies.verdict(r) != replies.OK or "type" in o and "at (%d,%d)" % (o["x"], o["y"]) not in r), None)
        if said and not bad:             # (the end of a long answer is cut off)
            return orders, found[0]["lots"], sum(int(n) for r in said for n in re.findall(r" (\d+) Dn", r))
        if not said or any(replies.verdict(r) == replies.MONEY for r in said):
            return None, "not enough money for a new part of the city" if said else "the game gave no answer about the ground", 0
        why = "the game refused the ground: " + bad[1][2:].split("\n")[0]
        taken |= tiles(bad[0])
    return None, why, 0
