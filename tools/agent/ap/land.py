"""ap/land.py: what the map offers, from the scanned text map (loop.scan_map, letters of the `look map` legend). Pure functions.
Free tiles are . (clear), , (clear, in a reservoir's range) and m (meadow); trees are clearable at a cost and counted beside an
area, not as free. An area is a set of free tiles joined side by side."""
FREE = ".,m"
HOUSES = "hHg"
ROAD = "="
NEAR = 2            # "near": within this many tiles (diagonals count as one)


def to_rows(grid):
    """{(x, y): letter} -> {"x0", "y0", "rows"}, for text fixtures."""
    if not grid:
        return {"x0": 0, "y0": 0, "rows": []}
    xs, ys = [k[0] for k in grid], [k[1] for k in grid]
    x0, y0 = min(xs), min(ys)
    return {"x0": x0, "y0": y0, "rows": ["".join(grid.get((x, y), " ") for x in range(x0, max(xs) + 1)) for y in range(y0, max(ys) + 1)]}


def from_rows(d):
    return {(d["x0"] + dx, d["y0"] + dy): ch for dy, row in enumerate(d["rows"]) for dx, ch in enumerate(row) if ch != " "}


def _around(p, r):
    for dx in range(-r, r + 1):
        for dy in range(-r, r + 1):
            yield p[0] + dx, p[1] + dy


def areas(grid):
    """Connected free tiles (4 sides), as a list of tile lists, largest first."""
    seen, out = set(), []
    for start, ch in grid.items():
        if ch not in FREE or start in seen:
            continue
        seen.add(start)
        todo, tiles = [start], []
        while todo:
            x, y = todo.pop()
            tiles.append((x, y))
            for q in ((x + 1, y), (x - 1, y), (x, y + 1), (x, y - 1)):
                if q not in seen and grid.get(q, "?") in FREE:
                    seen.add(q)
                    todo.append(q)
        out.append(tiles)
    return sorted(out, key=lambda t: (-len(t), min(t)))


def _flat(grid):
    """The map as one list row after row, with a NEAR wide empty rim so that a neighbour is a plain index step: (letters, width,
    index of each tile in the grid's order)."""
    xs, ys = [k[0] for k in grid], [k[1] for k in grid]
    x0, y0 = min(xs, default=0) - NEAR, min(ys, default=0) - NEAR
    w = max(xs, default=0) - x0 + NEAR + 1
    at = [(y - y0) * w + x - x0 for x, y in grid]
    cells = [None] * (w * (max(ys, default=0) - y0 + NEAR + 1))
    for i, ch in zip(at, grid.values()):
        cells[i] = ch
    return cells, w, at


def _distances(cells, w, start):
    """Steps (diagonals count as one) from every tile to the nearest of the `start` tiles; -1 where there is none."""
    dist = [-1] * len(cells)
    for i in start:
        dist[i] = 0
    steps, front, d = (-w - 1, -w, -w + 1, -1, 1, w - 1, w, w + 1), start, 0
    while front:
        d += 1
        nxt = []
        for i in front:
            for s in steps:
                j = i + s
                if dist[j] < 0 and cells[j] is not None:
                    dist[j] = d
                    nxt.append(j)
        front = nxt
    return dist


def survey(grid, min_tiles=4):
    """{"free", "reservoir", "meadow", "near_road", "trees", "areas": [...], "housing": best area or None}. Totals count every
    free tile; `areas` lists those of at least `min_tiles` tiles, each with its box (x1, y1, x2, y2), tile counts, the distance
    to the nearest house (None without houses) and the rock, trees, water and ruins within 2 tiles."""
    cells, w, at = _flat(grid)
    to_house = _distances(cells, w, [i for i in at if cells[i] in HOUSES])
    to_road = _distances(cells, w, [i for i in at if cells[i] in ROAD])
    index = dict(zip(grid, at))
    near_road = lambda i: 0 <= to_road[i] <= NEAR
    free = [(i, ch) for i, ch in zip(at, grid.values()) if ch in FREE]
    out = {"free": len(free), "reservoir": sum(ch == "," for _, ch in free), "meadow": sum(ch == "m" for _, ch in free),
           "near_road": sum(near_road(i) for i, _ in free), "trees": sum(ch == "t" for ch in grid.values()), "areas": []}
    steps = [dy * w + dx for dy in range(-NEAR, NEAR + 1) for dx in range(-NEAR, NEAR + 1)]
    for tiles in areas(grid):
        if len(tiles) < min_tiles:
            continue
        own = [index[p] for p in tiles]
        close = {i + s for i in own for s in steps}
        near = [cells[i] for i in close]
        xs, ys = [p[0] for p in tiles], [p[1] for p in tiles]
        d = [to_house[i] for i in own if to_house[i] >= 0]
        a = {"box": (min(xs), min(ys), max(xs), max(ys)), "tiles": len(tiles), "reservoir": sum(cells[i] == "," for i in own),
             "meadow": sum(cells[i] == "m" for i in own), "near_road": sum(map(near_road, own)), "house_distance": min(d) if d else None}
        for name, ch in (("rock", "^"), ("trees", "t"), ("water", "~"), ("ruins", "x")):
            a[name] = near.count(ch)
        out["areas"].append(a)
    out["housing"] = best_housing(out["areas"])
    return out


def best_housing(found):
    """The area with the most room for houses: tiles near a road that are not meadow (meadow is for farms), then tiles in
    reservoir range, then size. None when no area has any such room."""
    def room(a):
        return max(0, a["near_road"] - a["meadow"]), a["reservoir"], a["tiles"] - a["meadow"]
    good = [a for a in found if room(a)[0] > 0]
    return max(good, key=room) if good else None


def summary(s):
    """The ledger's land row: the totals and the best housing area."""
    if s is None:
        return None
    return {k: s[k] for k in ("free", "reservoir", "meadow", "near_road", "trees", "housing")}
