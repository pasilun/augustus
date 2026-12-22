"""ap/planner.py: a housing district laid out as one plan in stages, from the scanned map. Pure functions; the loop checks
each stage with the game's dry run before building it.

What houses ask for by level (c3_model.txt ALL HOUSES and building/properties.h model_house): tents need nothing, shacks
water (a well is enough), from the casae and every insula a fountain, a temple's god, then school, barber, bathhouse,
doctor, more foods and goods, and desirability throughout. So a district brings road, fountain water, lots, a market with
a granary beside it, a temple, a prefecture and an engineers' post, then statues around it; the rest follows from what the houses then ask for
(hands.services). Insulae hold about 21 people a tile, villas 10-12.

Layout: a road ring 6 rows high, 4 rows of lots inside (every lot within 2 tiles of a road), fountains (range 4) on the
first inside row, market and temple in the middle, prefecture and engineers' post in the corners of the last row."""
from collections import deque

FREE = ".,"                  # meadow is left for farms; trees and ruins would need clearing
ROADS = "=#"                 # roads and highways
PASS = ".,=#m"                # a connecting road may cross these
INDUSTRY = "If"
AWAY = 3                     # no lot closer than this to industry or a farm
FOUNTAIN_RANGE = 4
RESERVOIR_RANGE = 10
# inside width: (fountain columns, market/temple column)
SIZES = ((14, (4, 11), 7), (9, (5,), 2), (6, (2,), 3))


def _cheb(a, b):
    return max(abs(a[0] - b[0]), abs(a[1] - b[1]))


def _within(grid, letters, r):
    """Every tile within r steps (diagonals count as one) of a tile with one of `letters`, the map's edges included."""
    return {(x + dx, y + dy) for (x, y), ch in grid.items() if ch in letters for dx in range(-r, r + 1) for dy in range(-r, r + 1)}


def _square(x, y, n):
    return [(x + i, y + j) for j in range(n) for i in range(n)]


def template(inner):
    """The district in its own coordinates (u across, v down)."""
    width, fcols, mcol = next((w + 2, f, m) for w, f, m in SIZES if w == inner)
    road = [(u, v) for v in range(6) for u in range(width) if v in (0, 5) or u in (0, width - 1)]
    services = {"market": _square(mcol, 1, 2), "temple": _square(mcol, 3, 2),
                "prefecture": [(1, 4)], "engineers_post": [(width - 2, 4)]}
    fountains = [(u, 1) for u in fcols]
    taken = set(fountains) | {p for cells in services.values() for p in cells}
    lots = [(u, v) for v in range(1, 5) for u in range(1, width - 1) if (u, v) not in taken]
    return {"width": width, "height": 6, "road": road, "lots": lots, "fountains": fountains, "services": services,
            "granary": _square(width, 1, 3)}


def _flood(grid, start, over):
    """Steps (4 sides) from the start tiles across tiles whose letter is in `over`, with the tile to step back to."""
    dist, back = {p: 0 for p in start}, {}
    todo = deque(start)
    while todo:
        p = todo.popleft()
        for q in ((p[0] + 1, p[1]), (p[0] - 1, p[1]), (p[0], p[1] + 1), (p[0], p[1] - 1)):
            if q not in dist and grid.get(q, " ") in over:
                dist[q] = dist[p] + 1
                back[q] = p
                todo.append(q)
    return dist, back


def city_roads(grid):
    """The largest joined-up road network: a stray piece of road is not the city's."""
    seen, best = set(), set()
    for p, ch in grid.items():
        if ch in ROADS and p not in seen:
            part = set(_flood(grid, [p], ROADS)[0])
            seen |= part
            if len(part) > len(best):
                best = part
    return best


def _connect(grid, road, inside, to_road):
    """The shortest new road from the ring to the existing road, [] if they already touch, None if there is none that stays
    out of the district."""
    dist, nxt = to_road
    start = min((p for p in road if p in dist), key=lambda p: (dist[p], p), default=None)
    if start is None:
        return None
    path, p = [], start
    while dist[p] > 0:
        p = nxt[p]
        if dist[p] > 0:
            if p in inside:
                return None
            path.append(p)
    return path


def _place(tpl, x0, y0, turned):
    at = (lambda p: (x0 + p[1], y0 + p[0])) if turned else (lambda p: (x0 + p[0], y0 + p[1]))
    return {"road": [at(p) for p in tpl["road"]], "lots": [at(p) for p in tpl["lots"]],
            "fountains": [at(p) for p in tpl["fountains"]],
            "services": {n: [at(p) for p in c] for n, c in tpl["services"].items()}, "granary": [at(p) for p in tpl["granary"]]}


def _fits(grid, d, need_range, dirty):
    """`dirty`: the tiles too close to industry for a lot."""
    for p in d["road"]:
        if grid.get(p, " ") not in FREE and grid.get(p, " ") not in ROADS:
            return False
    for p in d["lots"]:
        if grid.get(p, " ") not in FREE:
            return False
    for cells in d["services"].values():
        if any(grid.get(p, " ") not in FREE for p in cells):
            return False
    if any(grid.get(p, " ") not in (("," if need_range else FREE)) for p in d["fountains"]):
        return False
    return dirty.isdisjoint(d["lots"])


def _need(tpl, turned, need_range):
    """What a placement needs under each of its tiles, as (dx, dy, letters allowed): _fits' tile tests, without building the placement."""
    d = _place(tpl, 0, 0, turned)
    cells = [(p, FREE + ROADS) for p in d["road"]] + [(p, FREE) for p in d["lots"]]
    cells += [(p, FREE) for c in d["services"].values() for p in c] + [(p, "," if need_range else FREE) for p in d["fountains"]]
    return [(p[0], p[1], ok) for p, ok in cells]


def _find(grid, inner, area, need_range, max_connect, taken, ok=None):
    """The best placement of one size: the shortest connecting road, then nearest to houses."""
    houses = [p for p, ch in grid.items() if ch in "hHg"]
    cx = sum(p[0] for p in houses) // len(houses) if houses else None
    cy = sum(p[1] for p in houses) // len(houses) if houses else None
    to_road = _flood(grid, sorted(city_roads(grid)), PASS)
    if area:
        x1, y1, x2, y2 = area["box"]
        origins = [(x, y) for y in range(y1 - 5, y2 + 1) for x in range(x1 - 5, x2 + 1)]
    else:
        origins = sorted(grid, key=lambda p: (p[1], p[0]))
    tpl, best = template(inner), None
    dirty = _within(grid, INDUSTRY, AWAY - 1)
    for turned in (False, True):
        need = _need(tpl, turned, need_range)
        for x0, y0 in origins:
            if grid.get((x0, y0), " ") not in FREE + ROADS:
                continue
            for dx, dy, fits in need:
                if grid.get((x0 + dx, y0 + dy), " ") not in fits:
                    break
            else:
                fits = None
            if fits is not None:
                continue
            d = _place(tpl, x0, y0, turned)
            if not _fits(grid, d, need_range, dirty) or (taken and any(p in taken for p in d["lots"] + d["road"])):
                continue
            far = _cheb(d["lots"][len(d["lots"]) // 2], (cx, cy)) if houses else 0
            if best and best[0][0] == 0 and far >= best[0][1]:
                continue                  # cannot beat a district already on a road and nearer
            path = _connect(grid, d["road"], set(d["lots"]) | {p for c in d["services"].values() for p in c}, to_road)
            if path is None or len(path) > max_connect:
                continue
            key = (len(path), far)
            if not best or key < best[0]:
                d.update(inner=inner, turned=turned, origin=(x0, y0), connect=path)
                if ok and not ok(d):
                    continue
                best = (key, d)
    return best[1] if best else None


def _segments(cells):
    """Straight drags that cover a path or a ring side: (x1, y1, x2, y2)."""
    out, run = [], []
    for p in cells:
        if len(run) >= 2 and (p[0] - run[-1][0], p[1] - run[-1][1]) != (run[-1][0] - run[-2][0], run[-1][1] - run[-2][1]):
            out.append(run)
            run = [run[-1]]
        if run and abs(p[0] - run[-1][0]) + abs(p[1] - run[-1][1]) != 1:
            out.append(run)
            run = []
        run.append(p)
    if run:
        out.append(run)
    return [(r[0][0], r[0][1], r[-1][0], r[-1][1]) for r in out]


def rectangles(cells):
    """Cover exactly these tiles with rectangles (runs in a row, joined downwards when they match)."""
    cells, out, open_ = set(cells), [], {}
    for y in sorted({p[1] for p in cells}):
        xs = sorted(p[0] for p in cells if p[1] == y)
        runs = []
        for x in xs:
            if runs and x == runs[-1][1] + 1:
                runs[-1][1] = x
            else:
                runs.append([x, x])
        now = {}
        for a, b in runs:
            r = open_.pop((a, b), None)
            if r and r[3] == y - 1:
                r[3] = y
            else:
                if r:
                    out.append(tuple(r))
                r = [a, y, b, y]
            now[(a, b)] = r
        out += [tuple(r) for r in open_.values()]
        open_ = now
    return out + [tuple(r) for r in open_.values()]


def _drag(what, seg):
    return {"do": "drag", "what": what, "x1": seg[0], "y1": seg[1], "x2": seg[2], "y2": seg[3]}


def _build(kind, cell):
    return {"do": "build", "type": kind, "x": cell[0], "y": cell[1]}


CLEAR = ".,m"                # what an aqueduct runs over freely; roads it only crosses


def clear_land(grid, corner):
    """The clear land joined to the 3x3 at `corner`. When the game finds no way there, it finds none to the rest of this
    piece either (an aqueduct reaching another spot of it could go on over the clear land): a rule of thumb, since a narrow
    neck can stop an aqueduct."""
    return set(_flood(grid, [c for c in _square(corner[0], corner[1], 3) if grid.get(c, " ") in CLEAR], CLEAR)[0])


def _reservoir_spots(grid, cut=()):
    """Where a reservoir would fill: free 3x3 corners beside open water, or with a way over clear land for an aqueduct from a
    reservoir the city already has, outside `cut` (land the game found no way to). {corner: beside water}."""
    ours = [p for p, ch in grid.items() if ch == "R"]
    piped = _flood(grid, ours, PASS + "a")[0] if ours else {}
    spots, shore = {}, _within(grid, "~", 1)
    for p, ch in grid.items():
        cells = _square(p[0], p[1], 3)
        if ch in FREE and all(grid.get(c, " ") in FREE for c in cells):
            wet = not shore.isdisjoint(cells)
            if wet or p not in cut and any(piped.get(c, 0) > 0 for c in cells):
                spots[p] = wet
    return spots


def _reservoir(spots, d):
    """Orders for a reservoir whose range covers every fountain, outside the district: beside water if such a spot is in
    reach, else joined by aqueduct. None when no spot is in reach."""
    used = set(d["road"] + d["connect"] + d["lots"] + d["granary"]) | {p for c in d["services"].values() for p in c}
    fx, fy = d["fountains"][0]
    best = None
    for x in range(fx - RESERVOIR_RANGE - 2, fx + RESERVOIR_RANGE + 1):
        for y in range(fy - RESERVOIR_RANGE - 2, fy + RESERVOIR_RANGE + 1):
            if (x, y) not in spots:
                continue
            cells = _square(x, y, 3)
            reach = max(min(_cheb(f, c) for c in cells) for f in d["fountains"])
            if reach > RESERVOIR_RANGE or any(c in used for c in cells):
                continue
            key = (not spots[(x, y)], reach, (x, y))
            if best is None or key < best:
                best = key
    if best is None:
        return None
    dry, _, p = best
    if not dry:
        return [_build("reservoir", p)]
    return [{"do": "aqueduct", "from": "reservoir", "to": "reservoir", "x": p[0], "y": p[1]}]      # builds it and pipes it


# c3_model.txt: a medium statue (2x2, no workers) is +10, 2 less a tile, over 4 tiles. Tents here sit at -8 to -23
STATUE = {1: 10, 2: 8, 3: 6, 4: 4}
WANT = 16             # added desirability each lot is to get from statues (a judgement)
LOTS_A_STATUE = 5     # at most one statue to this many lots


def statues(grid, lots, used=()):
    """Corners for medium statues around `lots`, on free land off `used`, each the one that adds most to what the lots
    still lack; until none lacks, none adds, or there is one for every LOTS_A_STATUE lots."""
    used = set(used) | set(lots)
    lack = {p: WANT for p in lots}
    near = {(x + i, y + j) for x, y in lots for i in range(-5, 5) for j in range(-5, 5)}
    spots = {}
    for c in sorted(near):
        cells = _square(c[0], c[1], 2)
        if all(grid.get(q, " ") in FREE and q not in used for q in cells):
            spots[c] = cells
    out = []
    while spots and len(out) < len(lots) // LOTS_A_STATUE:
        def gain(c):
            return sum(min(lack[p], STATUE.get(min(_cheb(p, q) for q in spots[c]), 0)) for p in lots)
        best = max(sorted(spots), key=gain)
        if not gain(best):
            break
        cells = spots[best]
        for p in lots:
            lack[p] = max(0, lack[p] - STATUE.get(min(_cheb(p, q) for q in cells), 0))
        out.append(best)
        spots = {c: v for c, v in spots.items() if not set(v) & set(cells)}
    return out


def _posts_outside(grid, d, taken, pipes=()):
    """The prefecture and engineers' post lower desirability: across the ring road from their corner when a tile there is
    free, which leaves the corner for a house. Never on the plan's new reservoir (`pipes`)."""
    used = set(d["road"] + d["connect"] + d["granary"]) | set(taken or ())
    for o in pipes:
        used |= set(_square(o["x"], o["y"], 3))
    for name, side in (("prefecture", -1), ("engineers_post", 1)):
        x, y = corner = d["services"][name][0]
        out = [(x + 2, y), (x, y + 2 * side)] if d["turned"] else [(x, y + 2), (x + 2 * side, y)]
        cell = next((c for c in out if grid.get(c, " ") in FREE and c not in used), None)
        if cell:
            d["services"][name] = [cell]
            d["lots"] = d["lots"] + [corner]
            used.add(cell)


def district(grid, area=None, kind="insula", god="ceres", max_connect=25, taken=None, pipes_ok=True, cut=()):
    """A district plan in `area` (a land.survey area; None: anywhere), or None when nothing fits. `taken` is a set of tiles
    already planned. The largest size that can be watered wins: fountains on land already in a reservoir's range, else a
    reservoir first (beside water, or joined by aqueduct); wells only when no size can have a fountain."""
    spots = _reservoir_spots(grid, cut) if pipes_ok else {}       # pipes_ok False: only land already in a reservoir's range

    def watered(d):
        return all(grid.get(p) == "," for p in d["fountains"]) or _reservoir(spots, d) is not None

    water, pipes, d = "fountain", [], None
    for inner, _, _ in SIZES:
        d = _find(grid, inner, area, True, max_connect, taken) or (_find(grid, inner, area, False, max_connect, taken, watered) if spots else None)
        if d:
            break
    if d is None:                       # no size can have a fountain: wells
        for inner, _, _ in SIZES:
            d = _find(grid, inner, area, False, max_connect, taken)
            if d:
                break
        if d is None:
            return None
        water = "well"
    elif not all(grid.get(p) == "," for p in d["fountains"]):
        pipes = _reservoir(spots, d)
    _posts_outside(grid, d, taken, pipes)
    ring = [s for side in _ring_sides(d["road"]) for s in _segments(side)]
    road = ring + _segments(d["connect"])
    granary = d["granary"] if all(grid.get(p, " ") in FREE for p in d["granary"]) else None
    market = [_build("market", d["services"]["market"][0])]
    if granary:
        market.append(_build("granary", granary[0]))
    stages = [
        {"name": "road and water", "orders": [_drag("road", s) for s in road] + [_build(water, f) for f in d["fountains"]] + pipes},
        # the posts go up with the houses: tents with no prefecture burn within months
        {"name": "houses", "orders": [_build(n, d["services"][n][0]) for n in ("prefecture", "engineers_post")]
                                     + [_drag("housing", r) for r in rectangles(d["lots"])]},
        {"name": "market and temple", "orders": market + [_build("temple_%s" % god, d["services"]["temple"][0])]}
    ]
    used = set(d["road"] + d["connect"] + d["fountains"] + (granary or [])) | {p for c in d["services"].values() for p in c}
    used |= set(taken or ())
    for o in pipes:
        used |= set(_square(o["x"], o["y"], 3))
    art = statues(grid, d["lots"], used)
    if art:                    # last, so that neither water nor safety waits for them
        stages.append({"name": "statues", "orders": [_build("medium_statue", c) for c in art]})
    xs, ys = [p[0] for p in d["road"]], [p[1] for p in d["road"]]
    return {"id": "d%d-%d" % d["origin"], "kind": kind, "box": (min(xs), min(ys), max(xs), max(ys)), "water": water,
            "lots": d["lots"], "fountains": d["fountains"], "road": d["road"], "connect": d["connect"],
            "services": d["services"], "granary": granary, "stages": stages}


def _ring_sides(road):
    """The ring's four sides as ordered tile lists."""
    xs, ys = [p[0] for p in road], [p[1] for p in road]
    x1, x2, y1, y2 = min(xs), max(xs), min(ys), max(ys)
    return [[(x, y1) for x in range(x1, x2 + 1)], [(x, y2) for x in range(x1, x2 + 1)],
            [(x1, y) for y in range(y1, y2 + 1)], [(x2, y) for y in range(y1, y2 + 1)]]
