"""ap/replies.py: what the game's reply to ONE order says. Pure. The wordings are the game's (src/fork/*.c)."""
import re

OK, REFUSED, MONEY, NONE = "ok", "refused", "no money", "no reply"

_LINE = re.compile(r"^(- |\d+\. )", re.M)                  # a real order's report, or a step of a dry run
_DONE = re.compile(r"^(?:- |\d+\. )built |(?<!\d)[1-9]\d* of \d+ placed|: done for \d|joined, |laid end to end|water already"
                   r"|already there", re.M)
_MONEY = ("not enough money", "keeps a reserve", "cannot pay")
_REFUSED = ("not built", "nothing was placed", "stops short", "does not touch the reservoir", "did not join", "off the map",
            "refused", "no building called", "no plot for", "nothing was done")


def verdict(reply):
    """OK, REFUSED, MONEY or NONE (no report at all: the game did not answer)."""
    if not reply or not _LINE.search(reply):
        return NONE
    if _DONE.search(reply):
        return OK
    # a refused aqueduct lists money among other possible reasons; "removed 2, refused 0" refused nothing
    low = reply.lower().replace("or not enough money)", ")").replace("refused 0 ", "")
    if any(w in low for w in _MONEY):
        return MONEY
    if any(w in low for w in _REFUSED) or re.search(r"(?<!\d)0 of \d+ placed", low):
        return REFUSED
    return OK


def steps(report):
    """A dry run's report, one text per step in order, each as a real order's report would read."""
    parts = re.split(r"^(\d+)\. ", report or "", flags=re.M)
    return ["- " + parts[i + 1].split("\nThe plan costs")[0] for i in range(1, len(parts) - 1, 2)]
