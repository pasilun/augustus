#!/usr/bin/env python3
"""Which saves bench.py plays."""
import os, sys
sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
import bench

assert bench.pick("full", "") == (bench.BENCH["full"], False, "full")
assert "Lugdunum" not in bench.BENCH["full"] and len(bench.BENCH["full"]) == 5
assert bench.pick("full", "Tarsus, Mediolanum") == (["Tarsus", "Mediolanum"], True, "full-Tarsus+Mediolanum")
assert bench.pick("full", "Lugdunum")[1]
assert not bench.pick("quick", "Valentia,Tarsus")[1]
try:
    bench.pick("full", "Tarsus,Rome")
    raise AssertionError("an unknown name did not stop the bench")
except SystemExit as e:
    assert "Rome" in str(e) and "Syracusae" in str(e)
print("OK")
