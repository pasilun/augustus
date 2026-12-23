#!/usr/bin/env python3
"""The bridge between autopilot and game under load: six games at once from one save, each with its own run directory,
20,000 read-only calls each through loop.c3_call, every answer compared in full with what one game alone answered.
A small share of the calls pauses first (0-5 ms, a few over 2 s), so both sides' short and long naps are crossed.
    tools/agent/stress.py [calls] [games]      from the repo, with the game data as for bench.py
Ends every game it started, by its own process id. Exit 1 on any wrong answer or a game left over."""
import os, random, shutil, subprocess, sys, tempfile, threading, time

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import bench
from ap import loop

CALLS = [("look", "map", str(x), str(y), str(x + w), str(y + w)) for x in (40, 60, 80) for y in (40, 70) for w in (3, 9)]
CALLS += [("look", "sites", "market"), ("ping",), ("menu",)]


def start(top, name, data):
    d = os.path.join(top, name)
    subprocess.run([os.path.join(HERE, "start.sh"), bench.SAVES["Valentia"], d], check=True, stdout=subprocess.DEVNULL)
    return {"FORK_AGENT_DIR": d, "C3_DATA": data}


def end(top):
    """Ask each game to quit, then end what is still there; returns how many had to be killed."""
    left = 0
    for name in os.listdir(top):
        try:
            pid = int(open(os.path.join(top, name, "game.pid")).read())
            if not alive(pid):
                continue
            with open(os.path.join(top, name, "request.json"), "w") as f:
                f.write('{"tool": "quit", "arg": ""}')
            for _ in range(100):
                time.sleep(0.05)
                if not alive(pid):
                    break
            else:
                left += 1
                os.kill(pid, 9)
        except (OSError, ValueError):
            pass
    return left


def alive(pid):
    try:
        with open("/proc/%d/stat" % pid) as f:
            return f.read().rsplit(")", 1)[1].split()[0] != "Z"
    except FileNotFoundError:
        return False


def hammer(env, n, want, seed, out):
    rng, bad, longest, pauses = random.Random(seed), [], 0.0, 0
    for i in range(n):
        r = rng.random()
        if r < 0.02:
            pauses += 1
            time.sleep(rng.uniform(2.1, 2.3) if r < 0.0002 else rng.uniform(0, 0.005))
        call = CALLS[rng.randrange(len(CALLS))]
        t = time.monotonic()
        got = loop.c3_call(env, *call)
        longest = max(longest, time.monotonic() - t)
        if got != want[call]:
            bad.append((i, call, got[:80]))
            if len(bad) > 20:
                break
    out.append((i + 1, bad, longest, pauses))


def main():
    n, games = (int(a) for a in (sys.argv[1:] + ["20000", "6"][len(sys.argv) - 1:]))
    data = dict(l.split("=", 1) for l in bench.sh(". tools/agent/env.sh; env | grep '^C3_'").splitlines())
    os.environ.update(data)
    if not os.path.exists(os.path.join(data["C3_DATA"], bench.SAVES["Valentia"])):
        shutil.copy(os.path.join(bench.ROOT, "test", "fork-saves", bench.SAVES["Valentia"]), data["C3_DATA"])
    top, out, t0 = tempfile.mkdtemp(prefix="stress-"), [], time.time()
    try:
        alone = start(top, "alone", data["C3_DATA"])
        want = {c: loop.c3_call(alone, *c) for c in CALLS}
        wrong_alone = [c for c, a in want.items() if not a.strip() or a.startswith("ERROR")]
        if wrong_alone:
            sys.exit("the lone game gave no usable answer to %s" % wrong_alone)
        envs = [start(top, "g%d" % i, data["C3_DATA"]) for i in range(games)]
        threads = [threading.Thread(target=hammer, args=(e, n, want, i, out)) for i, e in enumerate(envs)]
        for t in threads:
            t.start()
        for t in threads:
            t.join()
    finally:
        killed = end(top)
    bad = [b for o in out for b in o[1]]
    print("calls %d, different answers %d, wrong/stale/empty/ERROR %d, longest call %.2f s, pauses %d, games left %d, %.0f s"
          % (sum(o[0] for o in out), len(set(want.values())), len(bad), max(o[2] for o in out), sum(o[3] for o in out), killed,
             time.time() - t0))
    for b in bad[:5]:
        print(b)
    shutil.rmtree(top)
    sys.exit(1 if bad or killed or len(out) < games else 0)


if __name__ == "__main__":
    main()
