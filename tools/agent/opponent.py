#!/usr/bin/env python3
"""opponent.py: the opponent's city lives on beside the player's game, played by the autopilot (FORK.md "11.6z k2").
  opponent.py month <his-city.svx> <state dir>     plays exactly one month and writes the save back
  opponent.py follow <visit folder> <state dir>    plays his city up to the month in <visit folder>/clock, until the game is gone
      --mind claude|fake  he also decides for himself (opponent_mind.py, FORK.md "11.6z k3"); --mind-settings FILE: JSON with
                          the settings to change, e.g. {"small_limit": 4.0, "yearly_limit": 4.5}; {"governor": "new"}: the
                          steward works on a list of asks in his city (opponent_steward.py) instead of the old autopilot, and
                          the governor of governor.py decides (opponent_governor.py)
  opponent.py ledger <his-city.svx.ledger>         does every change of his treasury follow from the one before (11.6z k6)?
Prints one JSON line a month. The clock is one JSON line, written under another name and renamed:
  {"month": 7, "save": "his-city.svx", "pid": 1234}   month: the player's game months since the opponent came; save and pid are optional
The lock is <save>.lock, one JSON line {"pid": 1234, "name": "augustus"}, or empty when nobody holds it. It is only read and
changed under flock(), so two programs can't both take over a dead owner's lock.
The autopilot's loop (ap/loop.py) is not changed: it is stopped after one month, its memory kept in <state dir>/memory.pickle."""
import contextlib, fcntl, hashlib, json, os, pickle, shutil, signal, subprocess, sys, time, types, zlib
HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, HERE)
import autopilot, opponent_mind
from ap import loop

FOREVER = 100000            # years: the loop's own end is never reached
# what ap/loop.py's run() has before its first month and makes anew at every start; all the rest is its memory
NOT_MEMORY = {"a", "P", "f", "feasts", "env", "rat", "tg", "pm", "op", "log", "fixes", "led", "decl", "inc_log", "look",
              "DIRECTIVE", "dbad", "district_log", "execute", "m", "_", "off", "rule"}
WHOLE = ("steward.json", "failed.json")     # these are written anew, not added to: kept as they are, not by their length
TRIES = 5                   # how often a month is started again because the game changed the save


class MonthDone(BaseException):
    """The loop has finished the month it was asked for."""


class WentBack(Exception):
    """The player loaded a game: the month in hand is not to be written."""


class GameGone(Exception):
    """The background game ended or didn't answer."""


def is_alive(pid, name):
    """Is the process there, and still the program that wrote its number down (numbers are used again after a restart)?"""
    try:
        os.kill(pid, 0)
    except ProcessLookupError:
        return False
    except PermissionError:
        pass
    if not name:
        return True
    # -ww: a Mac gives the whole path and would cut it at 79 letters
    r = subprocess.run(["ps", "-ww", "-o", "comm=", "-p", str(pid)], capture_output=True, text=True)
    comm = os.path.basename(r.stdout.strip())
    return r.returncode == 0 and comm.lower().startswith(name.lower()[:15])


class Lock:
    """with Lock(save): the save is ours. Waits while a living process holds it (the game does during a visit)."""
    def __init__(self, save, wait=None):
        self.path, self.wait = save + ".lock", wait

    def change(self, want):
        with open(self.path, "a+") as f:
            fcntl.flock(f, fcntl.LOCK_EX)
            f.seek(0)
            try:
                o = json.loads(f.read() or "{}")
                owner, name = int(o.get("pid", 0)), str(o.get("name", ""))
            except (ValueError, AttributeError):
                owner, name = 0, ""
            if want and owner and owner != os.getpid() and is_alive(owner, name):
                return False
            if not want and owner != os.getpid():
                return False
            f.seek(0); f.truncate()
            if want:
                f.write(json.dumps({"pid": os.getpid(), "name": "python"}) + "\n")
            return True

    def __enter__(self):
        start = time.monotonic()
        while not self.change(True):
            if self.wait is not None and time.monotonic() - start > self.wait:
                raise TimeoutError("the save is locked: " + open(self.path).read().strip())
            time.sleep(0.05)
        return self

    def __exit__(self, *_):
        self.change(False)


def digest(path):
    with open(path, "rb") as f:
        return hashlib.sha256(f.read()).hexdigest()


def checksum(path):
    with open(path, "rb") as f:
        return zlib.crc32(f.read())


def treasury_of(save):
    """As the game wrote it beside his city, None if it hasn't yet."""
    try:
        with open(save + ".legions") as f:
            return json.load(f)["treasury"]
    except (OSError, ValueError, KeyError):
        return None


def add_up(path):
    """The ledger: each line has to begin where the one before ended, in money and in the file's checksum, and a copy put back
    has to be the one that was kept. Returns the summary; "wrong" lists the lines that don't."""
    with open(path) as f:
        rows = [json.loads(x) for x in f]
    sums, wrong, kept, last = {}, [], {}, None
    for i, r in enumerate(rows, 1):
        if last and (r["before"], r["from"]) != (last["after"], last["to"]):
            wrong.append("line %d: begins with %s, not %s" % (i, (r["before"], r["from"]), (last["after"], last["to"])))
        cause = r["cause"].split()
        if cause[0] == "copy" and cause[2] == "kept":
            kept[cause[1]] = (r["after"], r["to"])
        elif cause[0] == "copy" and kept.get(cause[1]) != (r["after"], r["to"]):
            wrong.append("line %d: copy %s is not what was kept" % (i, cause[1]))
        name = "copy " + cause[2] if cause[0] == "copy" else "played" if r["who"] == "program" else r["cause"]
        count, total = sums.get(name, (0, 0))
        sums[name] = (count + 1, total + r["after"] - r["before"])
        last = r
    start, end = (rows[0]["before"], rows[-1]["after"]) if rows else (0, 0)
    if start + sum(t for _, t in sums.values()) != end:
        wrong.append("start and all causes don't make the end")
    return {"lines": len(rows), "start": start, "end": end, "causes": {k: {"times": c, "dn": t} for k, (c, t) in sums.items()},
            "wrong": wrong}


def write_whole(path, data):
    """Under another name first, then renamed: a reader sees the old file or the new one."""
    tmp = "%s.%d.new" % (path, os.getpid())
    with open(tmp, "wb") as f:
        f.write(data); f.flush(); os.fsync(f.fileno())
    os.rename(tmp, path)


class Game:
    """The background game, started as tools/agent/start.sh does."""
    def environment(self, env):
        """For another kind of game (duel.py)."""
        return env

    def __init__(self, save, out, run, resume):
        self.run = run
        self.end_leftover()
        for n in ("request.json", "request.json.tmp", "response.txt", "response.tmp"):
            with contextlib.suppress(FileNotFoundError):
                os.remove(os.path.join(run, n))
        assets = os.path.join(ROOT, "build", "assets")
        if not os.path.exists(assets):
            raise GameGone("no " + assets)       # without it the same save plays differently
        home = os.path.join(run, "home")
        os.makedirs(home, exist_ok=True)
        env = self.environment(dict(os.environ, FORK_SIMULATE=save, FORK_SIM_GOVERNANCE="agent", FORK_AGENT_DIR=run, FORK_LOGIC_ONLY="1",
                   FORK_PLAYLOG="0", FORK_AGENT_RESUME=str(int(resume)), SDL_VIDEODRIVER="dummy", SDL_AUDIODRIVER="dummy",
                   HOME=home, FORK_AGENT_PLAYBOOK=os.path.join(ROOT, "tools", "plays"), FORK_SIM_SAVE_OUT=out, FORK_OPPONENT_MEANS="1"))
        data = env.get("C3_DATA") or os.path.join(os.path.expanduser("~"), "c3game")
        with open(os.path.join(run, "game.log"), "w") as log:
            late = []                       # a stop signal while the game is being started waits until its number is known
            old = signal.signal(signal.SIGTERM, lambda *_: late.append(1))
            self.process = subprocess.Popen([os.path.join(ROOT, "build", "augustus"), data], cwd=run, env=env, stdout=log,
                                            stderr=subprocess.STDOUT, stdin=subprocess.DEVNULL)
            signal.signal(signal.SIGTERM, old)
        try:
            write_whole(os.path.join(run, "game.pid"), b"%d\n" % self.process.pid)
            if late:
                sys.exit(143)
            start = time.monotonic()
            while '"agent":"ready"' not in open(os.path.join(run, "game.log"), errors="replace").read():
                if self.process.poll() is not None or time.monotonic() - start > 60:
                    raise GameGone("the background game did not start, see %s/game.log" % run)
                time.sleep(0.005)
        except BaseException:
            self.stop()
            raise

    def end_leftover(self):
        """If this program was killed outright, its game still listens here. It is asked to quit, never killed: its number
        may by now belong to the player's own game."""
        try:
            pid = int(open(os.path.join(self.run, "game.pid")).read())
        except (OSError, ValueError):
            return
        start = time.monotonic()
        while is_alive(pid, "augustus") and time.monotonic() - start < 5:
            if not os.path.exists(os.path.join(self.run, "request.json")):
                write_whole(os.path.join(self.run, "request.json"), b'{"tool": "quit", "arg": ""}')
            time.sleep(0.1)

    def call(self, env, *a):
        """loop.c3_call, but it notices when the game has ended."""
        req, resp = os.path.join(self.run, "request.json"), os.path.join(self.run, "response.txt")
        with open(req + ".tmp", "w") as f:
            json.dump({"tool": a[0], "arg": " ".join(a[1:])}, f)
        os.rename(req + ".tmp", req)
        start = time.monotonic()
        while True:
            try:
                with open(resp) as f:
                    text = f.read()
                os.remove(resp)
                return text
            except FileNotFoundError:
                waited = time.monotonic() - start
            if waited > 0.05 and self.process.poll() is not None and not os.path.exists(resp):
                raise GameGone("the background game ended during '%s'" % a[0])
            if waited > 120:
                raise GameGone("no answer in 2 minutes to '%s'" % a[0])
            time.sleep(min(max(waited / 8, 0.00005), 0.0005))

    def stop(self):
        if self.process.poll() is None:
            self.process.kill()
        self.process.wait()


class StewardsGame(Game):
    """With the screens that say why a building does nothing, as steward/city.py starts it."""
    def environment(self, env):
        return dict(env, FORK_DUTY="look")


def months_of_loop(first, count, memory, kept):
    """What stands in for range() in ap/loop.py: the loop's months go on from `first` with its memory put back, and it is
    stopped after `count` of them, its memory taken out."""
    def months():
        frame = sys._getframe(1)            # loop.run
        names = [n for n in frame.f_locals if n not in NOT_MEMORY]
        put_back(frame, {n: v for n, v in memory.items() if n in names})
        for m in range(first, first + count):
            yield m
        now = frame.f_locals
        kept.update((n, now[n]) for n in names)
        raise MonthDone

    def stand_in(*args):
        return months() if args == (FOREVER * 12,) else range(*args)
    return stand_in


def put_back(frame, values):
    frame.f_locals.update(values)           # writes through from Python 3.13 on
    if sys.version_info < (3, 13):
        import ctypes
        ctypes.pythonapi.PyFrame_LocalsToFast(ctypes.py_object(frame), ctypes.c_int(0))


def autopilot_months(save, out, run, memory, count, directive, screens=(), make=None, after=None, live=None):
    """`count` months from `save` to `out`; returns the loop's memory and the military screen at the end.
    `make` starts the game instead of Game; after(game, screens) is called when the months are over, before the city is saved.
    live: an opponent_steward.Live, which has the steward's round before each month passes."""
    argv = ["--save", save, "--dir", run, "--years", str(FOREVER)] + (["--directive", directive] if directive else [])
    if live:
        import opponent_steward
        argv, make = argv + opponent_steward.ARGS, make or StewardsGame
    game, kept = [], {}
    old = loop.subprocess, loop.c3_call
    loop.subprocess = types.SimpleNamespace(run=lambda *_, **__: game.append((make or Game)(save, out, run, memory["months"] > 0)))
    loop.c3_call = lambda env, *a: live.advance(game[0]) if live and a[0] == "advance" else game[0].call(env, *a)
    loop.range = months_of_loop(memory["months"], count, memory["loop"], kept)
    try:
        try:
            loop.run(autopilot.build_parser().parse_args(argv))
        except MonthDone as e:
            tb = e.__traceback__
            while tb and tb.tb_frame.f_code is not loop.run.__code__:
                tb = tb.tb_next
            for n in ("log", "fixes", "led", "decl", "inc_log"):
                tb.tb_frame.f_locals[n].close()
        military = game[0].call(None, "look", "military")
        read = {n: game[0].call(None, *(["menu", ""] if n == "menu" else ["look", n])) for n in screens}
        if live:
            live.look_round()
        if after:
            after(game[0], read)
        if "(ok)" not in game[0].call(None, "quit"):
            raise GameGone("the month was not saved")
        game[0].process.wait(30)
        return kept, military, read
    finally:
        loop.subprocess, loop.c3_call = old
        del loop.range
        if loop.ACTLOG[0]:
            loop.ACTLOG[0].close(); loop.ACTLOG[0] = None
        if game:
            game[0].stop()


def load_memory(state, now):
    """The memory that belongs to the save as it is. A program killed between its two renames left the newer one behind."""
    path = os.path.join(state, "memory.pickle")
    with contextlib.suppress(FileNotFoundError, EOFError, pickle.UnpicklingError):
        with open(path + ".next", "rb") as f:
            if pickle.load(f)["save"] == now:
                os.rename(path + ".next", path)
    try:
        with open(path, "rb") as f:
            return pickle.load(f)
    except FileNotFoundError:
        return {"months": 0, "save": None, "loop": {}, "files": {}, "state": None}


def files_as_remembered(run, memory):
    """A month that was given up has written to the logs: back to their length at the end of the last whole month."""
    for n in os.listdir(run):
        path = os.path.join(run, n)
        if not os.path.isfile(path):
            continue
        if n == "game.pid":
            continue
        if n not in memory["files"]:
            os.remove(path)
        elif os.path.getsize(path) > memory["files"][n]:
            os.truncate(path, memory["files"][n])
    if memory["state"]:
        with open(os.path.join(run, "state.json"), "w") as f:
            f.write(memory["state"])
    for n, text in memory.get("whole", {}).items():
        with open(os.path.join(run, n), "w") as f:
            f.write(text)


def play(city, state, count=1, directive=None, wait=None, screens=(), turn=None, clock_turn=lambda: None, make=None, after=None, governor="old"):
    """Plays `count` months of the city; returns what to print, and the named `screens` if any. The lock is held only to read and to write."""
    state, city = os.path.abspath(state), os.path.abspath(city)
    run = os.path.join(state, "run")
    os.makedirs(run, exist_ok=True)
    busy = open(os.path.join(state, "busy"), "a")       # one program at a time in a state dir; let go when this one ends
    try:
        fcntl.flock(busy, fcntl.LOCK_EX | fcntl.LOCK_NB)
    except BlockingIOError:
        raise RuntimeError("another opponent.py works in " + state) from None
    with busy:
        return play_locked(city, state, run, count, directive, wait, screens, turn, clock_turn, make, after, governor)


def play_locked(city, state, run, count, directive, wait, screens, turn, clock_turn, make=None, after=None, governor="old"):
    before, out = os.path.join(state, "before.svx"), os.path.join(state, "after.svx")
    start = time.monotonic()
    for attempt in range(TRIES):
        with Lock(city, wait):
            if clock_turn() != turn:        # the game changes both under the lock
                raise WentBack
            shutil.copyfile(city, before)
        read = digest(before)
        memory = load_memory(state, read)
        files_as_remembered(run, memory)
        with contextlib.suppress(FileNotFoundError):
            os.remove(out)
        live = None
        if governor == "new":
            import opponent_steward
            live, directive = opponent_steward.Live(run, memory), None      # growing is asked for: no plan of the old kind
        kept, military, looked = autopilot_months(before, out, run, memory, count, directive, screens, make, after, live)
        last = loop.hist_last(run)
        with open(out, "rb") as f:
            data = f.read()
        new = {"turn": turn, "months": memory["months"] + count, "save": hashlib.sha256(data).hexdigest(), "loop": kept,
               "files": {n: os.path.getsize(os.path.join(run, n)) for n in os.listdir(run)
                         if os.path.isfile(os.path.join(run, n))},
               "state": open(os.path.join(run, "state.json")).read(),
               "whole": {n: open(os.path.join(run, n)).read() for n in WHOLE if os.path.exists(os.path.join(run, n))}}
        if live:
            new["governor"] = live.keep()
        path = os.path.join(state, "memory.pickle")
        write_whole(path + ".next", pickle.dumps(new))
        with Lock(city, wait):
            if clock_turn() != turn:
                raise WentBack
            if digest(city) != read:
                continue                    # the game has changed his city: this month again, from there
            line = {"who": "program", "month": new["months"], "cause": "%d played" % count, "before": treasury_of(city),
                    "after": treasury_of(out), "from": checksum(city), "to": zlib.crc32(data)}
            write_whole(city, data)
            with contextlib.suppress(FileNotFoundError), open(out + ".legions", "rb") as f:
                write_whole(city + ".legions", f.read())
            os.rename(path + ".next", path)
            with open(city + ".ledger", "a") as f:
                f.write(json.dumps(line, separators=(",", ":")) + "\n")
        return {"months": new["months"], "date": last.get("date"), "people": last.get("people"), "level": last.get("level"),
                "treasury": last.get("treasury"), "again": attempt, "seconds": round(time.monotonic() - start, 2),
                "military": military.strip().splitlines(), **({"screens": looked} if screens else {})}
    raise RuntimeError("the save changed under each of %d tries" % TRIES)


def read_clock(folder):
    try:
        with open(os.path.join(folder, "clock")) as f:
            c = json.loads(f.read())
        return {"month": int(c["month"]), "save": os.path.basename(str(c.get("save", "his-city.svx"))),
                "pid": int(c.get("pid", 0)), "turn": c.get("turn"), "back": int(c.get("back", 0)), "ended": bool(c.get("ended"))}
    except (OSError, ValueError, KeyError, TypeError, AttributeError):
        return None


def read_turn(own):
    try:
        with open(os.path.join(own, "turn")) as f:
            return f.read().strip()
    except FileNotFoundError:
        return None


def go_back(folder, own, clock):
    """The player loaded a game (or began one): the memory that was kept with it, FORK.md "11.6z k5". The logs only grow, so a
    month's place in them is their length; those of the course that is left are put aside, for a game loaded from there."""
    turn, run, path = read_turn(own), os.path.join(own, "run"), os.path.join(own, "memory.pickle")
    if clock["back"]:
        if os.path.isdir(run):
            aside = os.path.join(own, "left", turn or "first")
            shutil.rmtree(aside, ignore_errors=True)
            os.makedirs(aside)
            for n in os.listdir(run):
                if os.path.isfile(os.path.join(run, n)) and n != "game.pid":
                    shutil.copyfile(os.path.join(run, n), os.path.join(aside, n))
        with contextlib.suppress(FileNotFoundError):
            os.remove(path + ".next")
        kept = os.path.join(folder, "kept", clock["save"], str(clock["back"]))
        for source, name in ((kept + ".memory", path), (kept + ".mind", os.path.join(own, "mind.json"))):
            if os.path.exists(source):
                with open(source, "rb") as f:
                    write_whole(name, f.read())
            elif os.path.exists(name):
                os.remove(name)             # nothing had been played yet
        memory = load_memory(own, None)
        logs = os.path.join(own, "left", memory.get("turn") or "first")
        if memory["files"] and os.path.isdir(logs):
            for n in memory["files"]:
                if os.path.exists(os.path.join(logs, n)):
                    shutil.copyfile(os.path.join(logs, n), os.path.join(run, n))
    write_whole(os.path.join(own, "turn"), clock["turn"].encode())


def say_idle(folder, view, month, own, mind):
    """For a duel (duel.py), which waits for him: all is done up to this month and this view, or one order is with the game."""
    st = mind.state
    if view and (st["waiting"] or not st["queue"] or not st["screens"]):
        write_whole(os.path.join(folder, "idle"), json.dumps({"month": month, "view": view, "own": own,
                    "order": st["waiting"] and st["waiting"]["order"]}).encode())


def follow(folder, state, directive=None, mind=None, idle=False):
    """Each save has its own memory, so another game of the player's gets another folder in the state dir."""
    failures = 0
    os.makedirs(state, exist_ok=True)
    write_whole(os.path.join(folder, "state"), state.encode() + b"\n")      # the game keeps copies of what is in there
    said, ended = None, False
    while True:
        view = None
        if idle:
            with contextlib.suppress(FileNotFoundError):
                view = digest(os.path.join(folder, "view"))
        clock = read_clock(folder)
        if clock:
            city, own = os.path.join(folder, clock["save"]), os.path.join(state, clock["save"])
            behind = 0
            if os.path.exists(city):
                os.makedirs(own, exist_ok=True)
                if clock["turn"] and read_turn(own) != clock["turn"]:
                    go_back(folder, own, clock)
                    print(json.dumps({"turn": clock["turn"], "back": clock["back"], "month": clock["month"]}), flush=True)
                if mind:
                    mind.turn_is(own, clock["turn"], lambda: Lock(city))
                if mind and not clock["ended"] and mind.holds(own):
                    time.sleep(0.01 if idle else 0.1)
                    continue
                if not clock["ended"]:          # else his city is taken: he waits, as an earlier save may be loaded
                    behind = clock["month"] - load_memory(own, None)["months"]
                if clock["ended"] != ended:
                    ended = clock["ended"]
                    print(json.dumps({"ended": ended, "month": clock["month"]}), flush=True)
            if behind > 0:
                turned = {"turn": clock["turn"], "clock_turn": lambda: (read_clock(folder) or {}).get("turn")}
                try:
                    # far behind: several months in one game, which saves starting it; at most 3, so the save is never old for long
                    if mind:
                        path, most = mind.how(clock["month"] - behind)
                        done = play(city, own, min(behind, most), path, screens=opponent_mind.SCREENS + ("menu",),
                                    governor=mind.s.get("governor", "old"), **turned)
                        mind.played(done, done.pop("screens"))
                    else:
                        done = play(city, own, min(behind, 3), directive, **turned)
                    print(json.dumps(done), flush=True)
                    failures = 0
                    continue
                except WentBack:
                    continue
                except (GameGone, RuntimeError, OSError) as e:
                    failures += 1
                    print(json.dumps({"error": str(e), "failures": failures}), flush=True)
                    if failures >= 5:
                        return 1
                    time.sleep(failures)
            elif clock["pid"] and not is_alive(clock["pid"], ""):
                return 0
            elif idle and mind and mind.own and not clock["ended"]:
                now = view, clock["month"], json.dumps(mind.state["waiting"]), len(mind.state["queue"])
                if now != said:
                    say_idle(folder, view, clock["month"], own, mind)
                    said = now
        time.sleep(0.01 if idle else 0.1)


def main():
    a = sys.argv[1:]
    if len(a) == 2 and a[0] == "ledger":
        summary = add_up(a[1])
        print(json.dumps(summary))
        return int(bool(summary["wrong"]))
    directive = mind = None
    idle = "--idle" in a                # for duel.py
    if idle:
        a.remove("--idle")
    settings = {}
    if "--mind-settings" in a:
        i = a.index("--mind-settings")
        with open(a[i + 1]) as f:
            settings = json.load(f)
        del a[i:i + 2]
    if "--mind" in a:
        i = a.index("--mind")
        mind = a[i + 1]; del a[i:i + 2]
    if "--directive" in a:
        i = a.index("--directive")
        directive = os.path.abspath(a[i + 1]); del a[i:i + 2]
    if len(a) != 3 or a[0] not in ("month", "follow") or mind and (
            mind not in ("claude", "fake") or directive or a[0] != "follow"):
        print(__doc__, file=sys.stderr)
        return 2
    signal.signal(signal.SIGTERM, lambda *_: sys.exit(143))     # so that the background game is stopped too
    if a[0] == "month":
        print(json.dumps(play(a[1], a[2], 1, directive)))
        return 0
    folder, state = os.path.abspath(a[1]), os.path.abspath(a[2])
    if not mind:
        return follow(folder, state, directive)
    if settings.get("governor") == "new":
        import opponent_governor
        mind = opponent_governor.Governor(mind, folder, settings)
    else:
        mind = opponent_mind.Mind(mind, folder, settings)
    try:
        return follow(folder, state, None, mind, idle)
    finally:
        mind.stop()


if __name__ == "__main__":
    sys.exit(main())
