"""Regenerate DXController/Textures/ps5_*.pcx from Kenney Input Prompts.

Source: Kenney Input Prompts 1.5 (CC0, https://kenney.nl/assets/input-prompts),
kenney_input-prompts_1.5.zip, 5,070,075 bytes, folder "PlayStation Series/Default"
(64x64 PNGs, DXController's ICON_SRC size).

Output matches DXController's masked texture format (its png-to-pcx.py 'masked'
mode): 8-bit PCX, palette index 0 = magenta key, glyph in white (index 1) so
ControllerButtonHint can tint it, the pressed D-pad direction in Kenney's red
(index 2). Alpha is cut at 128, since a masked texture has no partial alpha.

Usage: py -X utf8 make_ps5_glyphs.py "<unzipped pack>/PlayStation Series/Default" <out dir>
Exits 1 unless every texture round-trips through a PCX decode unchanged.
"""
import os
import struct
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from pngtools import Pixel, decode  # noqa: E402

# DXController logical id -> Kenney file (positional: SDL south = a = Cross).
MAP = {
    'a': 'playstation_button_cross', 'b': 'playstation_button_circle',
    'x': 'playstation_button_square', 'y': 'playstation_button_triangle',
    'back': 'playstation5_button_create', 'start': 'playstation5_button_options',
    'share': 'playstation5_button_mute',
    'dpad': 'playstation_dpad', 'dpad_up': 'playstation_dpad_up', 'dpad_down': 'playstation_dpad_down',
    'dpad_left': 'playstation_dpad_left', 'dpad_right': 'playstation_dpad_right',
    'lb': 'playstation_trigger_l1', 'lt': 'playstation_trigger_l2',
    'rb': 'playstation_trigger_r1', 'rt': 'playstation_trigger_r2',
    'ls': 'playstation_stick_l', 'rs': 'playstation_stick_r',
}
PALETTE = [(255, 0, 255), (255, 255, 255), (231, 50, 70)]  # key, glyph, D-pad highlight


def classify(pixel: Pixel) -> int:
    """Map an RGBA pixel to a palette index: 0 transparent key, 2 Kenney's red highlight, 1 glyph."""
    red, green, blue, alpha = pixel
    if alpha < 128:
        return 0
    return 2 if (red > 180 and green < 120 and blue < 120) else 1


def write_pcx(path: str, w: int, h: int, idx: list[list[int]]) -> None:
    """Write rows of palette indices as an 8-bit RLE PCX with this module's palette."""
    bpl = w + (w & 1)  # PCX bytes per line must be even
    out = bytearray(struct.pack('<BBBBHHHHHH48sBBHHHH54s', 10, 5, 1, 8, 0, 0, w - 1, h - 1, 72, 72,
                                bytes(48), 0, 1, bpl, 1, 0, 0, bytes(54)))
    for y in range(h):
        line = bytes(idx[y]) + bytes(bpl - w)
        i = 0
        while i < len(line):
            v, run = line[i], 1
            while i + run < len(line) and line[i + run] == v and run < 63:
                run += 1
            out += bytes((0xC0 | run, v)) if (run > 1 or v >= 0xC0) else bytes((v,))
            i += run
    pal = bytearray(768)
    for n, c in enumerate(PALETTE):
        pal[n * 3:n * 3 + 3] = bytes(c)
    out += b'\x0c' + pal
    with open(path, 'wb') as f:
        f.write(out)


def read_pcx(path: str) -> tuple[int, int, list[list[int]], bytes]:
    """Decode an 8-bit RLE PCX into (width, height, rows of palette indices, 768 palette bytes).

    Raises:
        ValueError: No palette marker follows the pixel data.
    """
    with open(path, 'rb') as f:
        pcx = f.read()
    w = struct.unpack_from('<H', pcx, 8)[0] + 1
    h = struct.unpack_from('<H', pcx, 10)[0] + 1
    bpl = struct.unpack_from('<H', pcx, 66)[0]
    i, px = 128, bytearray()  # pixel data follows the 128-byte header
    while len(px) < bpl * h:
        v = pcx[i]
        i += 1
        if v >= 0xC0:  # a run marker: the low six bits count the next byte's repeats
            px += bytes([pcx[i]]) * (v & 0x3F)
            i += 1
        else:
            px.append(v)
    if pcx[i] != 0x0C:
        raise ValueError(f'{path}: no palette marker')
    return w, h, [[px[y * bpl + x] for x in range(w)] for y in range(h)], pcx[i + 1:i + 769]


def main() -> None:
    """Convert every glyph in MAP; exit 1 unless each one round-trips."""
    src_dir, out_dir = sys.argv[1], sys.argv[2]
    os.makedirs(out_dir, exist_ok=True)
    bad = 0
    for tid, name in MAP.items():
        w, h, px = decode(os.path.join(src_dir, name + '.png'))
        if (w, h) != (64, 64):
            sys.exit(f'{name}: expected 64x64, got {w}x{h}')
        idx = [[classify(px[y][x]) for x in range(w)] for y in range(h)]
        out = os.path.join(out_dir, f'ps5_{tid}.pcx')
        write_pcx(out, w, h, idx)
        rw, rh, ridx, rpal = read_pcx(out)
        ok = (rw, rh) == (w, h) and ridx == idx and rpal[:9] == bytes(v for c in PALETTE for v in c)
        bad += 0 if ok else 1
        print(f'ps5_{tid:11} <- {name:30} {"OK" if ok else "MISMATCH"}')
    print(f'{len(MAP)} textures, {bad} round-trip failures')
    sys.exit(1 if bad else 0)


if __name__ == '__main__':
    main()
