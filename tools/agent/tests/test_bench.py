#!/usr/bin/env python3
"""Which saves bench.py plays."""
import os, sys
sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
import bench

assert bench.pick("full", "") == (bench.BENCH["full"], False, "full")
assert "Lugdunum" not in bench.BENCH["full"] and len(bench.BENCH["full"]) == 4 and "Mediolanum" not in bench.BENCH["full"]
assert bench.pick("full", "Tarsus, Mediolanum") == (["Tarsus", "Mediolanum"], True, "full-Tarsus+Mediolanum")
assert bench.pick("full", "Lugdunum")[1]
assert not bench.pick("quick", "Valentia,Tarsus")[1]
try:
    bench.pick("full", "Tarsus,Rome")
    raise AssertionError("an unknown name did not stop the bench")
except SystemExit as e:
    assert "Rome" in str(e) and "Syracusae" in str(e)

month = lambda people, level, treasury, unemp: {"people": people, "level": level, "treasury": treasury, "unemployment": unemp}
h = [month(1000, 5, 500, 8)] + [month(9999, 9, -400, 0)] + [month(2000, 6, 100, 4), month(2200, 6, 100, 6)] * 6
ledger = [{"m": m, "net": n} for m, n in ((0, 7777), (3, 7777), (12, -100), (24, 200), (36, None), (48, 300), (60, 400))]
s = bench.score(h, ledger)
assert s == {"people0": 1000, "people": 2100, "quality0": 5.0, "quality": 12.6, "books": 900, "unemp0": 8, "unemp": 5.0, "low": -400}, s
two = bench.total({"a": s, "b": dict(s, people0=3000, unemp0=4, low=50)})
assert (two["quality"], two["books"], two["unemp0"], two["low"]) == (25.2, 1800, 5.0, -400), two
assert "total" in bench.board({"a": s})

city = lambda q, low=0, books=0, lows=None: dict(s, quality=q, low=low, books=books, lows=lows or [low] * 3)
was = {"a": city(50), "b": city(50)}
v = lambda after, before=was: bench.verdict(before, after, noise=1, books_noise=100, city_noise={"a": 2, "b": 0.5})
assert v({"a": city(53), "b": city(50)}) == "BETTER"
assert v({"a": city(50.5), "b": city(50)}) == "SAME"
assert v({"a": city(55), "b": city(49)}) == "WORSE"                                  # one city down more than its noise
assert v({"a": city(48.5), "b": city(55)}) == "BETTER"                               # within its own noise
assert v({"a": city(53, books=-101), "b": city(50)}) == "WORSE"                      # the books
assert v({"a": city(53, -900), "b": city(50)}) == "WORSE"                            # new debt
assert v({"a": city(53, -900, lows=[-900, 0, 0]), "b": city(50)}) == "BETTER"        # in one run of three only
assert v({"a": city(45), "b": city(50)}) == "WORSE"
assert v({"a": city(55, -900)}, {"a": city(50, -900)}) == "BETTER"                   # the debt is not new

e = lambda item, v: {"item": item, "verdict": v}
assert bench.two_in_a_row([e("10.2", "SAME"), e("10.3", "WORSE")])
assert not bench.two_in_a_row([e("10.2", "SAME"), e("10.3", "BETTER")])
assert not bench.two_in_a_row([e("10.2", "SAME"), e("10.2", "WORSE")])             # one item run twice
assert bench.two_in_a_row([e("10.2", "SAME"), e("10.1", None), e("10.3", "SAME")])  # a baseline run is no item
assert not bench.two_in_a_row([e("10.4", "SAME"), e("11.1", "SAME")])              # a new step starts afresh
# one queue, longest city first, each run a month later
g = bench.queue(["Tarsus", "Mediolanum"], range(0, 2))
assert g == [("Mediolanum", "Mediolanum", 0), ("Mediolanum+1", "Mediolanum", 1), ("Tarsus", "Tarsus", 0), ("Tarsus+1", "Tarsus", 1)], g
# the average over runs keeps every run's lowest treasury
row = lambda q, low: {"people0": 10, "people": 10, "quality0": 1.0, "quality": q, "books": 3, "unemp0": 0, "unemp": 5, "low": low}
a = bench.average([row(10, -500), row(14, 20), row(12, 5)])
assert a["quality"] == 12 and a["low"] == -500 and a["lows"] == [-500, 20, 5], a
# a round is stored by what decides its result, and never for a changed working copy
r = lambda **k: bench.round_file(**dict(dict(commit="abc", built=1.0, flags="", years=10, games=[("a", "a", 0)]), **k))
assert r() == r() and len({r(), r(commit="abd"), r(built=2.0), r(flags="--x"), r(years=3), r(games=[("a", "a", 3)])}) == 6
assert r(commit="abc+changes") is None
print("OK")
