"""Select a balanced offline set from the Lichess CSV on stdin (chess 1.11.2).

Use the first 176,443 complete records of the December 2026 CC0 export.
The desktop app needs neither Python nor network access.
"""

import csv
import itertools
import sys
from collections import defaultdict

import chess


THEMES = {
    "mateIn1": "Mate in 1",
    "mateIn2": "Mate in 2",
    "mateIn3": "Mate in 3",
    "fork": "Fork",
    "pin": "Pin",
    "skewer": "Skewer",
    "discoveredAttack": "Discovered attack",
    "deflection": "Deflection",
    "sacrifice": "Sacrifice",
    "hangingPiece": "Hanging piece",
}


def select(records):
    groups = defaultdict(list)
    seen = set()
    for row in itertools.islice(records, 176443):
        rating = int(row["Rating"])
        if int(row["Popularity"]) < 85 or int(row["NbPlays"]) < 200:
            continue
        line = row["Moves"].split()
        if len(line) not in (2, 4, 6, 8):
            continue
        level = 0 if rating < 1300 else 1 if rating < 1750 else 2
        themes = row["Themes"].split()
        choices = [(level, theme) for theme in THEMES
                   if theme in themes and len(groups[level, theme]) < 39]
        if not choices:
            continue
        board = chess.Board(row["FEN"])
        # First move sets up the problem. The solver starts at move two.
        board.push_uci(line[0])
        fen = board.fen()
        key = tuple(fen.split()[:4])
        if key in seen or not board.is_valid():
            continue
        solution = []
        for uci in line[1:]:
            move = board.parse_uci(uci)
            solution.append(board.san(move))
            board.push(move)
        group = min(choices, key=lambda k: len(groups[k]))
        groups[group].append((rating, row["PuzzleId"], fen, " ".join(solution)))
        seen.add(key)
        if len(seen) == 1170:
            break
    if len(seen) != 1170:
        raise ValueError("Not enough positions to fill all groups")
    for level in range(3):
        rows = [(rating, name, code, fen, line)
                for theme, name in THEMES.items()
                for rating, code, fen, line in groups[level, theme]]
        for row in sorted(rows):
            print(*row, sep="\t")


if __name__ == "__main__":
    select(csv.DictReader(sys.stdin))
