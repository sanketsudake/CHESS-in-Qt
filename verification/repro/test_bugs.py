"""Run CINES session regression cases against the real app offscreen."""
import json
import os
from pathlib import Path
import subprocess
import unittest

ROOT = Path(__file__).resolve().parents[2]
BINARY = Path(os.getenv("CINES_TRACE_BINARY", ROOT / "build/specular/app/src/app/cines_trace"))


def probe(name):
    (ROOT / "build/specular").mkdir(parents=True, exist_ok=True)
    proc = subprocess.run([BINARY, name], cwd=ROOT, capture_output=True, text=True, timeout=90)
    if proc.returncode:
        raise RuntimeError(f"{name} exited {proc.returncode}: {proc.stderr}")
    return proc.stdout.strip()


def session(name, expected):
    events = [json.loads(line)["event"] for line in probe(name).splitlines()]
    if [e["name"] for e in events] != expected.split():
        raise RuntimeError(f"Incomplete {name} scenario")
    return {e["name"]: e for e in events}


class Regressions(unittest.TestCase):
    def test_bug1_history_preserves_rematch_and_final_score(self):
        stages = session("history", "Start Open Timeout Rematch Accept")
        self.assertEqual(stages["Timeout"]["completed"], 1)
        self.assertEqual(stages["Rematch"]["state"]["session"]["active"], "rematch")
        final = stages["Accept"]
        self.assertEqual(final["state"]["session"]["active"], "rematch")
        self.assertGreater(final["ms"], 0)
        self.assertEqual(final["completed"], 1)
        self.assertEqual(final["savedMs"], 0)
        self.assertEqual(final["state"]["session"]["saved"], "flag")

    def test_selecting_active_game_is_a_noop(self):
        stages = session("same", "Start Open Accept")
        self.assertEqual(stages["Accept"]["state"], stages["Start"]["state"])
        self.assertLessEqual(stages["Accept"]["ms"], stages["Open"]["ms"])

    def test_bug2_switching_preserves_elapsed_time(self):
        for name, switch in (("clock", "Paste"), ("control", "New")):
            stages = session(name, f"Start Play Spend {switch} Open Accept")
            self.assertEqual(stages["Accept"]["state"]["session"]["active"], "original")
            delta = stages["Accept"]["ms"] - stages["Spend"]["ms"]
            self.assertLessEqual(delta, 0, name)
            self.assertEqual(stages[switch]["state"]["session"]["saved"], "spent")
            self.assertGreater(stages["Accept"]["ms"], 0)

    def test_bug3_review_keeps_the_full_result(self):
        stages = session("review", "Start Play Timeout Review Forward")
        self.assertEqual(stages["Timeout"]["state"]["result"], "1-0")
        for action in ("Review", "Forward"):
            self.assertEqual(stages[action]["state"]["length"], 1)
            self.assertEqual(stages[action]["state"]["result"], "1-0")
            self.assertEqual(stages[action]["completed"], 1)

    def test_editing_the_review_clears_the_old_result(self):
        stages = session("edit", "Start Play Timeout Review Edit")
        self.assertEqual(stages["Review"]["state"]["result"], "1-0")
        self.assertEqual(stages["Edit"]["state"]["result"], "*")
        self.assertEqual(stages["Edit"]["completed"], 1)

    def test_replaying_the_same_move_keeps_the_full_result(self):
        stages = session("replay", "Start Play Timeout Review Replay")
        self.assertEqual(stages["Replay"]["state"]["result"], "1-0")
        self.assertEqual(stages["Replay"]["completed"], 1)

    def test_paste_at_expiry_counts_the_original_game(self):
        final = session("deadline", "Start PasteAtExpiry")["PasteAtExpiry"]
        self.assertEqual(final["state"]["session"]["active"], "other")
        self.assertEqual(final["savedMs"], 0)
        self.assertEqual(final["completed"], 1)

    def test_bug4_finished_export_can_reopen_without_moves(self):
        final = session("import", "Start Timeout")["Timeout"]
        self.assertEqual(final["state"]["result"], "0-1")
        self.assertTrue(final["state"]["reopens"])
        self.assertEqual(final["error"], "")

    def test_bug5_bare_king_draws_on_time(self):
        self.assertEqual(probe("flag"),
                         "ply=34 fen=8/2k5/8/4R3/8/8/1PPP1K2/1NB3N1 w - - 0 18 result=1/2-1/2")

    def test_bug6_same_colour_bishops_end_play(self):
        self.assertEqual(probe("material"), "ply=1 fen=B3k3/8/8/8/8/8/8/3BK3 b - - 0 1 gameOver=1")

    def test_bug7_flip_cancels_press_and_drag(self):
        self.assertEqual(probe("flip").splitlines(),
                         ["lifted=0 ply=0 move=none", "lifted=1 ply=0 move=none"])

    def test_bug8_quiet_promotion_keeps_tray_empty(self):
        self.assertEqual(probe("captures"), "controlHasPawn=1 quietPromotionHasPawn=0 unchanged=1")

    def test_failed_save_preserves_moves_until_a_successful_retry(self):
        self.assertEqual(probe("failed-save"), "retained=1 recovered=1")

    def test_finished_fen_is_not_a_played_match(self):
        self.assertEqual(probe("stats"), "ply=0 localGames=0")

    @unittest.skipUnless(os.getenv("CINES_TEST_ENGINE"), "Supply a trusted, manually installed Stockfish")
    def test_bug9_resume_uses_custom_engine(self):
        self.assertEqual(probe("engine"), "sameEngine=1 builtIn=0 warnings=0")

    @unittest.skipUnless(os.getenv("CINES_TEST_ENGINE"), "Supply a trusted Stockfish")
    def test_reset_engine_preference_reports_system_fallback(self):
        self.assertEqual(probe("engine-reset"), "system=1 notice=1")


if __name__ == "__main__":
    unittest.main(verbosity=2)
