"""Replay an allowlisted room projection against Protocol.tla."""
import argparse
import json
import re
import tempfile
from pathlib import Path

from check import HERE, OUT, SPEC, run, verify_jar
from wire import unique

PEOPLE = ("host", "A", "B")
OPS = ("move", "offer", "finish", "accept", "resign", "illegal")
FIELDS = {
    "Claim": "actor valid", "Confirm": "actor generation matches", "Start": "",
    "Detach": "actor generation", "Resume": "actor valid", "Elapse": "", "ExpireInvite": "",
    "Deadline": "", "Flag": "", "Abort": "", "Deliver": "version",
    "Commit": "actor generation room base op",
}
POST = {
    "ticket": ("open", "elapsed", "expired", "used"), "guest": ("none", "A", "B"),
    "phase": ("waiting", "live", "resigned", "agreed", "board", "flag", "aborted"),
    "hostGen": range(2), "guestGen": range(2), "seen": range(6),
    **dict.fromkeys(("due", "hostReady", "guestReady", "hostOnline", "guestOnline"), (True, False)),
}
DOMAINS = {
    "actor": PEOPLE, "valid": (True, False), "matches": (True, False), "applied": (True, False),
    "generation": range(2), "room": (1, 2), "base": range(5), "op": OPS, "version": range(6),
}


def allowed(x, domain):
    return type(x) is type(domain[0]) and x in domain


def read_events(path):
    rows = []
    with path.open("rb") as source:
        while raw := source.readline(1025):
            try:
                if len(raw) > 1024 or len(rows) >= 256 or not re.fullmatch(rb"[\x20-\x7e]+\n?", raw):
                    raise ValueError
                e = json.loads(raw, object_pairs_hook=unique)
                fields = FIELDS[e["name"]].split()
                if set(e) != set(fields) | {"name", "applied", "post"}:
                    raise ValueError
                if not all(allowed(e[k], DOMAINS[k]) for k in fields + ["applied"]):
                    raise ValueError
                if e["name"] == "Claim" and e["actor"] == "host":
                    raise ValueError
                p = e["post"]
                if type(p) is not dict or set(p) != set(POST) | {"line"}:
                    raise ValueError
                if not all(allowed(p[k], dom) for k, dom in POST.items()):
                    raise ValueError
                if (type(p["line"]) is not list or len(p["line"]) > 4
                        or not all(op in OPS for op in p["line"])):
                    raise ValueError
                if rows:
                    prev = rows[-1]["post"]
                    if (e["name"] == "Commit" and e["op"] in ("move", "offer")
                            and prev["phase"] == "live" and len(prev["line"]) >= 3):
                        raise SystemExit("Trace exceeds the room move bound")
                    if e["name"] == "Resume":
                        gen = "hostGen" if e["actor"] == "host" else "guestGen"
                        if prev[gen] and e["actor"] in ("host", prev["guest"]):
                            raise SystemExit("Trace exceeds the room resume bound")
                rows.append(e)
            except (KeyError, TypeError, ValueError, RecursionError):
                raise SystemExit(f"Invalid trace projection at line {len(rows) + 1}") from None
    if not rows:
        raise SystemExit("Empty trace")
    return rows


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("path", type=Path, nargs="?", default=HERE / "examples/synthetic.ndjson")
    parser.add_argument("--host-black", action="store_true")
    parser.add_argument("--control", action="store_true", help="also check a changed post-state")
    args = parser.parse_args()
    verify_jar()
    rows = read_events(args.path)
    spec = (SPEC / "Trace.tla").read_text(encoding="utf-8")
    config = (SPEC / "Trace.cfg").read_text(encoding="utf-8")
    if args.host_black:
        config = config.replace("HostWhite = TRUE", "HostWhite = FALSE")
    active = re.sub(r"\\\*.*", "", config)
    if not (re.search(r"(?m)^PROPERTIES\b.*\bTraceMatched\b", active)
            and re.search(r"(?m)^INVARIANTS\b.*\bValidatePostState\b", active)):
        raise SystemExit("The trace configuration must check progress and observed state.")
    OUT.mkdir(exist_ok=True)
    with tempfile.TemporaryDirectory() as tmp:
        work = Path(tmp)
        (work / "Protocol.tla").write_bytes((SPEC / "Protocol.tla").read_bytes())

        def replay(name, expected=None):
            data = "".join(json.dumps(e, separators=(",", ":")) + "\n" for e in rows)
            (work / "events.ndjson").write_text(data, encoding="ascii")
            count = run(work, "Trace", spec, config, name, expected)
            if expected is None and count != len(rows) + 1:
                raise SystemExit("Trace cursor did not visit every event")

        replay("replay")
        print(f"Consumed {len(rows)} events")
        if args.control:
            rows[-1]["post"]["due"] = not rows[-1]["post"]["due"]
            replay("changed postcondition", "ValidatePostState")


if __name__ == "__main__":
    main()
