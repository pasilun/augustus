#!/usr/bin/env python3
"""predict.py DIR [--starts 15-19] [--by-year]: the rule book's prediction test (PLAN.md 11.6r b).
DIR holds games NAME+START/city.jsonl, written by the game with FORK_CITY_LOG=1 (src/fork/city_log.c). From a month's state t it steps
RULES.md's formulas month by month to t+12: people, workers available, employed, treasury, housing level (mean weighted by people).
  A  knows only the state at t (its books included); buildings stay as they are
  B  is also given, month by month, the buildings other than homes, the house plots and the money spent on building
Beside them two simple guesses: "same" (nothing changes) and "trend" (last year's change goes on).
A quantity is understood in a city if the error is at least 25% below the better simple guess; the mark is 4 cities of 5."""
import argparse, glob, json, os, sys

# Fitted on starts 15-19, only for what RULES.md marks [streets] or [chance]. By city, as the streets are the city's own.
# VACANT: share of the places that stands empty while people want in, as newcomers are still walking [streets].
# TURNOVER: share of the people in homes from small insula up put out and replaced each month, as homes fall and rise [streets].
# LACK: levels the homes stand below what their surroundings allow, for needs no walker or seller met [streets].
FITTED = {"Tarsus": (0.036, 0.020, 1.77), "Valentia": (0.014, 0.006, 0.63), "Lugdunum": (0.038, 0.018, 1.56),
          "Syracusae": (0.008, 0.008, 1.63), "Mediolanum0912": (0.018, 0.010, 2.06)}
CLOSES = 0.2       # share of the way to that usual level a city goes in a year, one number for all [streets]
CITIES = ["Tarsus", "Valentia", "Lugdunum", "Syracusae", "Mediolanum0912"]
QUANTITIES = ["people", "available", "employed", "treasury", "level"]

PEOPLE = [5, 7, 9, 11, 13, 15, 17, 19, 19, 20, 84, 84, 40, 42, 90, 100, 106, 112, 190, 200]           # section 9
TAX = [1, 1, 1, 1, 3, 3, 3, 3, 4, 4, 4, 6, 13, 15, 16, 16, 18, 18, 22, 24]                             # section 5, x 1.5, cut
BIRTHS = [0, 3, 16, 9, 2, 0, 0, 0, 0, 0]                                                                # section 3
DEATHS = [[20, 10, 5, 10, 20, 30, 50, 85, 100, 100], [15, 8, 4, 8, 16, 25, 45, 70, 90, 100], [10, 6, 2, 6, 12, 20, 30, 55, 80, 90],
          [5, 4, 0, 4, 8, 15, 25, 40, 65, 80], [3, 2, 0, 2, 6, 12, 20, 30, 50, 70], [2, 0, 0, 0, 4, 8, 15, 25, 40, 60],
          [1, 0, 0, 0, 2, 6, 12, 20, 30, 50], [0, 0, 0, 0, 0, 4, 8, 15, 20, 40], [0, 0, 0, 0, 0, 2, 6, 10, 15, 30],
          [0, 0, 0, 0, 0, 0, 4, 5, 10, 20], [0, 0, 0, 0, 0, 0, 0, 2, 5, 10]]
LEVY = {"small_temple": 4, "large_temple": 8, "oracle": 4, "nymphaeum": 4, "fort": 8, "lighthouse": 8, "caravanserai": 8, "tower": 2,
        "small_mausoleum": 2, "large_mausoleum": 2, "colosseum": 36, "grand_temple": 44, "pantheon": 48, "hippodrome": 72}
# Ages of 64 newcomers, one of each draw (0-63): over 50 becomes 30 younger, half of those under 10 become 20 older
NEWCOMER = [0.0] * 100
for n in range(64):
    if n > 50:
        NEWCOMER[n - 30] += 1 / 64
    elif n < 10:
        NEWCOMER[n] += 0.5 / 64
        NEWCOMER[n + 20] += 0.5 / 64
    else:
        NEWCOMER[n] += 1 / 64


def level(r):
    return sum(i * n for i, n in enumerate(r["at_level"])) / max(1, sum(r["at_level"]))


def now(r):
    return {"people": r["people"], "available": r["available"], "employed": r["employed"], "treasury": r["treasury"], "level": level(r)}


def join(ages, n):
    for i in range(100):
        ages[i] += n * NEWCOMER[i]


def leave(ages, n):
    """Leavers are drawn by age, 0-63 evenly, not by head: an age with few people loses as many as one with many."""
    for _ in range(20):
        open_ages = [i for i in range(64) if ages[i] > 0.01]
        if n < 0.01 or not open_ages:
            return
        each = n / len(open_ages)
        for i in open_ages:
            out = min(each, ages[i])
            ages[i] -= out
            n -= out


def birthday(ages, health, room):
    """Once a year: everybody a year older, deaths, then births into the room there is."""
    ages[1:] = ages[:99]
    ages[0] = 0.0
    for d in range(10):
        for i in range(10 * d, 10 * d + 10):
            ages[i] *= 1 - DEATHS[min(10, int(health / 10))][d] / 100
    born = sum(BIRTHS[d] / 100 * sum(ages[10 * d:10 * d + 10]) for d in range(10))
    ages[0] += min(born, max(0.0, room))


def levies(r):
    return sum(v[0] * next((a for k, a in LEVY.items() if name.startswith(k)), 0) / 2 for name, v in r["buildings"].items())


def workers_needed(r, base):
    """The staff of all buildings. The log's own sum at t leaves out those without a road or closed, so only the difference is added."""
    full = lambda x: sum(v[0] * v[2] for v in x["buildings"].values())
    return base["needed"] + full(r) - full(base)


def inflow(mood):
    return 192 if mood > 70 else 144 if mood > 60 else 96 if mood >= 50 else 0 if mood > 40 else -16 if mood > 30 else -48 if mood > 20 else -96


def tribute(people, profit, treasury):
    if treasury <= 0:
        return 0
    if profit <= 0:
        return 200 if people > 2000 else 100 if people > 1000 else 0
    least = 500 if people > 5000 else 400 if people > 3000 else 300 if people > 2000 else 225 if people > 1000 else 150 if people > 500 else 50
    return max(least, int(profit * 0.25))


def profit(b):
    return b["taxes"] + b["exports"] + b["donated"] + b["misc"] - sum(b[k] for k in ("imports", "wages", "construction", "interest", "salary", "levies", "sundries"))


def predict(h, t, city, given=False):
    """The state 12 months after h[t]. With `given` (B), h[t+1..t+12] is read for buildings, plots and building costs only."""
    r, (vacant, turnover, lack) = h[t], FITTED[city]
    ages, money = [float(a) for a in r["ages"]], float(r["treasury"])
    places, homes = float(sum(r["target_capacity"])), r["target_capacity"]
    share = [c / max(1.0, places) for c in homes]                                # people fill the places, level by level
    plebs = sum(share[:12])
    taxed = r["taxed_weight"] / max(1, r["weight"])                             # what collectors reach, at t [streets]
    month_of_books = 12 + r["month"]
    run = {k: (r["last_year"][k] + r["year_so_far"][k]) / month_of_books for k in ("exports", "imports", "donated", "misc", "sundries", "levies")}
    run["levies"] = r["last_year"]["levies"] / 12
    gain = float(profit(r["year_so_far"]))
    high, books = sum(share[8:]), {}
    available, needed = float(r["available"]), float(r["needed"])
    weight = sum(s * m for s, m in zip(share, TAX))
    for k in range(1, 13):
        b = h[t + k] if given else r
        people = sum(ages)
        month = (r["month"] + k) % 12
        employed = min(available, needed)
        tax = weight * people * taxed / 2 * r["tax"] / 100
        wages = r["wages"] * employed / 120
        interest = max(0.0, -money) * 0.1 / 12
        salary = r["salary"] if money > -5000 else 0
        built = max(0, b["last_year"]["construction"] - h[t + k - 1]["year_so_far"]["construction"] if month == 0 else
                    b["year_so_far"]["construction"] - h[t + k - 1]["year_so_far"]["construction"]) if given else 0
        net = tax + run["exports"] + run["donated"] + run["misc"] - run["imports"] - run["sundries"] - run["levies"] - \
            (levies(b) - levies(r)) - wages - interest - salary - built
        for name, v in (("taxes", tax), ("exports", run["exports"]), ("imports", run["imports"]), ("wages", wages), ("levies", run["levies"] +
                        levies(b) - levies(r)), ("sundries", run["sundries"]), ("construction", built), ("interest", interest), ("salary", salary)):
            books[name] = books.get(name, 0) + v
        money += net
        gain += net
        room_total = places * (b["lots"] / max(1, r["lots"]))
        if month == 0:
            books["tribute"] = tribute(people, gain, money)
            money -= books["tribute"]
            gain = 0.0
            birthday(ages, r["health"], room_total - sum(ages))
        out = turnover * high * people
        leave(ages, out)
        room = room_total * (1 - vacant) - sum(ages)
        flow = inflow(r["mood"])
        if room < 0:
            leave(ages, -room)
        elif flow > 0:
            join(ages, min(flow, room))
        elif flow < 0:
            leave(ages, -flow)
        needed = workers_needed(b, r)
        available = 0.6 * sum(ages[20:50]) * plebs
    allowed = sum(i * n for i, n in enumerate(r["by_ground"])) / max(1, sum(r["by_ground"]))
    here = sum(i * s for i, s in enumerate(share))
    return {"people": sum(ages), "available": available, "employed": min(available, needed), "treasury": money,
            "level": here + CLOSES * (allowed - lack - here), "books": books}


def read(d):
    with open(os.path.join(d, "city.jsonl")) as f:
        return {r["m"]: r for r in map(json.loads, f)}


def games(top, starts):
    for c in CITIES:
        for s in starts:
            d = os.path.join(top, "%s+%d" % (c, s))
            if os.path.exists(os.path.join(d, "city.jsonl")):
                yield c, s, read(d)


def errors(top, starts):
    """{(city, quantity): {guess: [absolute errors]}}, from t a year after the takeover (the trend needs a year) and every 12 months on."""
    out = {}
    for c, s, h in games(top, starts):
        for t in range(s + 13, max(h) - 11, 12):
            real, was, old = now(h[t + 12]), now(h[t]), now(h[t - 12])
            guess = {"A": predict(h, t, c), "B": predict(h, t, c, True), "same": was, "trend": {q: 2 * was[q] - old[q] for q in was}}
            for q in QUANTITIES:
                for g, v in guess.items():
                    out.setdefault((c, q), {}).setdefault(g, []).append(abs(v[q] - real[q]))
    return out


def table(err):
    mean = lambda x: sum(x) / len(x)
    print("%-10s %-15s %9s %9s %9s %9s  %s" % ("quantity", "city", "A", "B", "same", "trend", "A and B against the better simple guess"))
    for q in QUANTITIES:
        good = {"A": 0, "B": 0}
        for c in CITIES:
            if (c, q) not in err:
                continue
            e = {g: mean(v) for g, v in err[c, q].items()}
            best = min(e["same"], e["trend"])
            for g in good:
                good[g] += e[g] <= 0.75 * best
            f = "%9.2f" if q == "level" else "%9.0f"
            print("%-10s %-15s %s  %+.0f%% %+.0f%%" % (q, c, " ".join(f % e[g] for g in ("A", "B", "same", "trend")),
                                                     100 * e["A"] / best - 100, 100 * e["B"] / best - 100))
        print("%-10s understood: A in %d cities, B in %d%s" % (q, good["A"], good["B"], ", mark met" if max(good.values()) >= 4 else ""))


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("dir")
    ap.add_argument("--starts", default="15-19")
    a = ap.parse_args()
    lo, hi = (a.starts.split("-") + [a.starts])[:2]
    table(errors(a.dir, range(int(lo), int(hi) + 1)))


if __name__ == "__main__":
    main()
