"""Looks after the unhappiest houses. One house in a bad mood is enough for the game to send a thief, however happy the city is. What such a house
waits for is brought to it, if a building can bring it; a small poor house that stays unhappy all the same is pulled down, a few a month."""
import collections, re
from steward import facts
from . import hands, search
THIEVES, LOW = 45, 48       # under this mood the game sends thieves; he looks after a house a little before that
MONTHS = 3                  # a house just built, or just served, gets these months to cheer up
A_MONTH, FEW = .02, .1      # of the city's people: the most he moves out in a month; if more than FEW are unhappy it is the city's trouble, not the houses'
POOR, SMALL = 3, 20         # level, people: a house over both is not pulled down
KEEPS = 500                 # Dn a building leaves in the treasury
RICH = 400                  # Dn: what a thief can take; with less in the treasury no house falls for his sake


def unhappy(city):
    """The houses with people whose mood is LOW, the most people first: [(mood, house)]."""
    out = []
    for h in facts.houses(city, {k: "h" for k, c in city.grid("crime").items() if c in "56789"}):
        mood = re.search(r"Happiness (\d+)", h.text)
        if h.people and mood and int(mood[1]) < LOW:
            out.append((int(mood[1]), h))
    return sorted(out, key=lambda r: -r[1].people)


def brings(text):
    """The buildings that bring what the house waits for, the cheapest first."""
    need = re.sub(r"^.*?people \([^)]*\)\. ", "", text.split("\n")[0]).lower()
    if hands.WATER_NONE in need:
        return ["well", "fountain"]
    return next((b[:1] for word, b in hands.NEEDS if word in need), [])


def serve(city, act, house, free, asked):
    """Builds what the house lacks: (the building or "", its workers). What stands in reach and works already, or lacks goods or hands, is not built again."""
    for what in brings(house.text):
        if what in asked:           # one of a kind a month: it may serve this house too
            return what, 0
        if hands.WORKERS.get(what, 0) > free or not re.search(r"^WHY .*?\): BUILD\b", city.look("why", what, house.x, house.y), re.M):
            continue
        orders, _ = search.find(city, what, (house.x, house.y), KEEPS)
        if orders and "built " + what in act(orders):
            asked.add(what)
            return what, hands.WORKERS.get(what, 0)
    return "", 0


def monthly(city, act, state):
    """One round: [(x, y, people, mood, "served: <building>" | "pulled down" | "not cleared")]."""
    low, out, asked = unhappy(city), [], set()
    stands = {k for k, c in city.grid().items() if c in "hHg"}
    first = "since" not in state
    state["month"] = now = state.get("month", -1) + 1
    state["since"] = since = {k: state.get("since", {}).get(k, -MONTHS if first else now) for k in stands}
    state["served"] = served = {k: v for k, v in state.get("served", {}).items() if k in stands}
    if not low:
        return out
    housing, labour = city.look("housing"), city.look("labour")
    total, average = (float(re.search(p, housing)[1]) for p in (r"houses, (\d+) people", r"average house level ([\d.]+)"))
    free = hands.spare_workers(labour, int((re.search(r"(\d+) unemployed", labour) or [0, 0])[1]))
    rich = int(re.search(r"treasury (-?\d+)", city.look("finance"))[1]) >= RICH
    left = total * A_MONTH if rich and sum(h.people for _, h in low) <= total * FEW else 0
    for mood, h in low:
        at = (h.x, h.y)
        if at not in served:
            what, used = serve(city, act, h, free, asked)
            if what:
                free, served[at] = free - used, now
                out.append((h.x, h.y, h.people, mood, "served: " + what))
                continue
        if now - max(served.get(at, -MONTHS), since.get(at, now)) < MONTHS or mood >= THIEVES or h.people > left:
            continue
        if h.level <= average and (h.level <= POOR or h.people <= SMALL):
            reply = act([{"do": "drag", "what": "clear_land", "x1": h.x, "y1": h.y, "x2": h.x + h.size - 1, "y2": h.y + h.size - 1}])
            down = "done for" in reply
            left -= h.people if down else 0
            out.append((h.x, h.y, h.people, mood, "pulled down" if down else "not cleared"))
    return out
