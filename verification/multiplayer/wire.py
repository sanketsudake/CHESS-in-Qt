"""Executable examples of the v1 JSON profile. No transport or authentication.

Validate the shape and local ranges of one complete message in isolation.
Never include input values or arbitrary exception text in a diagnostic.
"""
import json
import re

ID = re.compile(r"[0-9a-f]{32}")
PROOF = re.compile(r"[0-9a-f]{64}")
MOVE = re.compile(r"[a-h][1-8][a-h][1-8][qrbn]?")
MAX_INT = (1 << 53) - 1
MAX_PLIES = 4096
ROOM = "room game"
PLAY = ROOM + " base"
CLIENT = {
    "create": "invite nextSecret white initialMs incrementMs",
    "claim": "room invite nextSecret",
    "resume": "room secret nextSecret",
    "ready": ROOM + " assignment",
    "cancel": ROOM,
    "move": PLAY + " uci offer",
    "accept": PLAY,
    "resign": PLAY,
    "sync": ROOM,
    "rematch": PLAY,
}
SERVER = {
    "bound": "id room seat",
    "state": ROOM + " parent assignment serial phase white initialMs incrementMs "
             "ready votes rev moves offers whiteMs blackMs result reason",
    "receipt": ROOM + " id serial rev",
    "clock": ROOM + " rev leftMs",
    "error": "id code",
}
ENUMS = {
    "white": {"creator", "guest"},
    "seat": {"creator", "guest"},
    "phase": {"waiting", "live", "final", "closed"},
    "result": {"*", "1-0", "0-1", "1/2-1/2"},
    "reason": {"none", "mate", "draw", "resign", "accepted", "flag", "aborted", "cancelled"},
    "code": {"unavailable", "conflict", "illegal", "busy", "closed"},
}
LIMITS = {
    "serial": MAX_INT, "base": MAX_PLIES + 1, "rev": MAX_PLIES + 1,
    "initialMs": 86400000, "incrementMs": 3600000,
    "whiteMs": MAX_INT, "blackMs": MAX_INT, "leftMs": MAX_INT,
}


def require(condition):
    if not condition:
        raise ValueError("invalid message")


def unique(pairs):
    fields = dict(pairs)
    require(len(fields) == len(pairs))
    return fields


def number(token):
    require(re.fullmatch(r"[0-9]{1,16}", token))
    value = int(token)
    require(value <= MAX_INT)
    return value


def uci(value):
    return type(value) is str and MOVE.fullmatch(value) and value[:2] != value[2:4]


def field(name, value):
    if name in LIMITS:
        require(type(value) is int and 0 <= value <= LIMITS[name])
    elif name in ENUMS:
        require(type(value) is str and value in ENUMS[name])
    elif name in ("secret", "invite", "nextSecret"):
        require(type(value) is str and PROOF.fullmatch(value))
    elif name in ("id", "room", "game", "assignment", "parent"):
        require(type(value) is str and ID.fullmatch(value))
    elif name == "offer":
        require(type(value) is bool)
    elif name == "uci":
        require(uci(value))
    elif name in ("votes", "ready"):
        require(type(value) is list and len(value) <= 2)
        require(all(type(x) is str and x in ENUMS["seat"] for x in value))
        require(len(set(value)) == len(value))
    elif name == "moves":
        require(type(value) is list and len(value) <= MAX_PLIES and all(uci(x) for x in value))
    elif name == "offers":
        require(type(value) is list and len(value) <= MAX_PLIES)
        require(all(type(x) is int and 1 <= x <= MAX_PLIES for x in value))
        require(sorted(set(value)) == value)
    else:
        raise ValueError("unknown field")


def state(m):
    n = len(m["moves"])
    require(all(x <= n for x in m["offers"]))
    require(m["parent"] != m["game"])
    require(m["serial"] >= m["rev"])
    require(m["assignment"] or (m["phase"] in {"waiting", "closed"} and not m["ready"]))
    require(m["phase"] == "waiting" or not m["ready"])
    require(m["phase"] == "final" or not m["votes"])
    reason = m["reason"]
    if m["phase"] in {"waiting", "closed"}:
        require(n == m["rev"] == 0 and m["result"] == "*")
        require(reason == ("cancelled" if m["phase"] == "closed" else "none"))
    elif m["phase"] == "live":
        require(m["rev"] == n and m["result"] == "*" and reason == "none")
    else:
        require(reason not in {"none", "cancelled"})
        require(m["rev"] == n + int(reason not in {"mate", "draw"}))
        if reason in {"mate", "draw"}:
            require(n > 0)
        if reason == "accepted":
            require(n in m["offers"])
        if reason in {"accepted", "draw"}:
            require(m["result"] == "1/2-1/2")
        elif reason == "aborted":
            require(m["result"] == "*" and not m["votes"])
        else:
            winner = "1-0" if n % 2 else "0-1"
            require(m["result"] == winner or (reason == "flag" and m["result"] == "1/2-1/2"))
    timed = m["initialMs"] > 0
    for side, moves in (("whiteMs", (n + 1) // 2), ("blackMs", n // 2)):
        require(m[side] <= m["initialMs"] + moves * m["incrementMs"])
        if m["phase"] in {"waiting", "closed"}:
            require(m[side] == m["initialMs"])
        if timed and m["phase"] == "live":
            require(m[side] > 0)
    if reason == "flag":
        require(timed and m["blackMs" if n % 2 else "whiteMs"] == 0)


def validate(raw, *, from_client):
    """Accept only a byte string that fits the sender's direction and profile."""
    require(type(raw) is bytes and 0 < len(raw) <= (1024 if from_client else 65536))
    # No escapes or embedded delimiters are needed in this closed vocabulary.
    # Only state may contain arrays. Exclude nested structures before decoding.
    require(re.fullmatch(rb'[\x20-\x7e]+', raw) and b"\\" not in raw)
    require(raw.count(b"{") == raw.count(b"}") == 1)
    if from_client:
        require(b"[" not in raw and b"]" not in raw)
    else:
        require(not re.search(rb"\[[^]]*\[", raw))
    try:
        obj = json.loads(raw, object_pairs_hook=unique, parse_int=number,
                         parse_float=number, parse_constant=number)
    except ValueError:
        raise ValueError("invalid message") from None
    require(type(obj) is dict and type(obj.get("v")) is int and obj["v"] == 1)
    kind = obj.get("type")
    messages = CLIENT if from_client else SERVER
    require(type(kind) is str and kind in messages)
    required = set(messages[kind].split())
    if from_client:
        required.add("id")
    require(set(obj) == required | {"v", "type"})
    for name in required:
        if kind == "state" and name in {"parent", "assignment"} and obj[name] == "":
            continue
        field(name, obj[name])
    if kind in {"create", "state"}:
        require(obj["initialMs"] >= 1000 or obj["initialMs"] == obj["incrementMs"] == 0)
        require(obj["initialMs"] % 1000 == obj["incrementMs"] % 1000 == 0)
    if kind in {"create", "claim", "resume"}:
        require(obj["nextSecret"] != obj.get("invite", obj.get("secret")))
    if kind == "state":
        state(obj)
