"""Tests for the controller-merge build tooling. Standard library only; no game files.

Run from this folder:  py -X utf8 -m unittest test_tools -v
"""
import os
import shutil
import struct
import subprocess
import sys
import tempfile
import unittest
import zlib

import build
import verify
from uscript_extract import Reader, parse, read_bytes

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), 'tools'))
import make_ps5_glyphs as glyphs  # noqa: E402
import make_rotated_icons as roticons  # noqa: E402
import make_pin_icon as pinicon  # noqa: E402
import pngtools  # noqa: E402


# ---------------------------------------------------------------- helpers

def make_bmp8(path, width, height, pixels, palette):
    """Write a bottom-up 8-bit BMP. pixels: rows top to bottom; palette: 256 (r, g, b)."""
    stride = (width + 3) & ~3
    data = bytearray()
    for row in reversed(pixels):
        data += bytes(row) + bytes(stride - width)
    pal = bytearray()
    for r, g, b in palette:
        pal += bytes((b, g, r, 0))
    off = 14 + 40 + len(pal)
    header = struct.pack('<2sIHHI', b'BM', off + len(data), 0, 0, off)
    info = struct.pack('<IiiHHIIiiII', 40, width, height, 1, 8, 0, len(data), 2835, 2835, 256, 0)
    with open(path, 'wb') as f:
        f.write(header + info + pal + data)


def read_pcx(path):
    """Decode an 8-bit single-plane RLE PCX into (width, height, rows, palette)."""
    d = read_bytes(path)
    assert d[0] == 10 and d[2] == 1 and d[3] == 8 and d[65] == 1, 'not 8-bit RLE PCX'
    w = struct.unpack_from('<H', d, 8)[0] + 1
    h = struct.unpack_from('<H', d, 10)[0] + 1
    bpl = struct.unpack_from('<H', d, 66)[0]
    i, px = 128, bytearray()
    while len(px) < bpl * h:
        v = d[i]
        i += 1
        if v >= 0xC0:
            px += bytes([d[i]]) * (v & 0x3F)
            i += 1
        else:
            px.append(v)
    assert d[i] == 0x0C, 'missing palette marker'
    rows = [bytes(px[y * bpl:y * bpl + w]) for y in range(h)]
    pal = d[i + 1:i + 769]
    return w, h, rows, [tuple(pal[k * 3:k * 3 + 3]) for k in range(256)]


def temp_dir(test):
    """A temp dir removed when the test finishes."""
    d = tempfile.mkdtemp()
    test.addCleanup(shutil.rmtree, d, True)
    return d


def ci_bytes(v):
    """Encode a UE1 FCompactIndex."""
    neg, v = v < 0, abs(v)
    out = bytearray([(0x80 if neg else 0) | (v & 0x3F) | (0x40 if v >= 0x40 else 0)])
    v >>= 6
    while v:
        out.append((v & 0x7F) | (0x80 if v >= 0x80 else 0))
        v >>= 7
    return bytes(out)


def make_pkg(path, imports=(), exports=()):
    """Write a minimal version-68 UE1 package with just the three tables.

    imports: (class package, class name, outer, object name); outer is 0 for a
    top-level package or -(k + 1) for import k.
    exports: (class ref, outer, object name); class ref 0 is Class, -(k + 1) is
    import k; outer is 0 or the 1-based export index."""
    names = ['None']
    def ni(n):
        if n not in names:
            names.append(n)
        return names.index(n)
    imp = b''.join(ci_bytes(ni(cp)) + ci_bytes(ni(cn)) + struct.pack('<i', o) + ci_bytes(ni(on))
                   for cp, cn, o, on in imports)
    exp = b''.join(ci_bytes(c) + ci_bytes(0) + struct.pack('<i', o) + ci_bytes(ni(on))
                   + struct.pack('<i', 0) + ci_bytes(0) for c, o, on in exports)
    tab = b''.join(ci_bytes(len(n) + 1) + n.encode('latin-1') + b'\0' + struct.pack('<i', 0) for n in names)
    name_off = 36
    exp_off = name_off + len(tab)
    imp_off = exp_off + len(exp)
    head = struct.pack('<IHHi6i', 0x9E2A83C1, 68, 0, 0, len(names), name_off,
                       len(exports), exp_off, len(imports), imp_off)
    with open(path, 'wb') as f:
        f.write(head + tab + exp + imp)


def write(path, text):
    os.makedirs(os.path.dirname(path), exist_ok=True)
    with open(path, 'w', encoding='latin-1', newline='') as f:
        f.write(text)


# ---------------------------------------------------------------- textures

class BmpToPcxTests(unittest.TestCase):
    def setUp(self):
        self.tmp = temp_dir(self)
        self.palette = [(i, 255 - i, (i * 7) % 256) for i in range(256)]

    def round_trip(self, width, rows):
        bmp, pcx = os.path.join(self.tmp, 'in.bmp'), os.path.join(self.tmp, 'out.pcx')
        make_bmp8(bmp, width, len(rows), rows, self.palette)
        build.bmp8_to_pcx(bmp, pcx)
        return read_pcx(pcx)

    def test_should_round_trip_pixels_and_palette_when_width_is_odd_with_long_runs_and_high_values(self):
        # Width 101 is odd (PCX pads to an even line) and longer than the 63-byte
        # RLE limit; values >= 0xC0 must be escaped as runs.
        rows = [bytes([0xC5] * 70 + list(range(31))),
                bytes([7] * 101),
                bytes((x * 3) % 256 for x in range(101))]
        w, h, out_rows, pal = self.round_trip(101, rows)
        self.assertEqual((w, h), (101, 3))
        self.assertEqual(out_rows, rows)
        self.assertEqual(pal, self.palette)

    def test_should_raise_when_bmp_is_not_8_bit(self):
        bmp = os.path.join(self.tmp, 'rgb.bmp')
        with open(bmp, 'wb') as f:
            f.write(struct.pack('<2sIHHI', b'BM', 58, 0, 0, 54)
                    + struct.pack('<IiiHHIIiiII', 40, 1, 1, 1, 24, 0, 4, 0, 0, 0, 0) + bytes(4))
        with self.assertRaises(ValueError):
            build.bmp8_to_pcx(bmp, os.path.join(self.tmp, 'x.pcx'))


def png_chunk(kind, body):
    return struct.pack('>I', len(body)) + kind + body + struct.pack('>I', zlib.crc32(kind + body) & 0xffffffff)


def make_png(path, width, height, depth, ctype, raw_rows, plte=None, trns=None):
    """Write a PNG from pre-filtered rows (each row starts with its filter byte)."""
    data = (b'\x89PNG\r\n\x1a\n'
            + png_chunk(b'IHDR', struct.pack('>IIBBBBB', width, height, depth, ctype, 0, 0, 0))
            + (png_chunk(b'PLTE', plte) if plte else b'')
            + (png_chunk(b'tRNS', trns) if trns else b'')
            + png_chunk(b'IDAT', zlib.compress(b''.join(raw_rows)))
            + png_chunk(b'IEND', b''))
    with open(path, 'wb') as f:
        f.write(data)


class RotatedIconTests(unittest.TestCase):
    def setUp(self):
        self.tmp = temp_dir(self)
        self.palette = [(i, 255 - i, (i * 5) % 256) for i in range(256)]

    def test_should_rotate_art_clockwise_and_pad_to_powers_of_two_when_art_sits_top_left(self):
        rows = [bytes([1, 2, 3, 9]), bytes([4, 5, 6, 9]), bytes([9] * 4), bytes([9] * 4)]
        w, h, out = roticons.rotate_art(rows, 3, 2)
        self.assertEqual((w, h), (2, 4))
        self.assertEqual(out, [bytes([4, 1]), bytes([5, 2]), bytes([6, 3]), bytes([0, 0])])

    def test_should_write_rotated_pcx_with_source_palette_when_generating_from_exported_bmp(self):
        src, out = os.path.join(self.tmp, 'src'), os.path.join(self.tmp, 'out')
        os.makedirs(src)
        make_bmp8(os.path.join(src, 'LargeIconTest.bmp'), 4, 2,
                  [bytes([1, 2, 3, 7]), bytes([4, 5, 6, 7])], self.palette)
        roticons.generate(src, out, {'WeaponTest': ('LargeIconTest', 3, 2)})
        w, h, rows, pal = read_pcx(os.path.join(out, 'InvRot_WeaponTest.pcx'))
        self.assertEqual((w, h), (2, 4))
        self.assertEqual(rows, [bytes([4, 1]), bytes([5, 2]), bytes([6, 3]), bytes([0, 0])])
        self.assertEqual(pal, self.palette)

    def test_should_cover_every_non_square_weapon_when_listing_icons(self):
        self.assertEqual(sorted(roticons.ICONS), sorted([
            'WeaponCrowbar', 'WeaponSword', 'WeaponSawedOffShotgun', 'WeaponLAW', 'WeaponNanoSword',
            'WeaponRifle', 'WeaponFlamethrower', 'WeaponGEPGun', 'WeaponPlasmaRifle']))


class PinIconTests(unittest.TestCase):
    def setUp(self):
        self.tmp = temp_dir(self)

    def test_should_outline_every_glyph_pixel_edge_when_building_the_pin(self):
        rows = pinicon.pin_rows()
        self.assertEqual(len(rows), 16)
        self.assertTrue(all(len(r) == 16 for r in rows))
        for y in range(16):
            for x in range(16):
                if rows[y][x] != 1:
                    continue
                for dx, dy in ((1, 0), (-1, 0), (0, 1), (0, -1)):
                    nx, ny = x + dx, y + dy
                    if 0 <= nx < 16 and 0 <= ny < 16:
                        self.assertNotEqual(rows[ny][nx], 0, (x, y, dx, dy))

    def test_should_write_masked_pcx_with_key_white_and_outline_when_generating(self):
        out = os.path.join(self.tmp, 'PinIcon.pcx')
        pinicon.generate(out)
        w, h, rows, pal = read_pcx(out)
        self.assertEqual((w, h), (16, 16))
        self.assertEqual(rows, [bytes(r) for r in pinicon.pin_rows()])
        self.assertEqual(pal[:3], [(255, 0, 255), (255, 255, 255), (0, 0, 0)])


class PngDecodeTests(unittest.TestCase):
    def setUp(self):
        self.tmp = temp_dir(self)

    def test_should_round_trip_rgba_pixels_when_written_by_encode(self):
        px = [[(255, 0, 0, 255), (0, 255, 0, 128)], [(0, 0, 255, 0), (10, 20, 30, 40)]]
        path = os.path.join(self.tmp, 'rgba.png')
        with open(path, 'wb') as f:
            f.write(pngtools.encode(2, 2, px))
        self.assertEqual(pngtools.decode(path), (2, 2, px))

    def test_should_undo_filters_when_rows_use_sub_and_up(self):
        # Row 0 (Sub): each byte adds the byte one pixel left. Row 1 (Up): adds the byte above.
        path = os.path.join(self.tmp, 'filtered.png')
        make_png(path, 2, 2, 8, 6, [b'\x01' + bytes([10, 20, 30, 255, 5, 5, 5, 0]),
                                    b'\x02' + bytes([1, 1, 1, 0, 2, 2, 2, 0])])
        _, _, px = pngtools.decode(path)
        self.assertEqual(px, [[(10, 20, 30, 255), (15, 25, 35, 255)],
                              [(11, 21, 31, 255), (17, 27, 37, 255)]])

    def test_should_map_indices_and_alpha_when_png_is_palette_with_trns(self):
        path = os.path.join(self.tmp, 'pal.png')
        make_png(path, 3, 1, 8, 3, [b'\x00' + bytes([0, 1, 2])],
                 plte=bytes([255, 0, 255, 255, 255, 255, 231, 50, 70]), trns=bytes([0]))
        _, _, px = pngtools.decode(path)
        # Index 0 takes its tRNS alpha; indices past the tRNS list are opaque.
        self.assertEqual(px, [[(255, 0, 255, 0), (255, 255, 255, 255), (231, 50, 70, 255)]])

    def test_should_unpack_msb_first_when_palette_depth_is_below_8(self):
        # Five 2-bit pixels 3,2,1,0,3 pack into 0b11100100 then 0b11000000.
        path = os.path.join(self.tmp, 'pal2.png')
        make_png(path, 5, 1, 2, 3, [b'\x00' + bytes([0b11100100, 0b11000000])],
                 plte=bytes([0, 0, 0, 1, 1, 1, 2, 2, 2, 3, 3, 3]))
        _, _, px = pngtools.decode(path)
        self.assertEqual([p[0] for p in px[0]], [3, 2, 1, 0, 3])


class GlyphClassifyTests(unittest.TestCase):
    def test_should_key_out_pixel_when_alpha_is_below_half(self):
        self.assertEqual(glyphs.classify((255, 255, 255, 127)), 0)
        self.assertEqual(glyphs.classify((255, 255, 255, 128)), 1)

    def test_should_mark_dpad_highlight_only_when_red_is_strong(self):
        self.assertEqual(glyphs.classify((181, 119, 119, 255)), 2)
        self.assertEqual(glyphs.classify((180, 119, 119, 255)), 1)
        self.assertEqual(glyphs.classify((181, 120, 119, 255)), 1)
        self.assertEqual(glyphs.classify((181, 119, 120, 255)), 1)


class GlyphPcxTests(unittest.TestCase):
    def setUp(self):
        self.tmp = temp_dir(self)

    def write(self, width, rows):
        path = os.path.join(self.tmp, 'g.pcx')
        glyphs.write_pcx(path, width, len(rows), rows)
        with open(path, 'rb') as f:
            return path, f.read()

    def test_should_pad_line_to_even_when_width_is_odd(self):
        _, data = self.write(3, [[0, 1, 2], [2, 1, 0]])
        maker, version, encoding, bits, x0, y0, x1, y1 = struct.unpack_from('<BBBBHHHH', data, 0)
        self.assertEqual((maker, version, encoding, bits), (10, 5, 1, 8))
        self.assertEqual((x0, y0, x1, y1), (0, 0, 2, 1))
        self.assertEqual(data[65], 1)                                   # colour planes
        self.assertEqual(struct.unpack_from('<H', data, 66)[0], 4)      # bytes per line, padded even

    def test_should_end_with_glyph_palette_when_written(self):
        _, data = self.write(2, [[0, 1]])
        self.assertEqual(data[-769], 0x0C)
        self.assertEqual(data[-768:-759], bytes([255, 0, 255, 255, 255, 255, 231, 50, 70]))
        self.assertEqual(data[-759:], bytes(759))

    def test_should_round_trip_rows_when_longer_than_one_rle_run(self):
        rows = [[0] * 64 + [1] * 70, [2, 1] * 67]
        path, _ = self.write(134, rows)
        w, h, out, _ = glyphs.read_pcx(path)
        self.assertEqual((w, h), (134, 2))
        self.assertEqual(out, rows)


# ---------------------------------------------------------------- sources

class SourceHelperTests(unittest.TestCase):
    def setUp(self):
        self.tmp = temp_dir(self)

    def test_should_insert_obj_load_after_class_declaration_when_class_spans_lines(self):
        p = os.path.join(self.tmp, 'Foo.uc')
        with open(p, 'wb') as f:
            f.write(b'// header\r\nclass Foo extends Bar\r\n\tnative;\r\n\r\nvar int X;\r\n')
        build.add_obj_load(p, 'TranscendedUI')
        text = read_bytes(p).decode('latin-1')
        self.assertIn('\tnative;\r\n\r\n#exec OBJ LOAD FILE=TranscendedUI\r\n\r\nvar int X;', text)

    def test_should_fail_when_file_has_no_class_declaration(self):
        p = os.path.join(self.tmp, 'Bad.uc')
        with open(p, 'wb') as f:
            f.write(b'// nothing here\r\n')
        with self.assertRaises(SystemExit):
            build.add_obj_load(p, 'TranscendedUI')

    def test_should_split_replacements_from_additions_when_overlay_mixes_both(self):
        export, overlay = os.path.join(self.tmp, 'e'), os.path.join(self.tmp, 'o')
        write(os.path.join(export, 'A.uc'), 'class A;')
        write(os.path.join(export, 'B.uc'), 'class B;')
        write(os.path.join(overlay, 'a.uc'), 'class A;')
        write(os.path.join(overlay, 'New.uc'), 'class New;')
        replaces, adds = build.overlay_split(export, overlay)
        self.assertEqual(replaces, ['a.uc'])
        self.assertEqual(adds, ['New.uc'])

    def test_should_write_single_crlf_when_source_mixes_lf_and_crlf(self):
        src, dst = os.path.join(self.tmp, 's'), os.path.join(self.tmp, 'd')
        os.makedirs(src)
        with open(os.path.join(src, 'M.uc'), 'wb') as f:
            f.write(b'a\nb\r\nc\xe9\n')
        build.copy_uc(src, dst)
        self.assertEqual(read_bytes(os.path.join(dst, 'M.uc')), b'a\r\nb\r\nc\xe9\r\n')


class RequireSha256Tests(unittest.TestCase):
    def setUp(self):
        self.path = os.path.join(temp_dir(self), 'DeusEx.u')
        write(self.path, 'pristine')
        self.want = build.sha256(self.path)

    def test_should_pass_when_file_matches_pinned_hash(self):
        build.require_sha256(self.path, self.want, 'Transcended DeusEx.u')

    def test_should_fail_when_file_differs_from_pinned_hash(self):
        write(self.path, 'merged build')
        with self.assertRaises(SystemExit):
            build.require_sha256(self.path, self.want, 'Transcended DeusEx.u')

    def test_should_fail_when_file_is_missing(self):
        with self.assertRaises(SystemExit):
            build.require_sha256(self.path + '.missing', self.want, 'Transcended DeusEx.u')


class UpstreamDeltaTests(unittest.TestCase):
    """upstream_delta names the DXController classes this repo changed or added."""

    def setUp(self):
        self.repo = temp_dir(self)
        self.classes = os.path.join(self.repo, 'DXController', 'Classes')
        write(os.path.join(self.classes, 'Kept.uc'), 'class Kept;\n')
        write(os.path.join(self.classes, 'Edited.uc'), 'class Edited;\n')
        self.git('init', '-q')
        self.git('-c', 'core.autocrlf=false', 'add', '.')
        self.commit('upstream')
        self.base = self.git('rev-parse', '--short', 'HEAD').strip()

    def git(self, *args):
        return subprocess.run(['git', '-C', self.repo] + list(args), check=True,
                              capture_output=True, text=True).stdout

    def commit(self, msg):
        self.git('-c', 'user.name=t', '-c', 'user.email=t@t', '-c', 'commit.gpgsign=false',
                 'commit', '-q', '--no-verify', '-m', msg)

    def delta(self, **kw):
        return build.upstream_delta(self.repo, self.base, 'DXController/Classes', **kw)

    def test_should_report_nothing_when_tree_matches_upstream(self):
        self.assertEqual(self.delta(), ([], []))

    def test_should_report_edited_and_new_classes_committed_or_not(self):
        write(os.path.join(self.classes, 'Edited.uc'), 'class Edited extends Kept;\n')
        write(os.path.join(self.classes, 'New.uc'), 'class New;\n')
        self.assertEqual(self.delta(), (['Edited.uc'], ['New.uc']))
        self.git('-c', 'core.autocrlf=false', 'add', '.')
        self.commit('ours')
        self.assertEqual(self.delta(), (['Edited.uc'], ['New.uc']))

    def test_should_ignore_line_ending_differences(self):
        write(os.path.join(self.classes, 'Kept.uc'), 'class Kept;\r\n')
        self.assertEqual(self.delta(), ([], []))

    def test_should_fail_when_commit_is_unknown(self):
        other = 'feedbee' if self.base.startswith('deadbee') else 'deadbee'
        with self.assertRaises(SystemExit):
            build.upstream_delta(self.repo, other, 'DXController/Classes')

    def test_should_fail_when_folder_is_not_a_git_checkout(self):
        with self.assertRaises(SystemExit):
            build.upstream_delta(temp_dir(self), self.base, 'DXController/Classes')

    def test_should_fail_when_git_is_missing(self):
        with self.assertRaises(SystemExit):
            self.delta(git='no-such-git-executable')


class PublishTests(unittest.TestCase):
    def setUp(self):
        self.tmp = temp_dir(self)
        self.staged = os.path.join(self.tmp, 'out.unverified')
        self.out = os.path.join(self.tmp, 'out')
        write(os.path.join(self.staged, 'DeusEx.u'), 'pkg')

    def test_should_leave_no_out_folder_when_any_check_fails(self):
        results = [('passes', (True, [])), ('fails', (False, ['why']))]
        with self.assertRaises(SystemExit):
            build.publish(self.staged, self.out, results)
        self.assertFalse(os.path.exists(self.out))
        self.assertTrue(os.path.isfile(os.path.join(self.staged, 'DeusEx.u')))

    def test_should_leave_no_out_folder_when_there_are_no_checks(self):
        with self.assertRaises(SystemExit):
            build.publish(self.staged, self.out, [])
        self.assertFalse(os.path.exists(self.out))

    def test_should_move_packages_to_out_when_every_check_passes(self):
        build.publish(self.staged, self.out, [('a', (True, [])), ('b', (True, []))])
        self.assertTrue(os.path.isfile(os.path.join(self.out, 'DeusEx.u')))
        self.assertFalse(os.path.exists(self.staged))


class PackageParseTests(unittest.TestCase):
    def test_should_raise_value_error_naming_file_when_magic_is_wrong(self):
        p = os.path.join(temp_dir(self), 'NotAPackage.dx')
        with open(p, 'wb') as f:
            f.write(b'not an unreal package at all')
        with self.assertRaises(ValueError) as ctx:
            parse(p)
        self.assertIn('NotAPackage.dx', str(ctx.exception))


    def test_should_read_tables_when_package_is_valid(self):
        p = os.path.join(temp_dir(self), 'Pkg.u')
        make_pkg(p, imports=[('Core', 'Package', 0, 'Engine'), ('Core', 'Class', -1, 'Actor')],
                 exports=[(-2, 0, 'Thing'), (0, 1, 'Inner')])
        _, ver, names, imp, exp = parse(p)
        self.assertEqual(ver, 68)
        self.assertEqual(imp, [('Package', 0, 'Engine'), ('Class', -1, 'Actor')])
        self.assertEqual([(e[0], e[1], e[2]) for e in exp], [(-2, 0, 'Thing'), (0, 1, 'Inner')])


class CompactIndexTests(unittest.TestCase):
    def test_should_decode_value_when_compact_index_is_one_or_two_bytes(self):
        cases = [(b'\x00', 0), (b'\x05', 5), (b'\x85', -5), (b'\x7f\x7f', 63 + (127 << 6)),
                 (b'\x40\x01', 64), (b'\xc0\x01', -64)]
        for raw, want in cases:
            self.assertEqual(Reader(raw).compact_index(), want, raw)


# ---------------------------------------------------------------- verify

class CompareTreesTests(unittest.TestCase):
    def setUp(self):
        self.tmp = temp_dir(self)
        self.a, self.b = os.path.join(self.tmp, 'a'), os.path.join(self.tmp, 'b')

    def pair(self, name, a_text, b_text):
        write(os.path.join(self.a, name), a_text)
        write(os.path.join(self.b, name), b_text)

    def test_should_match_when_trees_are_identical(self):
        self.pair('X.uc', 'class X;\n\ndefaultproperties\n{\n     Foo=1\n}\n', 'class X;\n\ndefaultproperties\n{\n     Foo=1\n}\n')
        self.assertTrue(verify.compare_trees(self.a, self.b)[0])

    def test_should_match_when_defaults_differ_only_in_identifier_case(self):
        self.pair('X.uc', 'class X;\n\ndefaultproperties\n{\n     iconWidth=52\n}\n',
                  'class X;\n\ndefaultproperties\n{\n     IconWidth=52\n}\n')
        self.assertTrue(verify.compare_trees(self.a, self.b)[0])

    def test_should_mismatch_when_default_string_case_differs(self):
        self.pair('X.uc', 'class X;\n\ndefaultproperties\n{\n     Name="USER"\n}\n',
                  'class X;\n\ndefaultproperties\n{\n     Name="user"\n}\n')
        self.assertFalse(verify.compare_trees(self.a, self.b)[0])

    def test_should_mismatch_when_code_differs_unless_listed_as_expected(self):
        self.pair('X.uc', 'class X;\nfunction F() {}\n', 'class X;\nfunction G() {}\n')
        self.assertFalse(verify.compare_trees(self.a, self.b)[0])
        self.assertTrue(verify.compare_trees(self.a, self.b, expect_code_diff=['X.uc'])[0])

    def test_should_mismatch_when_expected_code_difference_is_absent(self):
        self.pair('X.uc', 'class X;\n', 'class X;\n')
        self.assertFalse(verify.compare_trees(self.a, self.b, expect_code_diff=['X.uc'])[0])

    def test_should_accept_added_class_only_when_allowed(self):
        self.pair('X.uc', 'class X;\n', 'class X;\n')
        write(os.path.join(self.b, 'New.uc'), 'class New;\n')
        self.assertFalse(verify.compare_trees(self.a, self.b)[0])
        self.assertTrue(verify.compare_trees(self.a, self.b, allow_new=['New.uc'])[0])

    def test_should_mismatch_when_allowed_new_class_is_missing(self):
        self.pair('X.uc', 'class X;\n', 'class X;\n')
        self.assertFalse(verify.compare_trees(self.a, self.b, allow_new=['New.uc'])[0])


class ResolveImportsTests(unittest.TestCase):
    def setUp(self):
        tmp = temp_dir(self)
        self.target = os.path.join(tmp, 'DeusEx.u')
        make_pkg(self.target, exports=[(0, 0, 'Foo')])
        self.scan = os.path.join(tmp, 'scan')
        os.makedirs(self.scan)

    def user(self, name, cname, oname):
        make_pkg(os.path.join(self.scan, name),
                 imports=[('Core', 'Package', 0, 'DeusEx'), ('Core', cname, -1, oname)])

    def check(self):
        return verify.resolve_imports(self.target, 'DeusEx', [self.scan])[0]

    def test_should_pass_when_every_import_resolves_with_its_class(self):
        self.user('Map.dx', 'Class', 'Foo')
        self.assertTrue(self.check())

    def test_should_fail_when_imported_object_is_missing(self):
        self.user('Map.dx', 'Class', 'Bar')
        self.assertFalse(self.check())

    def test_should_fail_when_imported_object_has_another_class(self):
        self.user('Map.dx', 'Texture', 'Foo')
        self.assertFalse(self.check())

    def test_should_fail_when_a_scanned_file_is_unreadable(self):
        self.user('Map.dx', 'Class', 'Foo')
        open(os.path.join(self.scan, 'Empty.dx'), 'wb').close()
        self.assertFalse(self.check())

    def test_should_fail_when_a_scanned_file_has_a_cyclic_outer_chain(self):
        self.user('Map.dx', 'Class', 'Foo')
        # Import 1's outer is import 2 and import 2's outer is import 1.
        make_pkg(os.path.join(self.scan, 'Loop.dx'),
                 imports=[('Core', 'Package', -2, 'DeusEx'), ('Core', 'Class', -1, 'Foo')])
        ok, lines = verify.resolve_imports(self.target, 'DeusEx', [self.scan])
        self.assertFalse(ok)
        self.assertIn('Loop.dx', lines[0])
        self.assertIn('1 unreadable', lines[0])
        self.assertIn('cyclic outer chain', lines[0])

    def test_should_raise_value_error_naming_file_when_target_export_chain_loops(self):
        make_pkg(self.target, exports=[(0, 2, 'Foo'), (0, 1, 'Bar')])
        self.user('Map.dx', 'Class', 'Foo')
        with self.assertRaises(ValueError) as ctx:
            verify.resolve_imports(self.target, 'DeusEx', [self.scan])
        self.assertIn('DeusEx.u', str(ctx.exception))
        self.assertIn('export 1', str(ctx.exception))

    def test_should_fail_when_nothing_imports_the_package(self):
        make_pkg(os.path.join(self.scan, 'Other.u'), imports=[('Core', 'Package', 0, 'Engine')])
        self.assertFalse(self.check())


class CompareBindingsTests(unittest.TestCase):
    BASE_IMPORTS = [('Core', 'Package', 0, 'Engine'), ('Engine', 'Texture', -1, 'T1')]
    BASE_EXPORTS = [(0, 0, 'Kept'), (0, 0, 'Merged')]

    def setUp(self):
        tmp = temp_dir(self)
        self.orig, self.rebuilt = os.path.join(tmp, 'orig.u'), os.path.join(tmp, 'rebuilt.u')
        make_pkg(self.orig, imports=self.BASE_IMPORTS, exports=self.BASE_EXPORTS)

    def check(self, imports, exports=None, overlay_text=''):
        make_pkg(self.rebuilt, imports=imports, exports=exports or self.BASE_EXPORTS)
        return verify.compare_bindings(self.orig, self.rebuilt, ['Merged'], overlay_text)[0]

    def test_should_pass_when_tables_are_unchanged(self):
        self.assertTrue(self.check(self.BASE_IMPORTS))

    def test_should_fail_when_an_import_is_removed(self):
        self.assertFalse(self.check(self.BASE_IMPORTS[:1]))

    def test_should_fail_when_added_import_is_not_named_in_overlay_source(self):
        # An untouched class rebinding to T2 while another class still imports T1.
        self.assertFalse(self.check(self.BASE_IMPORTS + [('Engine', 'Texture', -1, 'T2')],
                                    overlay_text='class Merged; var int X;'))

    def test_should_pass_when_added_import_is_named_in_overlay_source(self):
        self.assertTrue(self.check(self.BASE_IMPORTS + [('Engine', 'Texture', -1, 'T2')],
                                   overlay_text="class Merged; var Texture X; X=Texture'T2';"))

    def test_should_fail_when_added_import_is_named_only_in_a_comment(self):
        imports = self.BASE_IMPORTS + [('Engine', 'Texture', -1, 'T2')]
        self.assertFalse(self.check(imports, overlay_text='class Merged; // swaps T2 in\nvar int X;'))
        self.assertFalse(self.check(imports, overlay_text='class Merged; /* T2\n */ var int X;'))

    def test_should_fail_when_added_import_is_named_only_in_a_string(self):
        imports = self.BASE_IMPORTS + [('Engine', 'Texture', -1, 'T2')]
        self.assertFalse(self.check(imports, overlay_text='class Merged; var string S; S="T2";'))
        self.assertFalse(self.check(imports, overlay_text="class Merged; var name N; N='T2';"))

    def test_should_pass_when_added_import_is_named_by_qualified_object_literal(self):
        self.assertTrue(self.check(self.BASE_IMPORTS + [('Engine', 'Texture', -1, 'T2')],
                                   overlay_text="class Merged; // no T-two here\nX=Texture'Engine.T2';"))

    def test_should_fail_when_added_import_is_named_only_by_spaced_object_literal(self):
        # class 'T2' reads like the name literal in case 'T2', so it is not counted; the
        # check fails closed and the overlay names the object some other way.
        self.assertFalse(self.check(self.BASE_IMPORTS + [('Engine', 'Texture', -1, 'T2')],
                                    overlay_text="class Merged; foreach AllActors(class 'T2', A);"))

    def test_should_raise_value_error_naming_file_when_import_chain_loops(self):
        make_pkg(self.rebuilt, imports=[('Core', 'Package', -2, 'Engine'), ('Engine', 'Texture', -1, 'T1')],
                 exports=self.BASE_EXPORTS)
        with self.assertRaises(ValueError) as ctx:
            verify.compare_bindings(self.orig, self.rebuilt, ['Merged'], '')
        self.assertIn('rebuilt.u', str(ctx.exception))
        self.assertIn('import 1', str(ctx.exception))

    def test_should_raise_value_error_naming_file_when_export_chain_loops(self):
        make_pkg(self.rebuilt, imports=self.BASE_IMPORTS, exports=[(0, 1, 'Kept'), (0, 0, 'Merged')])
        with self.assertRaises(ValueError) as ctx:
            verify.compare_bindings(self.orig, self.rebuilt, ['Merged'], '')
        self.assertIn('rebuilt.u', str(ctx.exception))
        self.assertIn('export 1', str(ctx.exception))

    def test_should_fail_when_export_outside_overlay_changes(self):
        self.assertFalse(self.check(self.BASE_IMPORTS, exports=[(0, 0, 'Renamed'), (0, 0, 'Merged')]))

    def test_should_pass_when_only_overlay_exports_change(self):
        self.assertTrue(self.check(self.BASE_IMPORTS, exports=self.BASE_EXPORTS + [(0, 2, 'NewFunc')]))


class NativeLayoutTests(unittest.TestCase):
    STOCK = 'class P native;\nvar int A;\nvar bool B, C;\nvar float D;\n'
    UPSTREAM = 'class P native;\nvar int A;\nvar bool B, C, T;\nvar float D;\n'

    def setUp(self):
        self.tmp = temp_dir(self)
        self.stock = os.path.join(self.tmp, 'stock.uc')
        self.up = os.path.join(self.tmp, 'up.uc')
        write(self.stock, self.STOCK)
        write(self.up, self.UPSTREAM)

    def check(self, merged_text):
        p = os.path.join(self.tmp, 'merged.uc')
        write(p, merged_text)
        return verify.native_layout(self.stock, self.up, p)[0]

    def test_should_pass_when_new_vars_follow_every_stock_var(self):
        self.assertTrue(self.check(self.UPSTREAM + 'var int Pad1;\nvar float Pad2;\n'))

    def test_should_fail_when_new_var_sits_inside_stock_block(self):
        self.assertFalse(self.check('class P native;\nvar int A;\nvar int Pad1;\nvar bool B, C, T;\nvar float D;\n'))

    def test_should_fail_when_stock_vars_are_reordered(self):
        self.assertFalse(self.check('class P native;\nvar float D;\nvar int A;\nvar bool B, C, T;\n'))

    def test_should_ignore_defaultproperties_when_collecting_vars(self):
        self.assertTrue(self.check(self.UPSTREAM + 'var int Pad1;\n\ndefaultproperties\n{\n     var=1\n}\n'))

    def test_should_fail_when_new_var_split_across_lines_sits_inside_stock_block(self):
        self.assertFalse(self.check('class P native;\nvar int A;\nvar() config int\n    Pad1;\n'
                                    'var bool B, C, T;\nvar float D;\n'))

    def test_should_fail_when_new_var_follows_a_function_inside_stock_block(self):
        self.assertFalse(self.check('class P native;\nvar int A;\nfunction F()\n{\n    local int L;\n}\n'
                                    'var int Pad1;\nvar bool B, C, T;\nvar float D;\n'))

    def test_should_pass_when_stock_var_is_split_by_block_comment(self):
        self.assertTrue(self.check('class P native;\nvar int A;\nvar bool B, /* was C2 */\n C, T;\n'
                                   'var /* type */ float\n D;\nvar int Pad1;\n'))


class VarsTests(unittest.TestCase):
    def vars_of(self, text):
        p = os.path.join(temp_dir(self), 'X.uc')
        write(p, text)
        return verify._vars(p)

    def test_should_read_declaration_when_split_across_lines(self):
        self.assertEqual(self.vars_of('class X;\nvar() config float\n    Foo;\nvar int Bar;\n'), ['Foo', 'Bar'])

    def test_should_read_modifiers_arrays_and_comma_lists(self):
        text = ('class X;\nvar(Group) globalconfig transient travel int Arr[8], B,\n  C [ 4 ];\n'
                'var array<class<Actor> > Classes;\nvar class<Actor> Cls;\nVAR localized string S;\n')
        self.assertEqual(self.vars_of(text), ['Arr', 'B', 'C', 'Classes', 'Cls', 'S'])

    def test_should_return_name_not_members_when_struct_or_enum_is_inline(self):
        text = ('class X;\nvar struct SPair\n{\n    var int Key;\n    var int Val;\n} Pair;\n'
                'var enum EMode\n{\n    M_One,\n    M_Two\n} Mode, OtherMode;\nvar int After;\n')
        self.assertEqual(self.vars_of(text), ['Pair', 'Mode', 'OtherMode', 'After'])

    def test_should_skip_struct_and_enum_declarations(self):
        text = ('class X;\nstruct SPair\n{\n    var int Key;\n};\nenum EMode\n{\n    M_One\n};\n'
                'var SPair P;\nvar EMode M;\n')
        self.assertEqual(self.vars_of(text), ['P', 'M'])

    def test_should_skip_declarations_inside_block_comments(self):
        text = 'class X;\nvar int A;\n/* var int Hidden;\n var int Gone; */\nvar int /* x */ B;\n'
        self.assertEqual(self.vars_of(text), ['A', 'B'])

    def test_should_ignore_comment_markers_inside_strings(self):
        text = ('class X;\nfunction F()\n{\n    S = "http://x { /*";\n}\nvar int A;\n'
                'var int B; // var int C;\n')
        self.assertEqual(self.vars_of(text), ['A', 'B'])

    def test_should_skip_exec_directives_functions_states_and_replication(self):
        text = ('class X extends Y\n    native;\n\n#exec OBJ LOAD FILE=Effects\n\nvar int A;\n'
                'replication\n{\n    reliable if (Role == ROLE_Authority)\n        A;\n}\n'
                'function F() { local int L; }\nstate S\n{\n    function G() {}\n}\nvar int B;\n')
        self.assertEqual(self.vars_of(text), ['A', 'B'])

    def test_should_stop_at_defaultproperties(self):
        text = 'class X;\nvar int A;\n\ndefaultproperties\n{\n     B=1\n}\nvar int Late;\n'
        self.assertEqual(self.vars_of(text), ['A'])


if __name__ == '__main__':
    unittest.main()
