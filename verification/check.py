"""Replay captured sessions before running TLA+ safety checks."""
import argparse
import os
from pathlib import Path
import re
import subprocess
import sys

ROOT = Path(__file__).resolve().parent
SPEC = ROOT / "spec"
OUT = SPEC / "output"
JAR = Path(os.environ.get("TLA2TOOLS", ROOT.parent / "build/specular/tla2tools.jar")).resolve()
HUNTS = {"history": "FinalIsDurable", "clock": "NoTimeRefund",
         "review": "ReviewKeepsResult", "import": "FinishedReopens"}


def run(module, config, log, expected=None):
    args = ["java", "-Xmx512m", "-XX:+UseParallelGC", "-cp", str(JAR),
            "tlc2.TLC", "-workers", "1", "-cleanup", "-noGenerateSpecTE",
            "-metadir", str(OUT / "states"), "-config", str(config)]
    if expected:
        args.append("-continue")
    result = subprocess.run(args + [module], cwd=SPEC, stdout=subprocess.PIPE,
                            stderr=subprocess.STDOUT, text=True, timeout=1800)
    text = result.stdout
    path = OUT / f"{log}.log"
    path.write_text(text)
    errors = set(re.findall(r"^Error: (.+)$", text, re.MULTILINE))
    counts = re.search(r"([\d,]+) states generated, ([\d,]+) distinct states found, 0 states left", text)
    # With -continue TLC can print a success footer even after counterexamples.
    confirmed = expected and errors == {f"Invariant {expected} is violated.",
                                        "The behavior up to this point is:"}
    if not counts or result.returncode or (errors and not confirmed) or "Finished in" not in text:
        raise SystemExit(f"Check {path}\n{text[-1300:]}")
    outcome = f"violates {expected}" if errors else "pass"
    print(f"{log}: {counts[2]} distinct states, {outcome}", flush=True)
    return bool(errors)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--samples", action="store_true", help="replay the recorded one-minute sessions")
    folder = "samples" if parser.parse_args().samples else "traces"
    OUT.mkdir(exist_ok=True)
    if not JAR.is_file():
        sys.exit("Set TLA2TOOLS to the path of tla2tools.jar.")
    template = (SPEC / "Trace.cfg").read_text()
    for name in (*HUNTS, "control", "same", "edit", "replay", "deadline"):
        trace = ROOT / folder / f"{name}.ndjson"
        if not trace.is_file():
            sys.exit("Run verification/harness/run.sh first.")
        cfg = OUT / f"Trace_{name}.cfg"
        cfg.write_text(template.replace("../traces/history.ndjson", f"../{folder}/{trace.name}"))
        run("Trace", cfg, cfg.stem)
    run("MC", SPEC / "MC.cfg", "MC")
    violations = []
    for name, prop in HUNTS.items():
        cfg = SPEC / f"MC_hunt_{name}.cfg"
        if run("MC", cfg, cfg.stem, prop):
            violations.append(prop)
    if violations:
        print("Safety violations found:", ", ".join(violations))
        return 2
    for name in ("UpdateFull", "Update"):
        run("Update", SPEC / f"{name}.cfg", name)
    return 0


if __name__ == "__main__":
    sys.exit(main())
