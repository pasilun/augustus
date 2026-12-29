"""One game in its own folder. The folder holds only data and output; any number of games can run side by side."""
import json, os, re, shutil, signal, subprocess, sys, time
HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.dirname(HERE))
from ap import care, loop
WRITTEN = (".ini", ".inf", ".jsonl")     # the game writes these beside its data, so each game gets its own


def game_files():
    """Where the Caesar III files are, by the rule of env.sh."""
    return subprocess.run([". '%s'; echo \"$C3_DATA\"" % os.path.join(os.path.dirname(HERE), "env.sh")], shell=True,
                          capture_output=True, text=True).stdout.strip()


def fill_data(source, data, save):
    """A game folder that costs nothing: links to the files, copies of those the game writes, and the one save."""
    os.makedirs(data)
    for name in os.listdir(source):
        there, here = os.path.join(source, name), os.path.join(data, name)
        if name.lower().endswith(".svx") or name in ("saves", "tmp"):
            continue
        shutil.copy(there, here) if name.lower().endswith(WRITTEN) else os.symlink(there, here)
    shutil.copyfile(save, os.path.join(data, "start.svx"))


class City:
    def __init__(self, folder):
        self.dir = os.path.abspath(folder)
        self.env = dict(os.environ, FORK_AGENT_DIR=self.dir)

    def path(self, name):
        return os.path.join(self.dir, name)

    # ---- the process
    def start(self, save, delay=0, years=10, off=loop.RESTING):
        """A fresh game from a copy of `save`, `delay` months in, waiting for the first step(). off: the monthly rules that rest: growing is asked for."""
        os.makedirs(self.dir)
        fill_data(game_files(), self.path("data"), save)
        with open(self.path("GO"), "w") as f:
            f.write("0")
        env = dict(os.environ, FORK_DUTY="look", C3_DATA=self.path("data"), C3_RUNS=self.dir)
        with open(self.path("play.log"), "w") as log:
            p = subprocess.Popen([sys.executable, os.path.join(HERE, "play.py"), "--save", "start.svx", "--dir", self.dir, "--years", str(years),
                                  "--delay", str(delay), "--no-districts", "--off", ",".join(off)], env=env, stdout=log, stderr=log, stdin=subprocess.DEVNULL,
                                 start_new_session=True)
        with open(self.path("play.pid"), "w") as f:
            f.write(str(p.pid))
        self.wait_for(0)

    def stop(self):
        """Ends the autopilot and the game of this folder, and no others."""
        for name in ("play.pid", "game.pid"):
            try:
                with open(self.path(name)) as f:
                    pid = int(f.read())
                if not os.path.isdir("/proc"):      # a Mac; both programs have the folder in their command line
                    if self.dir in subprocess.run(["ps", "-ww", "-o", "command=", "-p", str(pid)], capture_output=True, text=True).stdout:
                        os.kill(pid, signal.SIGKILL)
                    continue
                with open("/proc/%d/cmdline" % pid) as f:
                    ours = self.dir in f.read()
                if ours or os.path.realpath("/proc/%d/cwd" % pid) == os.path.realpath(self.dir):
                    os.kill(pid, signal.SIGKILL)
            except (OSError, ValueError):
                pass

    def wait_for(self, month, seconds=200):
        end = time.time() + seconds
        while time.time() < end:
            try:
                with open(self.path("PAUSED")) as f:
                    if f.read() == str(month):
                        return
            except OSError:
                pass
            time.sleep(0.02)
        raise RuntimeError("the game did not come back in month %d: %s" % (month, self.dir))

    def step(self, month):
        """Lets the city run until `month` months of play have passed."""
        with open(self.path("GO.t"), "w") as f:
            f.write(str(month))
        os.rename(self.path("GO.t"), self.path("GO"))
        self.wait_for(month)

    # ---- the city
    def look(self, *a):
        return loop.c3_call(self.env, "look", *map(str, a))

    def grid(self, overlay=None):
        return loop.scan_map(self.env, 0, 162, 40, overlay)

    def order(self, orders):
        with open(self.path("orders.jsonl"), "a") as f:
            f.write(json.dumps({"orders": orders}) + "\n")
        return loop.c3_call(self.env, "act", json.dumps({"orders": orders}))

    def do(self, orders):
        """Carries orders out, twelve at a time; returns what was done as (building or None, x, y, Dn)."""
        done = []
        for i in range(0, len(orders), 12):
            for line in self.order(orders[i:i + 12]).splitlines():
                cost = re.search(r"for (\d+) Dn", line)
                if cost and "not built" not in line and "planned" not in line:
                    at = re.search(r"built (\w+) at \((\d+),(\d+)\)", line)
                    done.append((at[1], int(at[2]), int(at[3]), int(cost[1])) if at else (None, 0, 0, int(cost[1])))
        return done

    def tried(self, orders):
        """The game's answer to each order, carried out on a copy of the city."""
        out = []
        for i in range(0, len(orders), 12):
            out += [ln for ln in self.order([{"do": "check", "plan": orders[i:i + 12]}]).splitlines() if re.match(r"\d+\. |- (?!check)", ln)]
        return out

    def plan(self, orders):
        """The game's answer to each step of one plan, carried out in order on a copy of the city."""
        return [ln for ln in self.order([{"do": "check", "plan": orders}]).splitlines() if re.match(r"\d+\. ", ln)]

    def failed(self, what):
        return care.failed(self.dir, what)

    def snapshot(self, name):
        loop.c3_call(self.env, "snapshot", name)
        return self.path("snap-%s.svx" % name)

    def history(self):
        with open(self.path("history.jsonl")) as f:
            return [json.loads(ln) for ln in f]

    # ---- what the steward remembers from year to year
    def memory(self):
        if not os.path.exists(self.path("steward.json")):
            return {}
        with open(self.path("steward.json")) as f:
            return json.load(f)

    def recall(self, key):
        return self.memory().get(key)

    def remember(self, key, value):
        with open(self.path("steward.json.t"), "w") as f:
            json.dump(dict(self.memory(), **{key: value}), f)
        os.rename(self.path("steward.json.t"), self.path("steward.json"))
