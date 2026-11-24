"""Extract UnrealScript source (ScriptText TextBuffers) from a UE1 package.

Usage: python uscript_extract.py <package.u> <outdir>
Writes <outdir>/<Class>.uc for every class whose ScriptText survives.
"""
import os
import struct
import sys
from typing import Iterator, NamedTuple, Union

PACKAGE_TAG = 0x9E2A83C1


class ImportEntry(NamedTuple):
    """One row of a package's import table."""
    class_name: str
    outer: int  # object reference of the enclosing object; 0 at the package root
    name: str


class ExportEntry(NamedTuple):
    """One row of a package's export table."""
    class_ref: int  # object reference: negative is an import, positive an export, 0 a Class
    outer: int
    name: str
    size: int
    offset: int


class Package(NamedTuple):
    """A parsed UE1 package: its raw bytes, file version and three tables."""
    data: bytes
    version: int
    names: list[str]
    imports: list[ImportEntry]
    exports: list[ExportEntry]


def read_bytes(path: str) -> bytes:
    """Return a file's whole content."""
    with open(path, 'rb') as f:
        return f.read()


def read_latin1(path: str) -> str:
    """Read text byte-for-byte: UE1 sources and logs are single-byte, and latin-1 round-trips every byte."""
    return read_bytes(path).decode('latin-1')


class Reader:
    """A cursor over package bytes; each read returns a value and moves `pos` past it."""

    def __init__(self, data: bytes, pos: int = 0) -> None:
        self.data = data
        self.pos = pos

    def i32(self) -> int:
        """Read a little-endian signed 32-bit integer."""
        value = struct.unpack_from('<i', self.data, self.pos)[0]
        self.pos += 4
        return value

    def u8(self) -> int:
        """Read one byte."""
        value = self.data[self.pos]
        self.pos += 1
        return value

    def compact_index(self) -> int:
        """Read Unreal's FCompactIndex: a sign bit and six bits, then seven bits per
        byte for as long as the continuation bit is set."""
        first = self.u8()
        negative = first & 0x80
        value = first & 0x3F
        if first & 0x40:
            shift = 6
            while True:
                byte = self.u8()
                value |= (byte & 0x7F) << shift
                shift += 7
                if not byte & 0x80:
                    break
        return -value if negative else value


def parse(path: str) -> Package:
    """Read a UE1 package's name, import and export tables.

    Raises:
        ValueError: The file doesn't start with the Unreal package tag.
    """
    data = read_bytes(path)
    reader = Reader(data)
    if reader.i32() & 0xFFFFFFFF != PACKAGE_TAG:
        raise ValueError(f'{path}: not a UE package')
    version = struct.unpack_from('<H', data, 4)[0]
    reader.pos = 8
    reader.i32()  # package flags
    name_count, name_offset = reader.i32(), reader.i32()
    export_count, export_offset = reader.i32(), reader.i32()
    import_count, import_offset = reader.i32(), reader.i32()

    names = []
    reader.pos = name_offset
    for _ in range(name_count):
        if version >= 64:
            length = reader.compact_index()
            raw_name = data[reader.pos:reader.pos + length].rstrip(b'\0')
            reader.pos += length
        else:
            end = data.index(b'\0', reader.pos)
            raw_name = data[reader.pos:end]
            reader.pos = end + 1
        reader.i32()  # name flags
        names.append(raw_name.decode('latin-1'))

    imports = []
    reader.pos = import_offset
    for _ in range(import_count):
        reader.compact_index()  # class package
        class_name_index = reader.compact_index()
        outer = reader.i32()
        name_index = reader.compact_index()
        imports.append(ImportEntry(names[class_name_index], outer, names[name_index]))

    exports = []
    reader.pos = export_offset
    for _ in range(export_count):
        class_ref = reader.compact_index()
        reader.compact_index()  # super
        outer = reader.i32()
        name_index = reader.compact_index()
        reader.i32()  # object flags
        size = reader.compact_index()
        offset = reader.compact_index() if size > 0 else 0
        exports.append(ExportEntry(class_ref, outer, names[name_index], size, offset))
    return Package(data, version, names, imports, exports)


def class_name_of(ref: int, imports: list[ImportEntry], exports: list[ExportEntry]) -> str:
    """Name the class an object reference points at: an import when negative, an
    export when positive, and 'Class' when zero."""
    if ref < 0:
        return imports[-ref - 1].name
    if ref > 0:
        return exports[ref - 1].name
    return 'Class'


def read_text_buffer(data: bytes, offset: int, none_index: int) -> str:
    """Decode a TextBuffer export: an empty tagged property list, Pos, Top, then the text."""
    reader = Reader(data, offset)
    if reader.compact_index() != none_index:
        raise ValueError('unexpected property on TextBuffer')
    reader.i32()  # Pos
    reader.i32()  # Top
    length = reader.compact_index()
    if length < 0:  # a negative length marks UTF-16 text
        text = data[reader.pos:reader.pos + (-length) * 2].decode('utf-16le')
    else:
        text = data[reader.pos:reader.pos + length].decode('latin-1')
    return text.rstrip('\0')


def script_texts(package_path: str) -> Iterator[tuple[str, Union[str, Exception]]]:
    """Yield (class name, ScriptText or exception) for every ScriptText in a package."""
    package = parse(package_path)
    none_index = package.names.index('None')
    for entry in package.exports:
        if entry.name != 'ScriptText':
            continue
        if class_name_of(entry.class_ref, package.imports, package.exports) != 'TextBuffer':
            continue
        owner = package.exports[entry.outer - 1].name if entry.outer > 0 else '?'
        try:
            yield owner, read_text_buffer(package.data, entry.offset, none_index)
        except Exception as ex:  # noqa: BLE001 - the caller reports per class
            yield owner, ex


def script_text(package_path: str, class_name: str) -> str:
    """Return one class's ScriptText (no defaultproperties) from a package.

    Raises:
        KeyError: The package has no ScriptText for that class.
    """
    for owner, text in script_texts(package_path):
        if owner.lower() == class_name.lower():
            if isinstance(text, Exception):
                raise text
            return text
    raise KeyError(f'{class_name} has no ScriptText in {package_path}')


def main() -> None:
    """Write every class's ScriptText from the package named on the command line."""
    package_path, out_dir = sys.argv[1], sys.argv[2]
    package = parse(package_path)
    os.makedirs(out_dir, exist_ok=True)
    classes = [entry for entry in package.exports
               if class_name_of(entry.class_ref, package.imports, package.exports) == 'Class']
    written = failed = 0
    for owner, text in script_texts(package_path):
        if isinstance(text, Exception):
            failed += 1
            print('fail', owner, text)
            continue
        with open(os.path.join(out_dir, owner + '.uc'), 'w', encoding='utf-8', newline='') as f:
            f.write(text)
        written += 1
    print(f'{os.path.basename(package_path)}: version {package.version}, classes {len(classes)}, '
          f'ScriptText written {written}, failed {failed}')


if __name__ == '__main__':
    main()
