"""Post-build checks for the controller merge; build.py runs them after compiling.

Each check returns (ok, report lines). None of them needs the game to run.
"""
import os
import re
from typing import Iterable, Sequence, Union

from uscript_extract import ExportEntry, ImportEntry, parse, class_name_of, read_bytes, read_latin1

# What every check returns: whether it passed, and the lines to print under it.
CheckResult = tuple[bool, list[str]]


# ---------------------------------------------------------------- round trip

def _split_uc(path: str) -> tuple[str, str]:
    """Split a class file into (code, defaultproperties block), with LF line endings."""
    text = read_bytes(path).decode('latin-1').replace('\r\n', '\n')
    defaults_at = text.lower().find('\ndefaultproperties')
    return (text, '') if defaults_at < 0 else (text[:defaults_at], text[defaults_at:])


def _norm_defaults(defaults: str) -> list[str]:
    """Return a defaultproperties block's non-empty lines in a comparable form.

    UnrealScript names are case-insensitive and the exporter prints a name in
    the casing its package's name table stored first, so identifiers are
    lowercased; double-quoted strings keep their case.
    """
    normalized = []
    for line in defaults.split('\n'):
        parts = re.split(r'("(?:[^"\\]|\\.)*")', line.strip())
        folded = ''.join(part if part.startswith('"') else part.lower() for part in parts)
        if folded:
            normalized.append(folded)
    return normalized


def compare_trees(first_dir: str, second_dir: str, expect_code_diff: Iterable[str] = (),
                  allow_new: Iterable[str] = ()) -> CheckResult:
    """Compare two folders of exported classes.

    Code must match exactly and defaults case-insensitively, except the code of
    the classes in expect_code_diff, which must differ. Classes in allow_new
    may exist only in second_dir (the overlay adds them); every other class
    must exist in both.
    """
    first = {f for f in os.listdir(first_dir) if f.endswith('.uc')}
    second = {f for f in os.listdir(second_dir) if f.endswith('.uc')}
    new = {f.lower() for f in allow_new}
    added = {f for f in second - first if f.lower() in new}
    missing_new = sorted(new - {f.lower() for f in second})
    second = second - added
    code_diff, defaults_diff = [], []
    for class_file in sorted(first & second):
        first_code, first_defaults = _split_uc(os.path.join(first_dir, class_file))
        second_code, second_defaults = _split_uc(os.path.join(second_dir, class_file))
        if first_code.rstrip() != second_code.rstrip():
            code_diff.append(class_file)
        if _norm_defaults(first_defaults) != _norm_defaults(second_defaults):
            defaults_diff.append(class_file)
    expect = set(expect_code_diff)
    unexpected = sorted(set(code_diff) - expect)
    unchanged = sorted(expect - set(code_diff))
    ok = (bool(first) and first == second and not unexpected and not unchanged
          and not defaults_diff and not missing_new)
    lines = [f'{len(first)} vs {len(second)} classes (+{len(added)} added by the overlay, missing {missing_new}); '
             f'only in first {sorted(first - second)[:5]}; only in second {sorted(second - first)[:5]}',
             f'code differs in {len(code_diff)} (unexpected {unexpected[:10]}, expected but unchanged {unchanged})',
             f'defaults differ in {len(defaults_diff)} {defaults_diff[:10]}']
    return ok, lines


# ---------------------------------------------------------------- imports

def _outer_chain(table: Sequence[Union[ImportEntry, ExportEntry]], ref: int, path: str) -> list[str]:
    """Object names from the package root down to one table entry.

    Args:
        table: The import or export table the reference points into.
        ref: A 1-based object reference: positive into the export table,
            negative into the import table.
        path: The package's path, used only in the error message.

    Raises:
        ValueError: The outer chain loops, which only a malformed package does.
    """
    sign = 1 if ref > 0 else -1
    start, parts, seen = ref, [], set()
    while ref * sign > 0:
        if ref in seen:
            raise ValueError(f'{os.path.basename(path)}: {"export" if sign > 0 else "import"} '
                             f'{abs(start)} has a cyclic outer chain')
        seen.add(ref)
        entry = table[abs(ref) - 1]
        parts.append(entry.name)
        ref = entry.outer
    return parts[::-1]


def _export_paths(package_path: str) -> dict[str, str]:
    """Map each export's lowercased dotted path to its lowercased class name."""
    package = parse(package_path)
    return {'.'.join(_outer_chain(package.exports, index + 1, package_path)).lower():
            class_name_of(entry.class_ref, package.imports, package.exports).lower()
            for index, entry in enumerate(package.exports)}


def resolve_imports(target: str, package_name: str, scan: Iterable[str]) -> CheckResult:
    """Every object another package imports from package_name must exist, with its class, in target.

    Args:
        target: The rebuilt package to resolve against.
        package_name: The package's name as importers spell it, such as 'DeusEx'.
        scan: Folders of packages and maps, or single files, to read imports from.
    """
    target_exports = _export_paths(target)
    files, unreadable, missing = [], [], []
    reference_count = importer_count = 0
    for location in scan:
        if os.path.isdir(location):
            files += [os.path.join(location, f) for f in sorted(os.listdir(location))
                      if f.lower().endswith(('.u', '.dx', '.utx', '.uax', '.umx'))]
        elif os.path.isfile(location):
            files.append(location)
    for importer in files:
        importer_name = os.path.basename(importer)
        if importer_name.lower() == package_name.lower() + '.u':
            continue
        try:
            imports = parse(importer).imports
            chains = [_outer_chain(imports, -(index + 1), importer) for index in range(len(imports))]
        except Exception as ex:  # noqa: BLE001 - a file the parser can't read is reported, not fatal
            unreadable.append(f'{importer_name} ({ex.__class__.__name__}: {ex})')
            continue
        references_here = 0
        for entry, parts in zip(imports, chains):
            if len(parts) < 2 or parts[0].lower() != package_name.lower():
                continue
            references_here += 1
            found_class = target_exports.get('.'.join(part.lower() for part in parts[1:]))
            if found_class is None:
                missing.append(f'{importer_name}: {".".join(parts)} ({entry.class_name}) missing')
            elif found_class != entry.class_name.lower():
                missing.append(f'{importer_name}: {".".join(parts)} is {found_class}, '
                               f'imported as {entry.class_name}')
        if references_here:
            importer_count += 1
            reference_count += references_here
    # A file the parser can't read was never checked, so it fails the check
    # rather than passing silently (e.g. a 0-byte map shipped by mistake).
    ok = reference_count > 0 and not missing and not unreadable
    lines = [f'scanned {len(files)} files; {importer_count} import from {package_name}; '
             f'{reference_count} references; '
             f'{len(missing)} unresolved; {len(unreadable)} unreadable {unreadable[:5]}'] + missing[:20]
    return ok, lines


# ---------------------------------------------------------------- bindings

def _tables(path: str) -> tuple[set[str], set[str]]:
    """Return a package's (imports, exports), each as a set of 'dotted.path (class)' strings."""
    package = parse(path)
    imports = {f'{".".join(_outer_chain(package.imports, -(index + 1), path)).lower()} '
               f'({entry.class_name.lower()})'
               for index, entry in enumerate(package.imports)}
    exports = {f'{".".join(_outer_chain(package.exports, index + 1, path)).lower()} '
               f'({class_name_of(entry.class_ref, package.imports, package.exports).lower()})'
               for index, entry in enumerate(package.exports)}
    return imports, exports


# Comments and string literals, in one alternation so a marker inside one doesn't
# start another. A quoted name preceded by a word character is an object literal
# (Texture'Pkg.Obj') and stays: it names the object it binds to. The spaced
# spelling class 'Pkg.Obj' is blanked like case 'Name', since telling them apart
# needs a keyword list; an import named only that way fails the check (closed).
_UC_NOISE = re.compile(r'//[^\n]*|/\*.*?\*/|"(?:[^"\\\n]|\\.)*"|(?<!\w)\'[^\'\n]*\'', re.S)


def _strip_uc(text: str) -> str:
    """UnrealScript source with comments and string and name literals blanked to a space."""
    return _UC_NOISE.sub(lambda m: '\n' if '\n' in m.group(0) else ' ', text)


def compare_bindings(original: str, rebuilt: str, overlay_classes: Iterable[str],
                     overlay_text: str) -> CheckResult:
    """Check that the rebuilt package binds names to the same objects as the original.

    Classes outside the overlay must export the same objects as the original
    package, no original import may disappear, and every added import must be
    named in the overlay source. The import tables are package-wide, so a name
    in an untouched class that bound to a new object while another class still
    imports the old one shows up only as an added import; requiring the overlay
    to name it catches that.

    Args:
        original: Path of the package the build started from.
        rebuilt: Path of the package the build produced.
        overlay_classes: Names of the classes this repository changes or adds.
        overlay_text: Those classes' source, joined.
    """
    original_imports, original_exports = _tables(original)
    rebuilt_imports, rebuilt_exports = _tables(rebuilt)
    overlay = {name.lower() for name in overlay_classes}
    removed = sorted(original_imports - rebuilt_imports)
    added = sorted(rebuilt_imports - original_imports)
    code = _strip_uc(overlay_text)
    # An entry reads 'pkg.group.name (class)'; the overlay must mention its last name.
    unexplained = [entry for entry in added
                   if not re.search(r'\b' + re.escape(entry.split(' ')[0].split('.')[-1]) + r'\b', code, re.I)]
    changed_exports = sorted((original_exports - rebuilt_exports) | (rebuilt_exports - original_exports))
    outside = [entry for entry in changed_exports if entry.split(' ')[0].split('.')[0] not in overlay]
    ok = bool(original_imports) and not removed and not unexplained and not outside
    lines = [f'imports {len(original_imports)} -> {len(rebuilt_imports)}: removed {len(removed)}, '
             f'added {added[:10]}, '
             f'not named in the overlay {len(unexplained)} {unexplained[:10]}',
             f'exports {len(original_exports)} -> {len(rebuilt_exports)}: '
             f'differences outside overlay classes {len(outside)} {outside[:10]}']
    return ok, lines


# ---------------------------------------------------------------- native layout

def _vars(path: str) -> list[str]:
    """Names declared by top-level var statements before defaultproperties, in order."""
    text = _strip_uc(read_latin1(path).replace('\r\n', '\n'))
    text = re.sub(r'(?m)^[ \t]*#.*$', '', text)  # an #exec directive ends at its line, not at ';'
    defaults = re.search(r'(?im)^\s*defaultproperties\b', text)
    if defaults:
        text = text[:defaults.start()]
    statements, current, depth = [], [], 0
    for char in text:
        current.append(char)
        if char == '{':
            depth += 1
        elif char == '}':
            depth -= 1
            # A function, state, struct or replication body ends its statement at the
            # brace; an inline var struct or enum body runs on to the name and ';'.
            if depth == 0 and not re.match(r'\s*var\b', ''.join(current), re.I):
                statements.append(''.join(current))
                current = []
        elif char == ';' and depth == 0:
            statements.append(''.join(current[:-1]))
            current = []
    names = []
    for statement in statements:
        if not re.match(r'\s*var\b', statement, re.I):
            continue
        declaration = statement.strip()[3:]
        # Drop bodies, type arguments, group and config parentheses, and array sizes, so
        # what remains is modifiers, a type and a comma list of names.
        for nested in (r'\{[^{}]*\}', r'<[^<>]*>', r'\([^()]*\)', r'\[[^\]]*\]'):
            previous = None
            while previous != declaration:
                previous, declaration = declaration, re.sub(nested, ' ', declaration)
        names += [segment.split()[-1] for segment in declaration.split(',') if segment.split()]
    return names


def native_layout(stock_uc: str, upstream_uc: str, merged_uc: str) -> CheckResult:
    """Check a native class's variable layout against the C++ side's expectations.

    Script vars the C++ side doesn't know must follow every stock var, and
    stock and upstream vars must keep their order.

    Args:
        stock_uc: The class as the stock game declares it, which the DLL was built against.
        upstream_uc: The class as the package being patched declares it.
        merged_uc: The class as this build compiles it.
    """
    stock, upstream, merged = _vars(stock_uc), _vars(upstream_uc), _vars(merged_uc)
    added = [name for name in merged if name not in set(upstream)]
    all_stock_present = bool(stock) and all(name in merged for name in stock)
    last_stock = max(merged.index(name) for name in stock) if all_stock_present else -1
    added_after_stock = last_stock >= 0 and all(merged.index(name) > last_stock for name in added)
    stock_order_kept = [name for name in merged if name in set(stock)] == stock
    upstream_order_kept = [name for name in merged if name in set(upstream)] == upstream
    ok = bool(stock) and added_after_stock and stock_order_kept and upstream_order_kept
    lines = [f'{len(stock)} stock, {len(upstream)} upstream, {len(merged)} merged vars; '
             f'{len(added)} added after last stock var: {added_after_stock}; '
             f'stock order kept: {stock_order_kept}; upstream order kept: {upstream_order_kept}']
    return ok, lines
