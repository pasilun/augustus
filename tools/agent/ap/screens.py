"""screens.py: parsers for the game's text screens (look ratings/finance/housing/scenario/messages).
Every parser returns a dict and never raises: a missing piece is None, so a changed screen shows up as a test failure,
not as a silent zero."""
import re
def _i(m, g=1):
    return int(m.group(g).replace(",", "")) if m else None
def ratings(t):
    r = {}
    for k, now, tg in re.findall(r"- (Culture|Prosperity|Peace|Favour) (\d+)/(\d+)", t):
        r[k.lower()] = (int(now), int(tg))
    m = re.search(r"Population (\d+)/(\d+)", t)
    r["population"] = (int(m[1]), int(m[2])) if m else None
    m = re.search(r"houses allow now: (\d+)", t)
    r["prosperity_cap"] = int(m[1]) if m else None
    return r
def finance(t):
    f = {}
    f["treasury"] = _i(re.search(r"treasury (-?\d+) Dn", t))
    f["tax"] = _i(re.search(r"tax (\d+)%", t))
    f["registered"] = _i(re.search(r"\((\d+)% of people registered", t))
    m = re.search(r"Money: last year income (\d+), spending (\d+).*?net ([+-]?\d+)", t)
    f["income"], f["spending"], f["net"] = (int(m[1]), int(m[2]), int(m[3])) if m else (None, None, None)
    m = re.search(r"biggest line: (\w+)", t)
    f["biggest"] = m[1] if m else None
    m = re.search(r"lasts (\d+) more quarters", t)
    f["quarters_left"] = int(m[1]) if m else None
    m = re.search(r"Set to export: (.*?)(?: Set to import: (.*))?$", t, re.M)
    f["exports"] = [s.strip() for s in re.split(r"[,\s]{1,2}(?=[A-Z])", m[1])] if m and m[1] else []
    return f
def housing(t):
    h = {}
    m = re.search(r"(\d+) houses, (\d+) people; a citizen's average house level ([\d.]+)", t)
    h["houses"], h["people"], h["level"] = (int(m[1]), int(m[2]), float(m[3])) if m else (None, None, None)
    m = re.search(r"Food: (\d+) months in store", t)
    h["food_months"] = int(m[1]) if m else None
    h["groups"] = [{"houses": int(a), "people": int(b), "need": c.strip()}
                   for a, b, c in re.findall(r"^- (\d+) houses?, (\d+) people: (.*)$", t, re.M)]
    return h
def scenario(t):
    m = re.search(r"earthquake: severity (\d+)", t)
    return {"earthquake": int(m[1]) if m else None}
def messages(t):
    """Newest first. [{'type','year','month','p1','p2'}]"""
    return [dict(type=int(a), year=int(b), month=int(c), p1=int(d), p2=int(e))
            for a, b, c, d, e in re.findall(r"- type (\d+), (-?\d+)/(\d+), (-?\d+) (-?\d+)", t)]
