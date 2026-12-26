"""Black-box witnesses. A pass means the named v1.5.0 defect was reproduced."""
import json
import os
from pathlib import Path
import subprocess
import unittest

ROOT = Path(__file__).resolve().parents[2]
BINARY = ROOT / "build/specular/app/src/app/cines_trace"


def probe(name):
    proc = subprocess.run([BINARY, name], cwd=ROOT, capture_output=True, text=True, timeout=90)
    if proc.returncode:
        raise RuntimeError(f"{name} exited {proc.returncode}: {proc.stderr}")
    return proc.stdout.strip()


def session(name, expected):
    events = [json.loads(line)["event"] for line in probe(name).splitlines()]
    if [e["name"] for e in events] != expected.split():
        raise RuntimeError(f"Incomplete {name} scenario")
    return {e["name"]: e for e in events}


class Witnesses(unittest.TestCase):
    def test_bug1_history_reopens_a_finished_game(self):
        stages = session("history", "Start Open Timeout Rematch Accept")
        self.assertEqual(stages["Timeout"]["completed"], 1)
        self.assertEqual(stages["Rematch"]["state"]["session"]["active"], "rematch")
        final = stages["Accept"]
        self.assertEqual(final["state"]["session"]["active"], "original")
        self.assertGreater(final["ms"], 0)
        self.assertEqual(final["completed"], 0)
        self.assertEqual(final["state"]["session"]["saved"], "fresh")

    def test_bug2_paste_refunds_time(self):
        for name, switch in (("clock", "Paste"), ("control", "New")):
            stages = session(name, f"Start Play Spend {switch} Open Accept")
            self.assertEqual(stages["Accept"]["state"]["session"]["active"], "original")
            delta = stages["Accept"]["ms"] - stages["Spend"]["ms"]
            if name == "clock":
                self.assertGreater(delta, 500)
            else:
                self.assertLessEqual(delta, 0)

    def test_bug3_review_changes_the_full_result(self):
        stages = session("review", "Start Play Timeout Review Forward")
        self.assertEqual(stages["Timeout"]["state"]["result"], "1-0")
        for action in ("Review", "Forward"):
            self.assertEqual(stages[action]["state"]["length"], 1)
            self.assertEqual(stages[action]["state"]["result"], "*")
            self.assertEqual(stages[action]["completed"], 1)

    def test_bug4_finished_export_cannot_reopen(self):
        final = session("import", "Start Timeout")["Timeout"]
        self.assertEqual(final["state"]["result"], "0-1")
        self.assertFalse(final["state"]["reopens"])
        self.assertEqual(final["error"], "No moves found.")

    def test_bug5_bare_king_wins(self):
        self.assertEqual(probe("flag"),
                         "ply=34 fen=8/2k5/8/4R3/8/8/1PPP1K2/1NB3N1 w - - 0 18 result=0-1")

    def test_bug6_dead_position_continues(self):
        self.assertEqual(probe("material"), "ply=1 fen=B3k3/8/8/8/8/8/8/3BK3 b - - 0 1 gameOver=0")

    def test_bug7_flip_commits_an_unintended_move(self):
        self.assertEqual(probe("flip").splitlines(),
                         ["lifted=0 ply=1 move=Qe5+", "lifted=1 ply=0 move=none"])

    def test_bug8_promotion_appears_as_capture(self):
        self.assertEqual(probe("captures"), "controlHasPawn=1 quietPromotionHasPawn=1")

    @unittest.skipUnless(os.getenv("CINES_TEST_ENGINE"), "Supply a trusted, manually installed Stockfish")
    def test_bug9_custom_engine_silently_replaced(self):
        self.assertIn("sameEngine=0", probe("engine"))


if __name__ == "__main__":
    unittest.main(verbosity=2)
