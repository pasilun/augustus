"""Python reads this at its start when the folder is on PYTHONPATH, as governor_test.py land sets it: the monthly care runs in a process of
its own (steward/play.py) and must be blind for stairs too, in the game and in trial copies. Any other program is left alone."""
import os, sys
if any(a.endswith(os.path.join("steward", "play.py")) for a in sys.orig_argv):
    sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__)))))
    import governor_test
    governor_test.search.network = governor_test.blind
    print("the steward is blind for stairs", flush=True)
