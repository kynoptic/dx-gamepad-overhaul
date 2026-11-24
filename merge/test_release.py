"""Tests for release.py's payload writer and file readers. They need no game install.

Run from this folder: py -X utf8 -m unittest test_release -v
"""
import os
import struct
import tempfile
import unittest

import release


def package(version=68, guid=bytes(range(16))):
    """The first 56 bytes of a package header: tag, version, licensee, flags, table counts and offsets, GUID."""
    return struct.pack('<IHHIIIIIII', release.PACKAGE_TAG, version, 0, 0, 0, 0, 0, 0, 0, 0) + guid + b'\0' * 4


def pe(major, minor):
    """A minimal PE header: e_lfanew at 0x3C, the signature, a file header, then the optional header's start."""
    data = bytearray(0x80 + 24 + 4)
    struct.pack_into('<I', data, 0x3C, 0x80)
    data[0x80:0x84] = b'PE\0\0'
    data[0x80 + 24 + 2] = major
    data[0x80 + 24 + 3] = minor
    return bytes(data)


class WritePayloadTests(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.path = os.path.join(self.tmp.name, 'payload.bin')

    def tearDown(self):
        self.tmp.cleanup()

    def test_should_write_the_header_then_each_files_bytes_in_order(self):
        release.write_payload(self.path, [('version', '0.9.0'), ('pad_sound', 'A.*'), ('pad_sound', 'B')],
                              [('patches/X.uc.patch', b'hello'), ('files/Deus Ex Gamepad Overhaul.int', b'abc')])
        with open(self.path, 'rb') as f:
            data = f.read()
        self.assertEqual(data, b'DXGO-PAYLOAD 1\nmeta version 0.9.0\nmeta pad_sound A.*\nmeta pad_sound B\n'
                               b'file 5 patches/X.uc.patch\nfile 3 files/Deus Ex Gamepad Overhaul.int\nend\nhelloabc')

    def test_should_refuse_a_name_that_could_leave_its_folder(self):
        for name in ('../x', 'files/../x', 'C:/x', 'files\\x', 'x', 'files//x'):
            with self.subTest(name=name), self.assertRaises(ValueError):
                release.write_payload(self.path, [], [(name, b'')])

    def test_should_refuse_meta_that_would_break_a_header_line(self):
        for key, value in (('two words', 'v'), ('k', 'a\nb'), ('', 'v')):
            with self.subTest(key=key), self.assertRaises(ValueError):
                release.write_payload(self.path, [(key, value)], [])


class ReaderTests(unittest.TestCase):
    def test_should_read_the_package_guid_from_the_header(self):
        self.assertEqual(release.package_guid(package()), '000102030405060708090A0B0C0D0E0F')

    def test_should_refuse_a_package_too_old_to_carry_a_guid(self):
        with self.assertRaises(ValueError):
            release.package_guid(package(version=61))

    def test_should_refuse_a_file_that_is_not_a_package(self):
        with self.assertRaises(ValueError):
            release.package_guid(b'\0' * 64)

    def test_should_read_the_linker_version_of_a_pe_file(self):
        self.assertEqual(release.linker_version(pe(14, 44)), '14.44')

    def test_should_refuse_a_file_that_is_not_a_pe(self):
        with self.assertRaises(ValueError):
            release.linker_version(b'\0' * 0x100)


class LauncherIntTests(unittest.TestCase):
    def test_should_give_the_launcher_its_window_title_strings(self):
        for key in ('Start=', 'Exit=', 'Run=', 'Product='):
            self.assertIn(key, release.LAUNCHER_INT)
        self.assertTrue(release.LAUNCHER_INT.startswith('[General]\r\n'))


if __name__ == '__main__':
    unittest.main()
