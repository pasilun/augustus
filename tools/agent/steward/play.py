"""The usual autopilot game, but it waits before `advance` when the months allowed in GO are used up, so that orders can be given.
Takes autopilot.py's arguments. PAUSED holds the month of play it waits after."""
import os, sys, time
sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
import autopilot
from ap import loop


def allowed(folder):
    with open(os.path.join(folder, "GO")) as f:
        return int(f.read())


def main():
    a = autopilot.build_parser().parse_args()
    call, passed, paused = loop.c3_call, [0], os.path.join(a.dir, "PAUSED")

    def held(env, *x):
        if x[0] == "advance":
            passed[0] += 1
            month = passed[0] - a.delay          # the month of play about to pass, from 1
            if month >= 1 and allowed(a.dir) < month:
                with open(paused + ".t", "w") as f:
                    f.write(str(month - 1))
                os.rename(paused + ".t", paused)
                while allowed(a.dir) < month:
                    time.sleep(0.02)
                os.remove(paused)
        return call(env, *x)
    loop.c3_call = held
    loop.run(a)


if __name__ == "__main__":
    main()
