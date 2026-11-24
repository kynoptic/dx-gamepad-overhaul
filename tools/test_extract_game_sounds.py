import io
import os
import struct
import sys
import unittest
import wave

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import extract_game_sounds as egs  # noqa: E402


def compact(value):
    """Unreal's compact index, the inverse of Reader.index."""
    sign, value = (0x80, -value) if value < 0 else (0, value)
    out = bytearray([sign | (value & 0x3F) | (0x40 if value >= 0x40 else 0)])
    value >>= 6
    while value:
        out.append((value & 0x7F) | (0x80 if value >= 0x80 else 0))
        value >>= 7
    return bytes(out)


def riff(frames=b'\x01\x00\xff\x7f'):
    buf = io.BytesIO()
    with wave.open(buf, 'wb') as w:
        w.setnchannels(1)
        w.setsampwidth(2)
        w.setframerate(22050)
        w.writeframes(frames)
    return buf.getvalue()


def package(sound_bytes):
    """A version-68 package holding Group 'Weapons' and Sound 'Weapons.Bang', plus a Texture that isn't a sound."""
    names = ['None', 'Core', 'Engine', 'Package', 'Sound', 'Texture', 'Weapons', 'Bang', 'Pic']
    name_table = b''.join(compact(len(n) + 1) + n.encode() + b'\0' + struct.pack('<I', 0) for n in names)
    ix = {n: i for i, n in enumerate(names)}
    imports = [('Core', 'Package', 'Package'), ('Core', 'Class', 'Sound'), ('Core', 'Class', 'Texture')]
    import_table = b''.join(compact(ix[cp] if cp in ix else 0) + compact(ix.get(cn, 0)) + struct.pack('<i', 0)
                            + compact(ix[on]) for cp, cn, on in imports)
    # The sound's data: an empty property list, a file-type name, a skip offset, a size, then the wave.
    body = compact(ix['None']) + compact(ix['None']) + struct.pack('<i', 0) + compact(len(sound_bytes)) + sound_bytes
    pic = riff()  # a whole wave inside a texture, so only the class keeps it out
    header_size = 36
    data_offset = header_size
    name_offset = data_offset + len(body) + len(pic)
    import_offset = name_offset + len(name_table)
    exports = [(-1, 0, 'Weapons', 0, 0), (-2, 1, 'Bang', len(body), data_offset),
               (-3, 0, 'Pic', len(pic), data_offset + len(body))]
    export_table = b''.join(compact(cls) + compact(0) + struct.pack('<i', outer) + compact(ix[name])
                            + struct.pack('<I', 0) + compact(size) + (compact(off) if size else b'')
                            for cls, outer, name, size, off in exports)
    export_offset = import_offset + len(import_table)
    header = struct.pack('<IHHIIIIIII', egs.PACKAGE_TAG, 68, 0, 0, len(names), name_offset, len(exports),
                         export_offset, len(imports), import_offset)
    return header + body + pic + name_table + import_table + export_table


class CompactIndexTests(unittest.TestCase):
    def test_should_round_trip_values_across_byte_boundaries(self):
        for value in (0, 1, 63, 64, 127, 128, 8191, 8192, 1 << 20, -1, -64, -100000):
            self.assertEqual(egs.Reader(compact(value)).index(), value, value)


class SoundsInTests(unittest.TestCase):
    def test_should_name_a_sound_by_its_group_and_return_its_wave_whole(self):
        wav = riff()
        found = egs.sounds_in(package(wav))
        self.assertEqual(found, [('Weapons.Bang', wav)])

    def test_should_skip_exports_that_are_not_sounds_even_when_their_bytes_hold_riff(self):
        names = [n for n, _ in egs.sounds_in(package(riff()))]
        self.assertNotIn('Pic', names)

    def test_should_reject_a_file_that_is_not_a_package(self):
        with self.assertRaises(ValueError):
            egs.read_package(b'\0' * 64)


class MainTests(unittest.TestCase):
    def test_should_refuse_an_output_folder_inside_the_game_folder(self):
        game = os.path.dirname(os.path.abspath(__file__))
        self.assertEqual(egs.main(['x', '--game', game, '--out', os.path.join(game, 'out')]), 2)


class OutputFolderTests(unittest.TestCase):
    def test_folder_under_the_game_is_inside(self):
        game = os.path.abspath(os.path.join('games', 'Deus Ex'))
        self.assertTrue(egs.is_inside(os.path.join(game, 'System', 'out'), game))
        self.assertTrue(egs.is_inside(game, game))

    def test_sibling_folder_is_outside(self):
        game = os.path.abspath(os.path.join('games', 'Deus Ex'))
        self.assertFalse(egs.is_inside(os.path.abspath(os.path.join('games', 'sounds')), game))

    @unittest.skipUnless(os.name == 'nt', 'drive letters are a Windows matter')
    def test_folder_on_another_drive_is_outside(self):
        self.assertFalse(egs.is_inside('C:/sounds', 'D:/Games/Deus Ex'))


if __name__ == '__main__':
    unittest.main()
