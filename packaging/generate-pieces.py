#!/usr/bin/env python3
"""Generate the original CINES set with python3 packaging/generate-pieces.py assets/pieces."""

from pathlib import Path
import sys

# Each design has a silhouette and engraved lines. The broad pieces share
# a plinth at y=50. The pawn has a smaller foot and the knight a swept mane.
STEM = "M15 51 Q23 44 22 35 H42 Q41 44 49 51Z"
PLINTH = "M10 57 Q10 50 16 50 H48 Q54 50 54 57Z"
DESIGNS = {
    "pawn": (
        ["M16 55 Q16 50 21 48 Q26 42 26 35 Q22 35 22 31 L26 29 "
         "A10 10 0 1 1 38 29 L42 31 Q42 35 38 35 Q38 42 43 48 Q48 50 48 55Z"],
        "M26 35 H38 M21 48 H43",
    ),
    "rook": (
        ["M15 51 L20 45 L21 30 L15 25 V12 H23 V19 H28 V12 H36 V19 H41 V12 H49 "
         "V25 L43 30 L44 45 L49 51Z", PLINTH],
        "M16 25 H48 M21 30 H43 M20 45 H44 M16 50 H48",
    ),
    "knight": (
        ["M16 51 C16 42 30 38 30 29 L18 36 Q14 39 10 34 L8 30 L18 17 "
         "L22 15 L21 7 L30 12 Q43 11 50 26 Q55 37 51 51Z", PLINTH],
        "M31 17 Q47 23 43 44 M22 22 L24 21 M14 30 L15 29 M16 50 H48",
    ),
    "bishop": (
        [STEM, "M21 36 C10 26 22 17 32 10 C42 17 54 26 43 36Z", PLINTH],
        "M39 17 L31 27 M21 36 H43 M16 50 H48",
    ),
    "queen": (
        [STEM, "M19 37 L9 18 L22 27 L20 12 L29 24 L32 8 L35 24 L44 12 "
         "L42 27 L55 18 L45 37Z", PLINTH],
        "M19 36 Q32 32 45 36 M22 41 Q32 37 42 41 M16 50 H48",
    ),
    "king": (
        [STEM, "M29 23 V15 H23 V10 H29 V4 H35 V10 H41 V15 H35 V23Z",
         "M20 37 C-4 15 22 9 32 24 C42 9 68 15 44 37Z", PLINTH],
        "M32 24 V31 M20 37 Q32 32 44 37 M22 42 Q32 37 42 42 M16 50 H48",
    ),
}
FINIALS = {
    "bishop": [(32, 9, 3.6)],
    "queen": [(9, 18, 3), (20, 12, 3), (32, 8, 3), (44, 12, 3), (55, 18, 3)],
}


def render(piece, side):
    paths, engraving = DESIGNS[piece]
    ink = "#16222d"
    if side == "white":
        top, bottom, detail = "#fffef7", "#ede6d4", ink
    else:
        top, bottom, detail = "#344355", "#101925", "#f4eddc"
    shapes = [f'<path d="{path}"/>' for path in paths]
    for x, y, radius in FINIALS.get(piece, []):
        shapes.append(f'<circle cx="{x}" cy="{y}" r="{radius}"/>')
    body = "\n".join(shapes)
    radius = 18 if piece == "pawn" else 24
    return f"""<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 64 64" width="64" height="64">
<defs>
<linearGradient id="body" x1="0" y1="0" x2="0.35" y2="1">
<stop stop-color="{top}"/><stop offset="1" stop-color="{bottom}"/>
</linearGradient>
</defs>
<ellipse cx="32" cy="57" rx="{radius}" ry="3" fill="#101820" opacity=".19"/>
<g fill="url(#body)" stroke="{ink}" stroke-width="2.4" stroke-linejoin="round">
{body}
</g>
<path d="{engraving}" fill="none" stroke="{detail}" stroke-width="2" stroke-linecap="round"/>
</svg>
"""


if __name__ == "__main__":
    directory = Path(sys.argv[1] if len(sys.argv) > 1 else "assets/pieces")
    directory.mkdir(parents=True, exist_ok=True)
    for name in DESIGNS:
        for color in ("black", "white"):
            (directory / f"{name}_{color}.svg").write_text(render(name, color), encoding="utf-8")
    print(f"wrote {len(DESIGNS) * 2} pieces to {directory}")
