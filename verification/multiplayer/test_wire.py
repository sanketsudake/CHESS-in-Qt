"""Synthetic contract examples only. No real credentials, sockets or games."""
import json
import unittest

from wire import CLIENT, SERVER, validate


def packet(kind, **fields):
    return {"v": 1, "type": kind, **fields}


def encode(m):
    return json.dumps(m, separators=(",", ":"), allow_nan=False).encode()


def identity(n):
    return format(n, "032x")


ID, ROOM, GAME, ASSIGNMENT = map(identity, range(1, 5))
TIME = dict(white="creator", initialMs=180000, incrementMs=2000)
SCOPE = dict(room=ROOM, game=GAME)
REQUEST = dict(id=ID, **SCOPE)
COMMAND = dict(base=1, **REQUEST)
MOVE = packet("move", **COMMAND, uci="c7c5", offer=False)
LIVE = packet("state", **SCOPE, **TIME, parent="", assignment=ASSIGNMENT, phase="live",
              serial=5, ready=[], votes=[], rev=1, moves=["e2e4"], offers=[1],
              whiteMs=181000, blackMs=180000, result="*", reason="none")


class Wire(unittest.TestCase):
    def reject(self, raw, client=True):
        with self.assertRaises(ValueError):
            validate(raw, from_client=client)

    def test_each_type_has_a_direction(self):
        proposed = dict(id=ID, nextSecret=format(1, "064x"))
        invite = format(2, "064x")
        client = [
            packet("create", **proposed, invite=invite, **TIME),
            packet("claim", **proposed, room=ROOM, invite=invite),
            packet("resume", **proposed, room=ROOM, secret=format(3, "064x")),
            packet("ready", **REQUEST, assignment=ASSIGNMENT),
            packet("cancel", **REQUEST), MOVE, packet("accept", **COMMAND),
            packet("resign", **COMMAND), packet("sync", **REQUEST), packet("rematch", **COMMAND),
        ]
        server = [
            packet("bound", id=ID, room=ROOM, seat="guest"), LIVE,
            packet("receipt", **REQUEST, serial=5, rev=1),
            packet("clock", **SCOPE, rev=1, leftMs=75000),
            packet("error", id=ID, code="unavailable"),
        ]
        for messages, schema, direction in ((client, CLIENT, True), (server, SERVER, False)):
            self.assertEqual({m["type"] for m in messages}, set(schema))
            for m in messages:
                validate(encode(m), from_client=direction)
                self.reject(encode(m), not direction)
                for key in m:
                    self.reject(encode({k: v for k, v in m.items() if k != key}), direction)

    def test_parser_limits_and_ambiguous_encodings(self):
        raw = encode(MOVE)
        for bad in (b"", raw + raw, raw + b"\xff", b"\xef\xbb\xbf" + raw,
                    raw.replace(b'"v":1', b'"v":1,"v":1'),
                    raw.replace(b'"base":1', b'"base":1.0'),
                    raw.replace(b'"base":1', b'"base":1e0'),
                    raw.replace(b'"base":1', b'"base":NaN'),
                    raw.replace(b'"v"', b'"\\u0076"'), b"[" * 1024,
                    raw.ljust(1025), encode(dict(MOVE, base={"key": 1}))):
            self.reject(bad)
        validate(raw.ljust(1024), from_client=True)
        self.reject(encode(LIVE).ljust(65537), False)
        self.reject(encode(dict(LIVE, moves=[["e2e4"]])), False)

    def test_no_client_authority_or_confused_types(self):
        for patch in (dict(actor="creator"), dict(generation=0), dict(whiteMs=1),
                      dict(v=True), dict(v=2), dict(type="undo"), dict(offer=1),
                      dict(base=True), dict(base=-1), dict(base=2**53), dict(base=4098),
                      dict(room=""), dict(id=1), dict(game="X" * 32), dict(result="1-0")):
            self.reject(encode(dict(MOVE, **patch)))
        same = format(1, "064x")
        self.reject(encode(packet("resume", id=ID, room=ROOM, secret=same, nextSecret=same)))

    def test_canonical_move_syntax(self):
        for uci in ("e7e8q", "a2a1n", "e1g1", "h2h4"):
            validate(encode(dict(MOVE, uci=uci)), from_client=True)
        for uci in ("e2e2", "0000", "E2E4", "e7e8K", "a7a8Q", "e2e9", "e4", "e7e8p"):
            self.reject(encode(dict(MOVE, uci=uci)))

    def test_state_and_result_invariants(self):
        waiting = dict(LIVE, phase="waiting", moves=[], offers=[], rev=0,
                       assignment="", whiteMs=180000)
        final = dict(LIVE, phase="final", reason="accepted", rev=2, result="1/2-1/2")
        for good in (waiting, dict(waiting, phase="closed", reason="cancelled"),
                     final, dict(final, reason="resign", result="1-0"),
                     dict(final, reason="flag", blackMs=0, result="1-0"),
                     dict(final, reason="aborted", result="*")):
            validate(encode(good), from_client=False)
        for bad in (dict(waiting, ready=["creator"]), dict(LIVE, votes=["guest"]),
                    dict(LIVE, initialMs=0), dict(LIVE, whiteMs=182001), dict(LIVE, rev=0),
                    dict(LIVE, offers=[1, 1]), dict(LIVE, offers=[2]), dict(LIVE, assignment=""),
                    dict(LIVE, moves=["e2e4"] * 4097), dict(LIVE, secret=format(42, "064x")),
                    dict(final, reason="flag"), dict(final, offers=[]), dict(final, result="0-1"),
                    dict(final, result="0-1", reason="resign")):
            self.reject(encode(bad), False)

    def test_largest_history_fits_a_single_state(self):
        largest = dict(LIVE, rev=4096, moves=["a7a8q"] * 4096, serial=5000,
                       offers=list(range(1, 4097)))
        validate(encode(largest), from_client=False)


if __name__ == "__main__":
    unittest.main()
