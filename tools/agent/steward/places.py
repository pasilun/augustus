"""Where things are built. place() is the only way in: it finds a spot, builds there and says what stands where, or why nothing does.
House lots and gardens have ways of their own; everything else goes through one search (ap/search.py)."""
import collections, re
from ap import hands, search
from ap.search import SIDES, beside, spread, square
FARM = "wheat_farm"
MADE_OF = {good: pair for good, pair in search.MADE_OF.items() if good != "Weapons"}       # what the routes buy
OPEN = ".,mt"                            # clear land, meadow, trees
Built = collections.namedtuple("Built", "what x y cost")


def place(city, what, n=1, near=None, reserve=0, alone=False):
    """Builds up to n of `what` (house lots for "housing"), a service by the house at `near`; `reserve` Dn stay in the treasury. Returns ([Built, ...], why no more)."""
    if what == "housing":
        done = lots(city, n)
        return done, None if len(done) >= n else "no free ground beside a street"
    done, why = [], None
    while len(done) < n and not why:
        orders, at = search.find(city, what, near, reserve, alone)
        new = built(city, orders) if orders else []
        done += new
        why = at if not orders else None if new else "the game refused it after all"
    return done, why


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


# ---- surroundings
BEAUTY = {"medium_statue": (2, 60, (10, 8, 6, 4)), "large_statue": (3, 150, (14, 14, 12, 12, 10)), "formal_gardens": (1, 12, (3, 2, 1)),
          "plaza": (1, 15, (4, 2))}      # size, Dn, points at 1, 2, ... tiles
NEED = [-10, -5, 0, 4, 8, 12, 16, 20, 25, 32, 40, 48, 53, 58, 63, 68, 74, 80, 90, 1000]   # what a house of each level needs to rise (properties.c)


def beauty(city, n, houses, grid, level=0, money=1e9):
    """The n statues, gardens and plazas that bring most people nearest to the beauty their house needs to rise, or to pass `level`, for `money` Dn: [(what, x, y)]."""
    wait = []                            # x, y, people, points still missing, points missing at first
    for h in houses:
        here = re.search(r"Desirability here (-?\d+)", h.text)
        # a small house can't pass level 9 without swallowing its neighbours; from level 12 (villas) half as many people live in it
        if here and "desirab" in h.text.split("\n")[0].lower() and 0 <= h.level and (h.level <= 8 or h.size > 1 and h.level <= 10):
            lacks = NEED[max(h.level, level)] - int(here[1])
            lacks = min(lacks, 25) if level else lacks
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
        money -= BEAUTY[c[0]][1]
        if money < 0:
            break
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
