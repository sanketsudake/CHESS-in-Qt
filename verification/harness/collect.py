"""Compile the actual app library and collect independent event streams."""
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path
import json
import subprocess

ROOT = Path(__file__).resolve().parents[2]
BUILD = ROOT / "build/specular/app"
BINARY = BUILD / "src/app/cines_trace"
TRACES = ROOT / "verification/traces"
SCENARIOS = {
    "history": "Start Open Timeout Rematch Accept",
    "clock": "Start Play Spend Paste Open Accept",
    "control": "Start Play Spend New Open Accept",
    "review": "Start Play Timeout Review Forward",
    "import": "Start Timeout",
    "same": "Start Open Accept",
    "edit": "Start Play Timeout Review Edit",
    "replay": "Start Play Timeout Review Replay",
    "deadline": "Start PasteAtExpiry",
}


def collect(name):
    result = subprocess.run([BINARY, name], capture_output=True, timeout=90)
    if result.returncode:
        raise RuntimeError(f"{name} exited {result.returncode}: {result.stderr.decode()}")
    events = [json.loads(line)["event"] for line in result.stdout.splitlines()]
    if [event["name"] for event in events] != SCENARIOS[name].split():
        raise RuntimeError(f"{name} produced an incomplete stream")
    (TRACES / f"{name}.ndjson").write_bytes(result.stdout)
    print(name, *(event["name"] for event in events), flush=True)


if __name__ == "__main__":
    subprocess.run(["cmake", "-S", ROOT, "-B", BUILD, "-G", "Ninja",
                    "-DCMAKE_BUILD_TYPE=RelWithDebInfo", "-DCINES_BUILD_TESTS=OFF",
                    "-DCINES_BUILD_VERIFICATION=ON"], check=True, timeout=120)
    subprocess.run(["cmake", "--build", BUILD, "--target", "cines_trace", "-j", "4"],
                   check=True, timeout=600)
    TRACES.mkdir(exist_ok=True)
    with ThreadPoolExecutor(max_workers=len(SCENARIOS)) as pool:
        list(pool.map(collect, SCENARIOS))
