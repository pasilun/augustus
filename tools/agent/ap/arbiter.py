"""arbiter.py: spends the shared budgets (money, workers, picks per quarter) on candidate fixes in the directive's
class order, highest gain per cost first. Pure functions: a ledger row, candidates and a directive in, a decision out,
so every judgement is unit-testable. Every candidate gets a pick or a rejection reason."""
from dataclasses import dataclass, field
@dataclass
class Cand:
    name: str
    cls: str                      # survival, safety, gating, growth
    cost: int = 0                 # Dn
    workers: int = 0              # workers it needs
    gain: float = 1.0             # expected gain, any unit, compared inside a class
    orders: list = field(default_factory=list)
    land_hurts: bool = False      # lowers desirability of a stuck housing group
    key: tuple = None             # what the loop remembers once this was tried (e.g. a chain step), None if nothing
    earns: float = 0              # Dn a year it brings in (tax of new residents, less their imports)
    hires: int = 0                # workers the dry run says it employs: their wages are its running cost
    supplies: str = ""            # what it gives the city (balance.needs): the class's candidates go by that need
def annotate(cands, check, limit=12):
    """Fill workers (and cost, when the candidate has none) from the game's dry run: `check(orders)` returns the game's text
    "The plan costs N Dn of T in the treasury and needs W workers". Only build, drag and aqueduct plans are checked, at most `limit` of them;
    a reply that doesn't parse leaves the candidate as the hand made it."""
    import re
    n = 0
    for c in cands:
        if n >= limit or not c.orders or any(o.get("do") not in ("build", "drag", "aqueduct") for o in c.orders):
            continue
        n += 1
        m = re.search(r"costs (-?\d+) Dn of .*? and needs (\d+) workers", check(c.orders) or "")
        if m:
            c.hires = int(m[2])
            if not (c.key and c.key[0] == "district"):      # a district's own houses bring its workers
                c.workers = int(m[2])
            if not c.cost:
                c.cost = max(0, int(m[1]))
    return cands
def choose(cands, ledger, directive):
    """A candidate that brings in more than it costs to run is not held back by a loss year. ledger needs: treasury, unemployed, last_net (None unknown). Returns {'picks': [...], 'rejected': [(name, reason)]}.
    Spending on gating and growth keeps reserve_dn for problems and has to earn back, when the ledger carries `surplus`
    (last year's net, exports included): its running cost must be covered by surplus and earnings, and its price by a year
    of them (ledger `payback_years`), unless the money is idle (still above `cushion`, half a year's spending, after paying). `wage` prices workers."""
    d = directive
    money = ledger.get("treasury", 0) - d["reserve_dn"]
    survival_money = ledger.get("treasury", 0)  # survival may spend the reserve
    workers = ledger.get("spare", ledger.get("unemployed", 0))   # spare: unemployed less the standing buildings' shortage
    surplus, cushion, wage = ledger.get("surplus"), ledger.get("cushion"), ledger.get("wage") or 0
    left = None if surplus is None else max(0, surplus)      # the surplus not yet promised to a pick
    spent = 0
    loss_year = ledger.get("last_net") is not None and ledger["last_net"] < 0
    picks, rej, used = [], [], {c: 0 for c in d["class_order"]}
    order = {c: i for i, c in enumerate(d["class_order"])}
    need = ledger.get("needs") or {}        # inside a class, what the city lacks most goes first
    for c in sorted(cands, key=lambda c: (order.get(c.cls, 99), -need.get(c.supplies, 0), -(c.gain / max(c.cost, 1)), c.name)):
        if c.cls not in order:
            rej.append((c.name, "unknown class")); continue
        if used[c.cls] >= d["max_picks"].get(c.cls, 1):
            rej.append((c.name, "class full")); continue
        pays = c.earns > 0 and c.earns > c.hires * wage / 10      # brings in more than it costs to run
        if loss_year and c.cls in d["loss_year_blocks"] and not pays:
            rej.append((c.name, "loss year")); continue
        if c.land_hurts and c.cls != "survival":
            rej.append((c.name, "land")); continue
        cash = survival_money if c.cls == "survival" else money
        if c.cost > 0 and c.cost > cash:   # a free action never fails the money budget
            rej.append((c.name, "money")); continue
        if c.workers > 0 and c.workers > workers and c.cls not in ("survival", "safety"):
            rej.append((c.name, "workers")); continue
        earns = c.earns - c.hires * wage / 10      # a year's wages are workers x wage / 10
        if left is not None and c.cls in ("gating", "growth"):
            if left + earns < 0:
                rej.append((c.name, "running costs")); continue
            idle = cushion is not None and ledger.get("treasury", 0) - spent - c.cost >= cushion
            if c.cost > 0 and c.cost > (left + earns) * ledger.get("payback_years", 1) and not idle:
                rej.append((c.name, "no payback")); continue
            left = max(0, left - max(0, c.cost - earns))
        picks.append(c); used[c.cls] += 1
        spent += c.cost; money -= c.cost; survival_money -= c.cost; workers -= c.workers
    return {"picks": picks, "rejected": rej}
def log_line(q, ledger, result):
    return {"q": q, "treasury": ledger.get("treasury"), "unemployed": ledger.get("unemployed"), "last_net": ledger.get("last_net"),
            "surplus": ledger.get("surplus"), "picks": [c.name for c in result["picks"]], "rejected": result["rejected"]}
