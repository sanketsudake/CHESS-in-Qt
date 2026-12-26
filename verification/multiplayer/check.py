"""Check the proposed protocol and sensitivity of its safety properties."""
import argparse
import hashlib
import os
from pathlib import Path
import re
import subprocess
import tempfile

HERE = Path(__file__).resolve().parent
SPEC = HERE / "spec"
OUT = SPEC / "output"
JAR = Path(os.environ.get("TLA2TOOLS", HERE.parents[1] / "build/specular/tla2tools.jar")).resolve()
SHA256 = "9b36e67cd0e1200c7c9cb7cb33ee3b23ace9df55d15e90a9a939f04a5a771ea1"

# Each control changes one decision in an isolated copy. Only the named
# violation counts. A timeout, parser error or another property cannot pass.
ROOM = [
    ("invite proof", r'ticket = "open" /\ valid', 'ticket = "open"', "Authenticated"),
    ("second guest", r'ticket = "open" /\ valid', r'ticket \in {"open", "used"} /\ valid', "OneGuest"),
    ("old confirmation", r"THEN ready \ {p}", "THEN ready", "Reconfirm"),
    ("resume proof", r"Seated /\ proof /\ epoch", r"Seated /\ epoch", "Authenticated"),
    ("confirmation", r"/\ ready = Seated", r"/\ TRUE", "BothReady"),
    ("room", r"m.room = 1 /\ m.generation", "m.generation", "Ordered"),
    ("turn", r"m.revision = Rev /\ m.actor = Turn", "m.revision = Rev", "Ordered"),
    ("revision", r"m.revision = Rev /\ m.actor", "m.actor", "Ordered"),
    ("legality", 'm.op # "illegal"', "TRUE", "Ordered"),
    ("draw offer", r'm.op # "accept" \/ HasOffer', "TRUE", "Ordered"),
    ("old socket", r"1 /\ m.generation = epoch[m.actor]", "1", "CurrentSocket"),
    ("clock", r'MayPlay == phase = "live" /\ ~due', 'MayPlay == phase = "live"', "DeadlineWins"),
    ("finished game", 'MayPlay == phase = "live"', 'MayPlay == phase # "waiting"', "FinalIsFinal"),
    ("old update", "i > seen", "i # seen", "NoRollback"),
    ("empty seat", r'/\ guest # "none"' + "\n" + r"    /\ matches", r"/\ matches", "GuestKnown"),
    ("different assignment", r"matches /\ p \in online", r"p \in online", "Authenticated"),
    ("late redemption", r'ticket = "open" /\ valid',
     r'ticket \in {"open", "elapsed"} /\ valid', "ElapsedClosed"),
    ("detached approval", r'THEN ready ELSE ready \ {p}', "THEN ready ELSE ready", "Attached"),
    ("disconnected command", r"m.actor \in online", "TRUE", "ConnectedWriter"),
    ("same guest twice", r'ticket = "open" /\ valid',
     r'(ticket = "open" \/ guest = p) /\ valid', "OneGuest"),
    ("late confirmation", r'~lobbyDue' + "\n" + r'    /\ phase = "waiting" /\ p',
     r'phase = "waiting" /\ p', "LobbyClosed"),
    ("late start", r'~lobbyDue /\ ready = Seated', "ready = Seated", "LobbyClosed"),
    ("delayed close", r'p \in online /\ g = epoch[p]', r'p \in online', "Authenticated"),
    ("stale ready", r"    /\ g = epoch[p]", r"    /\ TRUE", "Authenticated"),
]

STORAGE = [
    ("reused resume credential", "c = Generation", "c <= Generation", "CredentialOnce"),
    ("queued before replacement", "m.socket = Generation", "TRUE", "SocketAtWrite"),
    ("stale at write", "m.expected = Rev", "TRUE", "ExpectedBase"),
    ("reused key", "log[i].key # m.key", "TRUE", "NoRepeat"),
    ("credited twice", "IF m.isMove THEN 1 ELSE 0", "IF m.isMove THEN 2 ELSE 0", "IncrementOnce"),
    ("missed mate increment", "IF m.isMove THEN 1 ELSE 0", "IF m.ending THEN 0 ELSE 1", "IncrementOnce"),
    ("early reply", "published < Rev", "published < Rev + Len(pending)", "ReplyIsDurable"),
    ("lost on restart", "UNCHANGED <<log, credits, rotations, published>>",
     r"log' = <<>> /\ credits' = 0 /\ UNCHANGED <<rotations, published>>", "PrefixSurvives"),
    ("lost result", 'IF Terminal THEN "finished" ELSE "aborted"', '"aborted"', "RecoveryResult"),
]

CLIENT = [
    ("wrong game", "m.gameId = game", "TRUE", "SameGame"),
    ("retired channel", "m.source = socket", "TRUE", "CurrentSource"),
    ("unchecked state", r"/\ m.legal", r"/\ TRUE", "Replayed"),
    ("regression", "m.version >= view.version", "m.version # view.version", "ForwardOnly"),
    ("changed prefix", "m.first = view.first", "TRUE", "StablePrefix"),
    ("unilateral rematch", r"/\ votes = Players", r"/\ TRUE", "MutualConsent"),
    ("old serial", "seq > serial", "seq >= serial", "OrderedSerial"),
    ("reset socket", "game' = 2 /\\ UNCHANGED socket", "game' = 2 /\\ socket' = 0", "KeepBinding"),
    ("inherited votes", r"UNCHANGED socket /\ votes' = {}", r"UNCHANGED socket /\ votes' = votes", "FreshGame"),
]

SUITES = {"Protocol": ROOM, "Persistence": STORAGE, "Replica": CLIENT}


def run(work, module, spec, config, name, violation=None):
    (work / f"{module}.tla").write_text(spec, encoding="utf-8")
    (work / f"{module}.cfg").write_text(config, encoding="utf-8")
    result = subprocess.run(
        ["java", "-Xmx512m", "-XX:+UseParallelGC", "-cp", str(JAR), "tlc2.TLC",
         "-workers", "1", "-cleanup", "-noGenerateSpecTE", "-config", f"{module}.cfg", module],
        cwd=work, text=True, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, timeout=180,
    )
    log = result.stdout
    path = OUT / f"{module}-{name.replace(' ', '-')}.log"
    path.write_text(log, encoding="utf-8")
    errors = re.findall(r"^Error: (.*)$", log, re.MULTILINE)
    if violation:
        expected = {f"{kind} {violation} is violated." for kind in ("Invariant", "Action property")}
        if (result.returncode and errors and errors[0] in expected
                and all(e == "The behavior up to this point is:" for e in errors[1:])
                and "State 1:" in log and "Finished in" in log):
            print(f"{module} control {name}: caught by {violation}", flush=True)
            return
    else:
        size = re.search(r"([\d,]+) distinct states found, 0 states left on queue", log)
        if (result.returncode == 0 and "Error:" not in log and size
                and "Model checking completed. No error has been found." in log):
            print(f"{module} {name}: {size[1]} distinct states, checks passed", flush=True)
            return int(size[1].replace(",", ""))
    raise SystemExit(f"Unexpected TLC result for {module} {name}. See {path}\n{log[:1300]}")


def verify_jar():
    if not JAR.is_file() or hashlib.sha256(JAR.read_bytes()).hexdigest() != SHA256:
        raise SystemExit("Set TLA2TOOLS to the verified TLC 1.8.0 jar. See verification/README.md.")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--controls", action="store_true", help="also run guard removal checks")
    parser.add_argument("--suite", choices=SUITES, help="check just one model")
    args = parser.parse_args()
    verify_jar()
    OUT.mkdir(exist_ok=True)
    with tempfile.TemporaryDirectory() as tmp:
        for module, controls in SUITES.items():
            if args.suite and args.suite != module:
                continue
            spec = (SPEC / f"{module}.tla").read_text(encoding="utf-8")
            cfg = (SPEC / f"{module}.cfg").read_text(encoding="utf-8")
            if cfg.count("Faults = TRUE") != 1:
                raise SystemExit(f"Missing fault switch in {module}")
            work = Path(tmp) / module
            work.mkdir()
            run(work, module, spec, cfg.replace("Faults = TRUE", "Faults = FALSE"), "baseline")
            run(work, module, spec, cfg, "faults")
            if module == "Protocol":
                if cfg.count("HostWhite = TRUE") != 1:
                    raise SystemExit("Missing colour switch")
                run(work, module, spec, cfg.replace("HostWhite = TRUE", "HostWhite = FALSE"), "host-black")
            if args.controls:
                for name, guard, change, violation in controls:
                    if spec.count(guard) != 1:
                        raise SystemExit(f"Update the control for {module} {name}")
                    run(work, module, spec.replace(guard, change), cfg, name, violation)


if __name__ == "__main__":
    main()
