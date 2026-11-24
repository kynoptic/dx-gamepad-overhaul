"""Minimal PNG read/write (no Pillow).

decode(): 8-bit RGB/RGBA/grey(+alpha) and 1/2/4/8-bit palette (with tRNS), non-interlaced.
encode(): 8-bit RGBA, unfiltered; the tests use it to build inputs.
"""
import struct
import zlib

# One pixel as (red, green, blue, alpha), each 0 to 255.
Pixel = tuple[int, int, int, int]

# PNG colour types.
GREY, RGB, PALETTE, GREY_ALPHA, RGBA = 0, 2, 3, 4, 6


def _paeth(left: int, above: int, upper_left: int) -> int:
    """PNG's Paeth predictor: whichever neighbour is closest to left + above - upper_left."""
    estimate = left + above - upper_left
    left_error, above_error, corner_error = (abs(estimate - left), abs(estimate - above),
                                             abs(estimate - upper_left))
    if left_error <= above_error and left_error <= corner_error:
        return left
    return above if above_error <= corner_error else upper_left


def decode(path: str) -> tuple[int, int, list[list[Pixel]]]:
    """Decode a PNG into (width, height, rows of RGBA pixels, top row first).

    Raises:
        ValueError: The file has no header chunk, or a palette image has no palette.
    """
    with open(path, 'rb') as f:
        data = f.read()
    assert data[:8] == b'\x89PNG\r\n\x1a\n', path
    pos, idat, plte, trns, header = 8, b'', b'', None, None
    while pos < len(data):
        ln, typ = struct.unpack('>I4s', data[pos:pos + 8])
        body = data[pos + 8:pos + 8 + ln]
        if typ == b'IHDR':
            header = struct.unpack('>IIBBBBB', body)
        elif typ == b'PLTE':
            plte = body
        elif typ == b'tRNS':
            trns = body
        elif typ == b'IDAT':
            idat += body
        pos += 12 + ln  # length, type, body and CRC
    if header is None:
        raise ValueError(f'{path}: no IHDR chunk')
    w, h, depth, ctype, _, _, interlace = header
    if ctype == PALETTE and not plte:
        raise ValueError(f'{path}: a palette image with no PLTE chunk')
    assert interlace == 0, 'interlaced PNG unsupported'
    chans = {GREY: 1, RGB: 3, PALETTE: 1, GREY_ALPHA: 2, RGBA: 4}[ctype]
    bpp_bits = depth * chans
    stride = (w * bpp_bits + 7) // 8
    bpp = max(1, bpp_bits // 8)
    raw = zlib.decompress(idat)
    # Undo each scanline's filter: every byte was stored as a difference from its neighbours.
    rows, prev, i = [], bytearray(stride), 0
    for _ in range(h):
        filter_type = raw[i]
        line = bytearray(raw[i + 1:i + 1 + stride])
        i += 1 + stride
        for x in range(stride):
            left = line[x - bpp] if x >= bpp else 0
            above = prev[x]
            upper_left = prev[x - bpp] if x >= bpp else 0
            if filter_type == 1:    # Sub
                line[x] = (line[x] + left) & 255
            elif filter_type == 2:  # Up
                line[x] = (line[x] + above) & 255
            elif filter_type == 3:  # Average
                line[x] = (line[x] + ((left + above) >> 1)) & 255
            elif filter_type == 4:  # Paeth
                line[x] = (line[x] + _paeth(left, above, upper_left)) & 255
        rows.append(bytes(line))
        prev = line
    px = []
    for row in rows:
        out = []
        if ctype == PALETTE or depth < 8:
            per = 8 // depth
            mask = (1 << depth) - 1
            for x in range(w):
                byte = row[x // per]
                v = (byte >> ((per - 1 - x % per) * depth)) & mask
                if ctype == PALETTE:
                    r, g, b = plte[v * 3:v * 3 + 3]
                    a = trns[v] if trns and v < len(trns) else 255
                else:
                    g8 = v * 255 // mask
                    r = g = b = g8
                    a = 255
                out.append((r, g, b, a))
        else:
            for x in range(w):
                s = row[x * chans:(x + 1) * chans]
                if ctype == RGBA:
                    out.append((s[0], s[1], s[2], s[3]))
                elif ctype == RGB:
                    out.append((s[0], s[1], s[2], 255))
                elif ctype == GREY_ALPHA:
                    out.append((s[0], s[0], s[0], s[1]))
                else:
                    out.append((s[0], s[0], s[0], 255))
        px.append(out)
    return w, h, px


def encode(w: int, h: int, px: list[list[Pixel]]) -> bytes:
    """Encode rows of RGBA pixels as an unfiltered 8-bit RGBA PNG."""
    raw = b''.join(b'\x00' + bytes(v for p in row for v in p) for row in px)

    def chunk(chunk_type: bytes, body: bytes) -> bytes:
        """Frame one chunk: length, type, body, CRC of type and body."""
        return (struct.pack('>I', len(body)) + chunk_type + body
                + struct.pack('>I', zlib.crc32(chunk_type + body) & 0xffffffff))
    return (b'\x89PNG\r\n\x1a\n' + chunk(b'IHDR', struct.pack('>IIBBBBB', w, h, 8, 6, 0, 0, 0))
            + chunk(b'IDAT', zlib.compress(raw, 9)) + chunk(b'IEND', b''))
