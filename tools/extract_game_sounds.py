"""Copy Deus Ex's sound effects out of its packages as .wav files, reading the packages only.

A Deus Ex sound is a Sound object inside an Unreal Engine 1 package
(System\\DeusExSounds.u, Sounds\\Ambient.uax and so on) whose data is a whole
RIFF wave file. This reads each package's name, import and export tables,
finds the exports whose class is Sound, and writes the wave inside each one as
<Package>.<Group>.<Name>.wav, the name the game's scripts use for it
(Sound'DeusExSounds.Weapons.PistolFire'). A sound stored as MP3 has no RIFF
wave and is skipped; DeusExSounds holds one, UserInterface.Menu_SpeechTest.

The output is the game's own audio, so it stays on this machine: never commit
it. build_pad_sounds.py picks the pad-speaker sounds out of it.

Usage:
    py -X utf8 extract_game_sounds.py --game "<Deus Ex folder>" --out <folder> [--package DeusExSounds ...]
"""

import argparse
import os
import struct
import sys
from typing import TypedDict

PACKAGE_TAG = 0x9E2A83C1
# Where the game keeps the packages that hold sounds, relative to its folder.
DEFAULT_PACKAGES = [os.path.join('System', 'DeusExSounds.u'), os.path.join('Sounds', 'Ambient.uax'),
                    os.path.join('Sounds', 'MoverSFX.uax')]


# Rows of a package's import and export tables. The key 'class' is a Python
# keyword, so both use TypedDict's functional form. 'outer' is an object
# reference to the enclosing object, 0 at the package root. An export's 'class'
# is an object reference too: negative is an import, positive an export, 0 a Class.
ImportRow = TypedDict('ImportRow', {'class': str, 'class_package': str, 'outer': int, 'name': str})
ExportRow = TypedDict('ExportRow', {'class': int, 'outer': int, 'name': str, 'size': int, 'offset': int})


class Reader:
    """A cursor over package bytes; each read returns a little-endian value and moves `pos` past it."""

    def __init__(self, data: bytes, pos: int = 0) -> None:
        self.data = data
        self.pos = pos

    def u8(self) -> int:
        """Read one byte."""
        self.pos += 1
        return self.data[self.pos - 1]

    def u16(self) -> int:
        """Read an unsigned 16-bit integer."""
        self.pos += 2
        return struct.unpack_from('<H', self.data, self.pos - 2)[0]

    def i32(self) -> int:
        """Read a signed 32-bit integer."""
        self.pos += 4
        return struct.unpack_from('<i', self.data, self.pos - 4)[0]

    def u32(self) -> int:
        """Read an unsigned 32-bit integer."""
        self.pos += 4
        return struct.unpack_from('<I', self.data, self.pos - 4)[0]

    def index(self) -> int:
        """Unreal's compact index: sign and six bits, then seven bits per byte while the top bit is set."""
        byte = self.u8()
        negative, value, more, shift = byte & 0x80, byte & 0x3F, byte & 0x40, 6
        while more:
            byte = self.u8()
            value |= (byte & 0x7F) << shift
            more, shift = byte & 0x80, shift + 7
        return -value if negative else value


def read_package(data: bytes) -> tuple[list[str], list[ImportRow], list[ExportRow]]:
    """(names, imports, exports) of a UE1 package; raises ValueError on anything else."""
    r = Reader(data)
    if r.u32() != PACKAGE_TAG:
        raise ValueError('not an Unreal package')
    version = r.u16()
    r.u16()  # licensee version
    r.u32()  # package flags
    name_count, name_offset = r.u32(), r.u32()
    export_count, export_offset = r.u32(), r.u32()
    import_count, import_offset = r.u32(), r.u32()

    names = []
    r.pos = name_offset
    for _ in range(name_count):
        if version >= 64:
            length = r.index()
            raw = data[r.pos:r.pos + length]
            r.pos += length
        else:
            end = data.index(b'\0', r.pos)
            raw, r.pos = data[r.pos:end + 1], end + 1
        names.append(raw.rstrip(b'\0').decode('latin-1'))
        r.u32()  # name flags

    imports: list[ImportRow] = []
    r.pos = import_offset
    for _ in range(import_count):
        class_package, class_name = names[r.index()], names[r.index()]
        outer = r.i32()
        imports.append({'class': class_name, 'class_package': class_package, 'outer': outer, 'name': names[r.index()]})

    exports: list[ExportRow] = []
    r.pos = export_offset
    for _ in range(export_count):
        cls = r.index()
        r.index()  # super
        outer = r.i32()
        name = names[r.index()]
        r.u32()  # object flags
        size = r.index()
        offset = r.index() if size > 0 else 0
        exports.append({'class': cls, 'outer': outer, 'name': name, 'size': size, 'offset': offset})
    return names, imports, exports


def object_name(ref: int, imports: list[ImportRow], exports: list[ExportRow]) -> str:
    """Name the object a reference points at: an import when negative, an export when positive, 'Class' when zero."""
    if ref < 0:
        return imports[-ref - 1]['name']
    if ref > 0:
        return exports[ref - 1]['name']
    return 'Class'


def object_path(export: ExportRow, exports: list[ExportRow]) -> str:
    """Group.Name of an export: its outer exports' names, outermost first."""
    parts, outer = [export['name']], export['outer']
    while outer > 0:
        parts.append(exports[outer - 1]['name'])
        outer = exports[outer - 1]['outer']
    return '.'.join(reversed(parts))


def sounds_in(data: bytes) -> list[tuple[str, bytes]]:
    """[(Group.Name, wave bytes)] for every Sound export whose data holds a RIFF wave."""
    _, imports, exports = read_package(data)
    sounds = []
    for export in exports:
        if export['size'] <= 0 or object_name(export['class'], imports, exports) != 'Sound':
            continue
        # The Sound object's own properties come first; the wave starts at its RIFF tag.
        object_bytes = data[export['offset']:export['offset'] + export['size']]
        start = object_bytes.find(b'RIFF')
        if start < 0 or start + 8 > len(object_bytes):
            continue
        # A RIFF header's size field leaves out its own eight bytes.
        wave_length = struct.unpack_from('<I', object_bytes, start + 4)[0] + 8
        wave = bytes(object_bytes[start:start + min(wave_length, len(object_bytes) - start)])
        sounds.append((object_path(export, exports), wave))
    return sounds


def is_inside(folder: str, parent: str) -> bool:
    """Whether folder is parent or lies under it. Folders on different drives never are."""
    folder, parent = os.path.abspath(folder), os.path.abspath(parent)
    try:
        return os.path.commonpath([folder, parent]) == parent
    except ValueError:  # no common path: different drives
        return False


def main(argv: list[str]) -> int:
    """Extract the sounds; return 0 when any were written, 1 when none, 2 on a bad output folder."""
    ap = argparse.ArgumentParser(description='Copy Deus Ex sound effects out of their packages as .wav files.')
    ap.add_argument('--game', required=True, help='the Deus Ex folder (read only)')
    ap.add_argument('--out', required=True, help='folder for the .wav files; must be outside the game folder')
    ap.add_argument('--package', action='append', help='a package path relative to the game folder; repeatable')
    args = ap.parse_args(argv[1:])

    game, out = os.path.abspath(args.game), os.path.abspath(args.out)
    if is_inside(out, game):
        print('The output folder is inside the game folder; pick one outside it.')
        return 2
    os.makedirs(out, exist_ok=True)
    total = 0
    for rel in args.package or DEFAULT_PACKAGES:
        path = os.path.join(game, rel)
        package = os.path.splitext(os.path.basename(path))[0]
        with open(path, 'rb') as f:
            data = f.read()
        found = sounds_in(data)
        for name, wav in found:
            with open(os.path.join(out, '%s.%s.wav' % (package, name)), 'wb') as f:
                f.write(wav)
        print('%s: %d sounds' % (rel, len(found)))
        total += len(found)
    print('%d sounds written to %s' % (total, out))
    return 0 if total else 1


if __name__ == '__main__':
    sys.exit(main(sys.argv))
