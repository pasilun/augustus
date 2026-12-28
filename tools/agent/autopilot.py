#!/usr/bin/env python3
"""autopilot.py: governs a city through the c3 tool server with NO model. The loop is ap/loop.py.
  autopilot.py --save "Syracusae 03-12-26 21-40.svx" --dir RUNDIR --years 20 [--directive FILE] [--reserve 1500] [--no-build] [--no-districts]
--policy FILE: settings that differ from today's way of governing (ap/policy.py lists them); --reserve overrides the policy's.
--duty: ask the game why a service is missing and what stands idle (FORK_DUTY=1 for the game). Off by default: it didn't help (FORK.md 11.6z q2).
--delay N lets N months pass before it starts governing (bench.py's runs).
Writes RUNDIR/autopilot.jsonl (one line per year), ledger.jsonl, decisions.jsonl, incidents.jsonl, DONE at the end."""
import argparse, os, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from ap import loop
def build_parser():
    ap = argparse.ArgumentParser()
    ap.add_argument("--save", required=True); ap.add_argument("--dir", required=True)
    ap.add_argument("--years", type=int, default=20); ap.add_argument("--reserve", type=int, default=None)
    ap.add_argument("--duty", action="store_true"); ap.add_argument("--no-build", action="store_true"); ap.add_argument("--no-districts", action="store_true"); ap.add_argument("--delay", type=int, default=0); ap.add_argument("--ent", action="store_true", default=True); ap.add_argument("--culture", action="store_true", default=True); ap.add_argument("--upkeep", action="store_true", default=True); ap.add_argument("--imports", action="store_true"); ap.add_argument("--population", action="store_true", default=True); ap.add_argument("--no-forum", action="store_true", default=True); ap.add_argument("--forum", dest="no_forum", action="store_false"); ap.add_argument("--old-tax", action="store_true", default=True); ap.add_argument("--tax-gate", dest="old_tax", action="store_false"); ap.add_argument("--festivals", action="store_true", default=True); ap.add_argument("--directive", default=None); ap.add_argument("--policy", default=None); ap.add_argument("--drill", default=None); ap.add_argument("--off", default="decline,unhappy", help="monthly rules switched off, by name with commas between (ap/loop.py)"); ap.add_argument("--diag", action="store_true"); ap.add_argument("--per-quarter", type=int, default=1); ap.add_argument("--finance", action="store_true", default=True)
    return ap
def main():
    loop.run(build_parser().parse_args())
if __name__ == "__main__":
    main()
