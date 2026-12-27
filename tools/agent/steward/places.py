"""Where things are built. place() is the only way in: it finds a spot, builds there and says what stands where, or why nothing does.
The searches below it are one for each kind of building (LAYERS-PLAN.md 1.2 is to make them one)."""
import collections, heapq, re
from ap import hands
FOODS = ("wheat", "vegetables", "fish", "meat", "fruit")
FARM = "wheat_farm"
MADE_OF = {"Pottery": ("clay_pit", "pottery_workshop"), "Oil": ("olives_farm", "oil_workshop"), "Wine": ("vines_farm", "wine_workshop"),
           "Furniture": ("timber_yard", "furniture_workshop")}
INDUSTRY = [w for pair in MADE_OF.values() for w in pair] + ["warehouse", "iron_mine", "weapons_workshop"]
OPEN = ".,mt"                            # clear land, meadow, trees
SIDES = ((1, 0), (-1, 0), (0, 1), (0, -1))
Built = collections.namedtuple("Built", "what x y cost")


def place(city, what, n=1, near=None):
    """Builds up to n of `what` (house lots for "housing"), a service by the house at `near`. Returns ([Built, ...], why no more)."""
    if what == "housing":
        done, why = lots(city, n), "no free ground beside a street"
    elif what == FARM:
        done, why = [], "no fertile plot left that a road can reach"
        for plot in farms(city, n, city.grid()):
            done += built(city, plot.orders)
    elif what == "granary":
        done, why = granaries(city, n), "the farms are near a granary, or there is no plot"
    elif what in INDUSTRY:
        done, why = [], "no plot for it"
        for _ in range(n):
            done += next(filter(None, (built(city, [{"do": "build", "what": what, "x": p[0], "y": p[1]}])
                                       for p in hands.plots(city.look, what, min_houses=5)[:4])), [])
    else:
        done, why = built(city, [{"do": "build", "type": what, "x": near[0], "y": near[1], "reach": True}]) if near else [], "no plot near the houses"
    return done, None if len(done) >= n else why


def built(city, orders):
    """Carries orders out; what was built, the whole cost (roads, clearing) on the first of it."""
    done = city.do(orders)
    out = [Built(*x) for x in done if x[0]]
    if out:
        out[0] = out[0]._replace(cost=out[0].cost + sum(x[3] for x in done if not x[0]))
    return out


# ---- house lots
def lots(city, n):
    """Lots beside the old houses, by the monthly rule for homes, but without its waiting for full houses and full employment."""
    def look(*a):
        if a[0] == "labour":
            return "0 unemployed (0%)"
        return re.sub(r"room for \d+ more", "room for 0 more", city.look(*a)) if a[0] == "population" else city.look(*a)
    tried = set(map(tuple, city.recall("lots") or []))
    found = hands.homes(look, city.grid, tried, n)
    if not found:
        return []
    tiles = hands.home_tiles(found[0])
    city.remember("lots", [list(x) for x in tried | set(tiles)])
    cost = sum(x[3] for x in city.do(found[0].orders))
    return [Built("housing", x, y, cost if i == 0 else 0) for i, (x, y) in enumerate(tiles)] if cost else []


# ---- farms: a fertile plot and the road to it
Plot = collections.namedtuple("Plot", "x y road orders")


def main_road(grid):
    """The largest connected piece of road."""
    road, seen, best = {k for k, c in grid.items() if c == "="}, set(), set()
    for k in road:
        if k not in seen:
            net = set(spread([k], road))
            seen |= net
            best = max(best, net, key=len)
    return best


def spread(starts, road):
    """How many road tiles it is from the starts to each tile of road."""
    dist = {z: 0 for z in starts if z in road}
    queue = collections.deque(dist)
    while queue:
        x, y = queue.popleft()
        for dx, dy in SIDES:
            z = (x + dx, y + dy)
            if z in road and z not in dist:
                dist[z] = dist[(x, y)] + 1
                queue.append(z)
    return dist


def beside(x, y, s):
    """The tiles along the four sides of a building."""
    return [(x + i, y - 1) for i in range(s)] + [(x + i, y + s) for i in range(s)] + [(x - 1, y + i) for i in range(s)] + [(x + s, y + i) for i in range(s)]


def square(x, y, s):
    return {(x + i, y + j) for i in range(s) for j in range(s)}


def farm_plots(grid):
    """Plots for a farm (3x3 clear, meadow within a tile), the cheapest road first: (x, y, tiles to clear, the road's path, new road tiles)."""
    free, net = {k for k, c in grid.items() if c in OPEN}, main_road(grid)
    fertile = {(x - i, y - j) for (x, y), c in grid.items() if c == "m" for i in range(-1, 4) for j in range(-1, 4)}
    dist, before, heap = {k: 0 for k in net}, {}, [(0, k) for k in net]
    heapq.heapify(heap)
    while heap:
        c, k = heapq.heappop(heap)
        if c > dist[k] or c > 400:
            continue
        for dx, dy in SIDES:
            z = (k[0] + dx, k[1] + dy)
            if z in free and z not in net:
                w = c + (6 if grid[z] == "t" else 4)
                if w < dist.get(z, 1e9):
                    dist[z], before[z] = w, k
                    heapq.heappush(heap, (w, z))
    found = []
    for x, y in free:
        gate = min((z for z in beside(x, y, 3) if z in dist), key=dist.get, default=None) if (x, y) in fertile else None
        if gate and square(x, y, 3) <= free:
            found.append((dist[gate] + sum(2 for z in square(x, y, 3) if grid[z] == "t"), x, y, gate))
    for _, x, y, gate in sorted(found, key=lambda f: f[0]):
        path = [gate]
        while path[-1] in before:
            path.append(before[path[-1]])
        if not square(x, y, 3) & set(path):
            new = [z for z in path if z not in net]
            yield x, y, {z for z in square(x, y, 3) | set(new) if grid[z] == "t"}, path[::-1], new


def drags(clear, path):
    """Orders that clear the trees, in runs along x, and lay the road, a drag for each straight piece."""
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
    start = path[0] if path else None
    for i in range(1, len(path)):
        a, b, c = path[i - 1], path[i], path[i + 1] if i + 1 < len(path) else None
        if c is None or (c[0] - b[0], c[1] - b[1]) != (b[0] - a[0], b[1] - a[1]):
            out.append({"do": "drag", "what": "road", "x1": start[0], "y1": start[1], "x2": b[0], "y2": b[1]})
            start = b
    return out


def farms(city, n, grid, most=40):
    """Up to n plots; the game itself says for each, on a copy of the city, that it takes the farm there."""
    grid, bad, out, before = dict(grid), set(), [], []
    plots = farm_plots(grid)
    for _ in range(60):
        found = next((p for p in plots if p[:2] not in bad), None) if len(out) < n else None
        if not found:
            break
        x, y, clear, path, new = found
        bad.add((x, y))
        if len(new) > most:
            continue
        orders = drags(clear, path if new else []) + [{"do": "build", "what": FARM, "x": x, "y": y}]
        text = city.order([{"do": "check", "plan": before + orders}])
        steps = [ln for ln in text.splitlines() if re.match(r"\d+\. ", ln)][len(before):]
        stuck = [ln for ln in steps if ln.split(". ", 1)[1].startswith("clear_land") and "nothing" in ln]     # trees on a cliff edge can't be cleared
        if stuck:
            for ln in stuck:
                x1, y1, x2, _ = map(int, re.search(r"from \((\d+),(\d+)\) to \((\d+),(\d+)\)", ln).groups())
                grid.update({(i, y1): "b" for i in range(x1, x2 + 1)})
            bad.discard((x, y))          # another road may do
            plots = farm_plots(grid)
        elif len(steps) == len(orders) and not any("nothing" in ln for ln in steps) and \
                any("%s at (%d,%d)" % (FARM, x, y) in ln and "not built" not in ln and "refused" not in ln for ln in steps):
            out.append(Plot(x, y, len(new), orders))
            before += orders
            grid.update({z: "." for z in clear})
            grid.update({z: "=" for z in path} if new else {})
            grid.update({z: "f" for z in square(x, y, 3)})
            plots = farm_plots(grid)
    return out


# ---- granaries
def granaries(city, n):
    """Granaries where they shorten the farms' carts most; the old ones then fetch the food from them, eight loads at a time."""
    road = {k for k, c in city.grid().items() if c == "="}
    old = [tuple(map(int, q)) for q in re.findall(r"Granary \d+ at \((\d+),(\d+)\)", city.look("stores"))]
    dist, now, foods = spread([z for q in old for z in beside(*q, 3)], road), {}, set()
    for food in ("wheat", "vegetables", "fruit"):
        for x, y in re.findall(r"workshop at \((\d+),(\d+)\): workers \d+/\d+.*?production \d+%", city.look("chain", food)):
            way = [dist[z] for z in beside(int(x), int(y), 3) if z in dist]
            if way:
                now[(int(x), int(y))] = min(way)
                foods.add(food)
    spots = list(dict.fromkeys((int(a), int(b)) for f in now for a, b in
                               re.findall(r"- \((\d+),(\d+)\): fits now, road beside it", city.look("sites", "granary", *f))))
    answers = city.tried([{"do": "build", "what": "granary", "x": x, "y": y} for x, y in spots])
    ways = {q: spread(beside(*q, 3), road) for q, ln in zip(spots, answers) if "not built" not in ln and "refused" not in ln}
    way = lambda q, f: min([ways[q][z] for z in beside(*f, 3) if z in ways[q]], default=999)
    new = []
    for _ in range(n):
        saved, q = max(((sum(max(0, now[f] - way(q, f)) for f in now), q) for q in ways
                        if all(max(abs(q[0] - o[0]), abs(q[1] - o[1])) >= 3 for o in new)), default=(0, None))
        if saved < 60:
            break
        new.append(q)
        now = {f: min(now[f], way(q, f)) for f in now}
    if not new:
        return []
    return built(city, [{"do": "build", "what": "granary", "x": x, "y": y} for x, y in new] +
                 [{"do": "storage", "x": x, "y": y, "good": f, "set": "get"} for x, y in old for f in sorted(foods)])


# ---- surroundings
BEAUTY = {"medium_statue": (2, 60, (10, 8, 6, 4)), "large_statue": (3, 150, (14, 14, 12, 12, 10)), "formal_gardens": (1, 12, (3, 2, 1)),
          "plaza": (1, 15, (4, 2))}      # size, Dn, points at 1, 2, ... tiles
NEED = [-10, -5, 0, 4, 8, 12, 16, 20, 25, 32, 40, 48, 53, 58, 63, 68, 74, 80, 90, 1000]   # what a house of each level needs to rise (properties.c)


def beauty(city, n, houses, grid):
    """The n statues, gardens and plazas that bring most people nearest to the beauty their house needs to rise: [(what, x, y)]."""
    wait = []                            # x, y, people, points still missing, points missing at first
    for h in houses:
        here = re.search(r"Desirability here (-?\d+)", h.text)
        # a small house can't pass level 9 without swallowing its neighbours; from level 12 (villas) half as many people live in it
        if here and "desirab" in h.text.split("\n")[0].lower() and 0 <= h.level and (h.level <= 8 or h.size > 1 and h.level <= 10):
            lacks = NEED[h.level] - int(here[1])
            if 0 < lacks <= 25:
                wait.append([h.x, h.y, h.people, lacks, lacks])
    near = lambda r: {(h[0] + i, h[1] + j) for h in wait for i in range(-r, r + 1) for j in range(-r, r + 1)}
    by_road, around = near(2), near(7)
    free = {k for k, c in grid.items() if c in OPEN}
    road = [k for k, c in grid.items() if c == "=" and k in by_road]
    paved = {}
    for i in range(0, len(road), 12):    # in twelves, so that an order without an answer can't shift the rest
        paved.update(zip(road[i:i + 12], city.tried([{"do": "drag", "what": "plaza", "x1": x, "y1": y, "x2": x, "y2": y} for x, y in road[i:i + 12]])))
    spots = [(w, x, y) for w, (s, _, _) in BEAUTY.items() if w != "plaza" for x, y in free if (x, y) in around and square(x, y, s) <= free]
    spots += [("plaza", x, y) for x, y in {k for k, ln in paved.items() if "done for" in ln}]

    def gain(what, x, y, h):
        s, _, points = BEAUTY[what]
        d = max(x - h[0], h[0] - (x + s - 1), y - h[1], h[1] - (y + s - 1))
        return points[d - 1] if 1 <= d <= len(points) else 0
    reach = {c: [(h, p) for h in wait for p in [gain(*c, h)] if p] for c in spots}
    out = []
    for _ in range(n):
        best = None
        for c, r in reach.items():
            v = sum(h[2] * min(p, h[3]) / h[4] for h, p in r if h[3] > 0)
            if v > 8 and (best is None or v / (BEAUTY[c[0]][1] + 25) > best[0]):
                best = (v / (BEAUTY[c[0]][1] + 25), c)
        if not best:
            break
        c = best[1]
        out.append(c)
        for h, p in reach[c]:
            h[3] -= p
        used = square(c[1], c[2], BEAUTY[c[0]][0])
        for k in [k for k in reach if (k[0] == "plaza") == (c[0] == "plaza") and used & square(k[1], k[2], BEAUTY[k[0]][0])]:
            del reach[k]
    return out


def beautify(city, chosen, grid):
    orders = []
    for what, x, y in chosen:
        s = BEAUTY[what][0]
        if what != "plaza" and any(grid.get(z) == "t" for z in square(x, y, s)):
            orders.append({"do": "drag", "what": "clear_land", "x1": x, "y1": y, "x2": x + s - 1, "y2": y + s - 1})
        orders.append({"do": "build", "what": what, "x": x, "y": y} if s > 1 else {"do": "drag", "what": what, "x1": x, "y1": y, "x2": x, "y2": y})
    city.do(orders)
