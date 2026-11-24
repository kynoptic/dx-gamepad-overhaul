"""Regenerate DXController/Textures/PinIcon.pcx: the pushpin the gamepad wheel draws on pinned items.

The pin is drawn here as pixel art, so there is no source file. Output is a
16x16 masked texture: palette index 0 is the magenta key, 1 the white glyph
that RadialMenuWindow tints with the HUD accent colour, and 2 a black outline
that keeps the pin readable over any item icon.

Usage: py -X utf8 make_pin_icon.py <out .pcx>
Exits 1 unless the texture round-trips through a PCX decode unchanged.
"""
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from make_ps5_glyphs import read_pcx  # noqa: E402
from make_rotated_icons import write_bmp8  # noqa: E402

sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
import build  # noqa: E402

# A pushpin seen from the side, head up: wide cap, waist, collar, needle.
ART = [
    '................',
    '.....######.....',
    '.....######.....',
    '......####......',
    '......####......',
    '......####......',
    '.....######.....',
    '...##########...',
    '...##########...',
    '.......##.......',
    '.......##.......',
    '.......##.......',
    '.......##.......',
    '.......#........',
    '.......#........',
    '................',
]
PALETTE = [(255, 0, 255), (255, 255, 255), (0, 0, 0)]


def pin_rows() -> list[list[int]]:
    """The 16x16 pin as palette indices: glyph 1, its 4-neighbour outline 2, key 0."""
    glyph = [[1 if c == '#' else 0 for c in line] for line in ART]
    rows = [list(r) for r in glyph]
    for y in range(16):
        for x in range(16):
            if glyph[y][x]:
                continue
            for dx, dy in ((1, 0), (-1, 0), (0, 1), (0, -1)):
                nx, ny = x + dx, y + dy
                if 0 <= nx < 16 and 0 <= ny < 16 and glyph[ny][nx]:
                    rows[y][x] = 2
                    break
    return rows


def generate(out_path: str) -> bool:
    """Write the pin PCX; return True when it round-trips unchanged."""
    rows = [bytes(r) for r in pin_rows()]
    pal = bytearray(256 * 4)
    for n, (r, g, b) in enumerate(PALETTE):
        pal[n * 4:n * 4 + 3] = bytes((b, g, r))
    bmp = out_path[:-4] + '.bmp'
    write_bmp8(bmp, 16, 16, rows, bytes(pal))
    build.bmp8_to_pcx(bmp, out_path)
    os.remove(bmp)
    w, h, idx, _ = read_pcx(out_path)
    return (w, h) == (16, 16) and [bytes(r) for r in idx] == rows


def main() -> None:
    """Write the pin to the path on the command line; exit 1 unless it round-trips."""
    ok = generate(sys.argv[1])
    print(f'{sys.argv[1]}: {"OK" if ok else "MISMATCH"}')
    sys.exit(0 if ok else 1)


if __name__ == '__main__':
    main()
