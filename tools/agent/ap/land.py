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


def _distances(grid, letters):
    """Steps (diagonals count as one) from every tile to the nearest tile with one of `letters`; {} when there is none."""
    front = [p for p, ch in grid.items() if ch in letters]
    dist = {p: 0 for p in front}
    d = 0
    while front:
        d += 1
        nxt = []
        for p in front:
            for q in _around(p, 1):
                if q in grid and q not in dist:
                    dist[q] = d
                    nxt.append(q)
        front = nxt
    return dist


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


def survey(grid, min_tiles=4):
    """{"free", "reservoir", "meadow", "near_road", "trees", "areas": [...], "housing": best area or None}. Totals count every
    free tile; `areas` lists those of at least `min_tiles` tiles, each with its box (x1, y1, x2, y2), tile counts, the distance
    to the nearest house (None without houses) and the rock, trees, water and ruins within 2 tiles."""
    to_house = _distances(grid, HOUSES)
    to_road = _distances(grid, ROAD)
    near_road = lambda p: to_road.get(p, NEAR + 1) <= NEAR
    free = [p for p, ch in grid.items() if ch in FREE]
    out = {"free": len(free), "reservoir": sum(grid[p] == "," for p in free), "meadow": sum(grid[p] == "m" for p in free),
           "near_road": sum(map(near_road, free)), "trees": sum(ch == "t" for ch in grid.values()), "areas": []}
    for tiles in areas(grid):
        if len(tiles) < min_tiles:
            continue
        close = {q for p in tiles for q in _around(p, NEAR)}
        xs, ys = [p[0] for p in tiles], [p[1] for p in tiles]
        d = [to_house[p] for p in tiles if p in to_house]
        a = {"box": (min(xs), min(ys), max(xs), max(ys)), "tiles": len(tiles), "reservoir": sum(grid[p] == "," for p in tiles),
             "meadow": sum(grid[p] == "m" for p in tiles), "near_road": sum(map(near_road, tiles)), "house_distance": min(d) if d else None}
        for name, ch in (("rock", "^"), ("trees", "t"), ("water", "~"), ("ruins", "x")):
            a[name] = sum(grid.get(q) == ch for q in close)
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
