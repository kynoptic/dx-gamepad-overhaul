"""Regenerate DXController/Textures/InvRot_*.pcx: inventory icons for rotated weapons.

Source: the large inventory icons in DeusExUI.u, exported with HTK as 8-bit BMPs
(`ucc HTK.FullBatchExport DeusExUI.u <dir>` writes them to <dir>\\Textures\\Icons).
Each icon's art sits in the texture's top-left corner at the weapon's
largeIconWidth x largeIconHeight. The art is rotated a quarter turn clockwise
and padded with palette index 0 (the masked key) to power-of-two sides, keeping
the source palette, so the rotated art again sits top-left at height x width.

Usage: py -X utf8 make_rotated_icons.py "<export>\\Textures\\Icons" <out dir>
Exits 1 unless every texture round-trips through a PCX decode unchanged.
"""
import os
import struct
import sys

sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import build  # noqa: E402
from make_ps5_glyphs import read_pcx  # noqa: E402

# Weapon class -> (large icon texture, largeIconWidth, largeIconHeight), from the
# Transcended DeusEx.u defaults. These are the weapons whose inventory footprint
# isn't square, the only ones rotation changes.
ICONS = {
    'WeaponCrowbar': ('LargeIconCrowbar', 101, 43),
    'WeaponSword': ('LargeIconSword', 130, 40),
    'WeaponSawedOffShotgun': ('LargeIconShotgun', 131, 45),
    'WeaponLAW': ('LargeIconLAW', 166, 47),
    'WeaponNanoSword': ('LargeIconDragonTooth', 205, 46),
    'WeaponRifle': ('LargeIconRifle', 159, 47),
    'WeaponFlamethrower': ('LargeIconFlamethrower', 203, 69),
    'WeaponGEPGun': ('LargeIconGEPGun', 203, 77),
    'WeaponPlasmaRifle': ('LargeIconPlasmaRifle', 203, 66),
}


def pow2(n: int) -> int:
    """Return the smallest power of two that is at least n."""
    power = 1
    while power < n:
        power *= 2
    return power


def rotate_art(rows: list[bytes], art_w: int, art_h: int) -> tuple[int, int, list[bytes]]:
    """Rotate the art_w x art_h top-left region of rows (top-down) clockwise.

    Returns (width, height, rows) padded with index 0 to power-of-two sides,
    with the rotated art (art_h wide, art_w tall) in the top-left corner."""
    w, h = pow2(art_h), pow2(art_w)
    out = []
    for y in range(h):
        line = bytearray(w)
        if y < art_w:
            for x in range(art_h):
                line[x] = rows[art_h - 1 - x][y]
        out.append(bytes(line))
    return w, h, out


def read_bmp8(path: str) -> tuple[int, int, list[bytes], bytes]:
    """Decode an 8-bit uncompressed BMP into (width, height, rows top-down, palette bytes).

    Raises:
        ValueError: The file isn't an uncompressed 8-bit BMP.
    """
    with open(path, 'rb') as f:
        bmp = f.read()
    if bmp[:2] != b'BM':
        raise ValueError(f'{path}: not a BMP')
    pixel_offset = struct.unpack_from('<I', bmp, 10)[0]
    header_size = struct.unpack_from('<I', bmp, 14)[0]
    w, h = struct.unpack_from('<ii', bmp, 18)
    bits_per_pixel, compression = struct.unpack_from('<HI', bmp, 28)
    if bits_per_pixel != 8 or compression != 0:
        raise ValueError(f'{path}: expected 8-bit uncompressed, got {bits_per_pixel}-bit compression {compression}')
    pal = bmp[14 + header_size:pixel_offset]
    stride = (w + 3) & ~3  # BMP rows are padded to four bytes
    top_down = h < 0  # a negative height marks rows stored top first
    h = abs(h)
    rows = [bmp[pixel_offset + row * stride:pixel_offset + row * stride + w] for row in range(h)]
    if not top_down:
        rows.reverse()
    return w, h, rows, pal


def write_bmp8(path: str, w: int, h: int, rows: list[bytes], pal: bytes) -> None:
    """Write top-down rows of palette indices as an 8-bit BMP; pal is four bytes (BGRA) per colour."""
    stride = (w + 3) & ~3
    pixels = b''.join(rows[y] + bytes(stride - w) for y in range(h - 1, -1, -1))  # BMP stores the bottom row first
    pixel_offset = 14 + 40 + len(pal)  # file header, info header, palette
    with open(path, 'wb') as f:
        f.write(struct.pack('<2sIHHI', b'BM', pixel_offset + len(pixels), 0, 0, pixel_offset)
                + struct.pack('<IiiHHIIiiII', 40, w, h, 1, 8, 0, len(pixels), 0, 0, len(pal) // 4, 0)
                + pal + pixels)


def generate(src_dir: str, out_dir: str, icons: dict[str, tuple[str, int, int]] = ICONS) -> int:
    """Write InvRot_<weapon>.pcx for each icon; return how many failed the round trip."""
    os.makedirs(out_dir, exist_ok=True)
    bad = 0
    for weapon, (tex, art_w, art_h) in icons.items():
        sw, sh, rows, pal = read_bmp8(os.path.join(src_dir, tex + '.bmp'))
        if art_w > sw or art_h > sh:
            sys.exit(f'{tex}: art {art_w}x{art_h} exceeds texture {sw}x{sh}')
        w, h, out = rotate_art(rows, art_w, art_h)
        bmp = os.path.join(out_dir, f'InvRot_{weapon}.bmp')
        pcx = os.path.join(out_dir, f'InvRot_{weapon}.pcx')
        write_bmp8(bmp, w, h, out, pal)
        build.bmp8_to_pcx(bmp, pcx)
        os.remove(bmp)
        rw, rh, ridx, _ = read_pcx(pcx)
        ok = (rw, rh) == (w, h) and [bytes(r) for r in ridx] == out
        bad += 0 if ok else 1
        print(f'InvRot_{weapon:22} <- {tex:22} {w}x{h} {"OK" if ok else "MISMATCH"}')
    return bad


def main() -> None:
    """Rotate every icon in ICONS; exit 1 unless each one round-trips."""
    bad = generate(sys.argv[1], sys.argv[2])
    print(f'{len(ICONS)} textures, {bad} round-trip failures')
    sys.exit(1 if bad else 0)


if __name__ == '__main__':
    main()
