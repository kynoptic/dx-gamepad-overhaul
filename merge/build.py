"""Build the Transcended + DXController merge for Deus Ex GOTY.

Exports full class source from Transcended's DeusEx.u with Hanfling's HTK
FullBatchExport, applies this folder's patches to Transcended's classes, adds
this folder's new DeusEx classes, takes DXController's classes from this
repository's DXController/Classes, and recompiles DeusEx.u and DXController.u
with UCC. Revision Framework's RF.u and OpenAugTree.u stay as shipped: RF.u
carries UI textures its source never imports, so a source rebuild would drop
them. Writes nothing to the game folder: everything happens under --work.

Usage (Python 3, Windows), from this folder:
    py -X utf8 build.py --game-dir "C:\\Games\\Deus Ex"
        --dxc-release <the extracted DXController-v1.6.1.zip>
        --work <a folder that does not exist yet>

Exit code 0 only when both packages are built, every compile log is free of
errors, and each package's class count matches its expected count.
"""
import argparse
import hashlib
import os
import re
import shutil
import struct
import subprocess
import sys
from typing import NoReturn, Optional, Sequence

import uc_patches
from uscript_extract import class_name_of, parse, read_bytes, read_latin1, script_text

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)
# The upstream DXController commit this repository is based on. The release
# DXController.u that --dxc-release supplies was built from it, so the classes
# this repository changed since then are the ones the release check expects
# to differ.
DXC_COMMIT = 'd219e5a'
# Stock 1112fm IpDrv.u, as Steam and GOG install it. The
# Community Update's IpDrv.u declares BindPort() as bool where stock returns
# int, so stock DeusExLocalLink fails to compile against it. Transcended's
# shipped DeusEx.u was built against the stock IpDrv and runs on the
# Community Update's, so compiling against stock reproduces it.
STOCK_IPDRV_SHA256 = '25D3B94A28A8EECD360C864D8109A2571D6780869DB856FA9A1D6E533F9F1DAC'
# Stock 1112fm DeusEx.u, kept by the Community Update in System\1112fm DeusEx\;
# the reference for DeusExPlayer's native layout check.
STOCK_DEUSEX_SHA256 = '257F5C166739B3D13884A8B8E98A47DDA458B325FA929B3B3B99BE056CB74480'
# Transcended 1.5.6's DeusEx.u as the Community Update 3.4.1 installs it: the
# export base for uc_patches and the binding check's baseline. Once the merge is installed in its place, a
# build without this pin would export the merge and move the baseline with it.
TRANSCENDED_DEUSEX_SHA256 = '1F3FB926BCC5389836B7061905F58D8A477C2DE22E14AE1DD0CC0F043EF3FE61'
TARGETS = ['DeusEx', 'DXController']
# Transcended classes that name TranscendedUI.utx textures unqualified. Those
# names only resolve when the package is loaded, and a .utx can't go on
# EditPackages, so the build loads it from the class itself.
OBJ_LOADS = [('DeusExScopeView.uc', 'TranscendedUI'), ('PersonaScrollAreaWindow.uc', 'TranscendedUI')]


def overlay_split(export_classes_dir: str, overlay_classes_dir: str) -> tuple[list[str], list[str]]:
    """Split an overlay's .uc files into (replacing an exported class, adding a new class)."""
    exported = {f.lower() for f in os.listdir(export_classes_dir) if f.endswith('.uc')}
    files = [f for f in os.listdir(overlay_classes_dir) if f.endswith('.uc')] \
        if os.path.isdir(overlay_classes_dir) else []
    return [f for f in files if f.lower() in exported], [f for f in files if f.lower() not in exported]


def fail(msg: str) -> NoReturn:
    """Print a failure and exit 1."""
    print(f'build: FAIL: {msg}')
    sys.exit(1)


def log(msg: str) -> None:
    """Print one progress line, flushed so it interleaves with UCC's output."""
    print(f'build: {msg}', flush=True)


def sha256(path: str) -> str:
    """Return a file's SHA-256 as uppercase hex."""
    digest = hashlib.sha256()
    with open(path, 'rb') as f:
        for chunk in iter(lambda: f.read(1 << 20), b''):
            digest.update(chunk)
    return digest.hexdigest().upper()


def require_sha256(path: str, expected: str, what: str) -> None:
    """Fail the build unless the file exists and has the pinned hash.

    Args:
        path: The file to check.
        expected: Its pinned SHA-256, uppercase hex.
        what: What the file is, for the failure message.
    """
    if not os.path.isfile(path):
        fail(f'{what} is missing: {path}')
    actual = sha256(path)
    if actual != expected:
        fail(f'{what} at {path} has SHA-256 {actual}, expected {expected}')


def upstream_delta(repo: str, commit: str, rel_dir: str, git: str = 'git') -> tuple[list[str], list[str]]:
    """Return (changed, added): the .uc files in repo/rel_dir that differ from commit or are new there.

    Reads the working tree, so uncommitted edits count. Line endings are ignored.

    Args:
        repo: The clone to read.
        commit: The upstream commit to compare with.
        rel_dir: The classes folder, relative to the repo, with forward slashes.
        git: The git executable.
    """
    def run(*args: str) -> bytes:
        """Run git in the repo and return its stdout; fail the build if it can't run or exits non-zero."""
        try:
            proc = subprocess.run([git, '-C', repo] + list(args), capture_output=True)
        except OSError as ex:
            fail(f'cannot run {git} to compare with upstream: {ex}')
        if proc.returncode != 0:
            fail(f'{git} {" ".join(args)} in {repo} exited {proc.returncode}: '
                 f'{proc.stderr.decode("utf-8", "replace").strip()}')
        return proc.stdout

    run('rev-parse', '--verify', '--quiet', commit + '^{commit}')
    upstream_files = {os.path.basename(line) for line in
                      run('ls-tree', '--name-only', commit, rel_dir + '/').decode('utf-8').splitlines()}
    changed, added = [], []
    folder = os.path.join(repo, *rel_dir.split('/'))
    for class_file in sorted(os.listdir(folder)):
        if not class_file.endswith('.uc'):
            continue
        if class_file not in upstream_files:
            added.append(class_file)
            continue
        upstream_bytes = run('show', f'{commit}:{rel_dir}/{class_file}').replace(b'\r\n', b'\n')
        if read_bytes(os.path.join(folder, class_file)).replace(b'\r\n', b'\n') != upstream_bytes:
            changed.append(class_file)
    return changed, added


def run_ucc(system_dir: str, args: list[str], log_name: str, logs_dir: str,
            stdin_text: str = '') -> tuple[int, str]:
    """Run UCC and keep a copy of UCC.log; returns (exit code, log text).

    Args:
        system_dir: The work folder's System, which holds UCC.exe.
        args: UCC's arguments, such as ['make'].
        log_name: File name for the saved output under logs_dir.
        logs_dir: Where the saved output goes.
        stdin_text: Answers to any prompt UCC raises.
    """
    ucc_log = os.path.join(system_dir, 'UCC.log')
    if os.path.exists(ucc_log):
        os.remove(ucc_log)
    try:
        # A full make takes under a minute here; 30 minutes only catches a hang
        # or a prompt beyond the answers fed on stdin.
        proc = subprocess.run([os.path.join(system_dir, 'UCC.exe')] + args, cwd=system_dir,
                              input=stdin_text, capture_output=True, text=True, encoding='latin-1',
                              timeout=1800)
    except subprocess.TimeoutExpired:
        fail(f'UCC {" ".join(args)} did not finish within 30 minutes; see {ucc_log}')
    text = ''
    if os.path.exists(ucc_log):
        text = read_latin1(ucc_log)
    with open(os.path.join(logs_dir, log_name), 'w', encoding='latin-1') as f:
        f.write(proc.stdout + '\n----- UCC.log -----\n' + text)
    return proc.returncode, proc.stdout + text


# ---------------------------------------------------------------- textures

def bmp8_to_pcx(bmp_path: str, pcx_path: str) -> None:
    """Convert an 8-bit palettized BMP (as HTK exports) to an 8-bit RLE PCX.

    Raises:
        ValueError: The source isn't an uncompressed 8-bit BMP.
    """
    bmp = read_bytes(bmp_path)
    if bmp[:2] != b'BM':
        raise ValueError(f'{bmp_path}: not a BMP')
    pixel_offset = struct.unpack_from('<I', bmp, 10)[0]
    header_size = struct.unpack_from('<I', bmp, 14)[0]
    width, height = struct.unpack_from('<ii', bmp, 18)
    bits_per_pixel = struct.unpack_from('<H', bmp, 28)[0]
    compression = struct.unpack_from('<I', bmp, 30)[0]
    if bits_per_pixel != 8 or compression != 0:
        raise ValueError(f'{bmp_path}: expected 8-bit uncompressed, '
                         f'got {bits_per_pixel}-bit compression {compression}')
    color_count = struct.unpack_from('<I', bmp, 46)[0] or 256
    palette_offset = 14 + header_size
    palette = bytearray(768)
    for index in range(color_count):  # BMP stores BGRA, PCX wants RGB
        blue, green, red = bmp[palette_offset + index * 4: palette_offset + index * 4 + 3]
        palette[index * 3: index * 3 + 3] = bytes((red, green, blue))
    top_down = height < 0  # a negative height marks rows stored top first
    height = abs(height)
    stride = (width + 3) & ~3  # BMP rows are padded to four bytes
    rows = []
    for y in range(height):
        source_y = y if top_down else height - 1 - y
        rows.append(bmp[pixel_offset + source_y * stride: pixel_offset + source_y * stride + width])
    bytes_per_line = width + (width & 1)  # PCX bytes per line must be even
    header = struct.pack('<BBBBHHHHHH48sBBHHHH54s', 10, 5, 1, 8, 0, 0, width - 1, height - 1, 72, 72,
                         bytes(48), 0, 1, bytes_per_line, 1, 0, 0, bytes(54))
    pcx = bytearray(header)
    for row in rows:
        line = row + bytes(bytes_per_line - width)
        pos = 0
        while pos < len(line):
            value = line[pos]
            run = 1
            while pos + run < len(line) and line[pos + run] == value and run < 63:
                run += 1
            # A run, or a lone byte that would read as a run marker, is written as (count, value).
            if run > 1 or value >= 0xC0:
                pcx += bytes((0xC0 | run, value))
            else:
                pcx.append(value)
            pos += run
    pcx.append(0x0C)  # palette marker
    pcx += palette
    with open(pcx_path, 'wb') as f:
        f.write(pcx)


def import_textures(classes_dir: str, export_dir: str, pkg_dir: str, overlay_pkg_dir: str) -> dict[str, int]:
    """Write every '#exec TEXTURE IMPORT NAME=n FILE=Textures\\f.pcx' file.

    A file committed under the overlay package dir at the same relative path
    wins and is copied as-is; otherwise the texture comes from the release
    export's BMP. A texture in neither place fails the build.

    Args:
        classes_dir: The package's assembled classes, whose #exec lines are read.
        export_dir: The release package's export, holding Textures as BMPs.
        pkg_dir: The package's work folder, where the import files are written.
        overlay_pkg_dir: This repository's folder for the package.

    Returns:
        How many files came from each source, keyed 'exported' and 'committed'.
    """
    exported = {}
    for folder, _, files in os.walk(os.path.join(export_dir, 'Textures')):
        for bmp_file in files:
            if bmp_file.lower().endswith('.bmp'):
                texture = bmp_file[:-4]
                if texture.lower() in exported:
                    fail(f'two exported textures are named {texture}; the lookup by name would be ambiguous')
                exported[texture.lower()] = os.path.join(folder, bmp_file)
    import_line = re.compile(r'#exec\s+TEXTURE\s+IMPORT\s+NAME="?(\w+)"?\s+FILE="?([^"\s]+)"?', re.I)
    count = {'exported': 0, 'committed': 0}
    for class_file in os.listdir(classes_dir):
        if not class_file.endswith('.uc'):
            continue
        text = read_latin1(os.path.join(classes_dir, class_file))
        for match in import_line.finditer(text):
            name, rel = match.group(1), match.group(2).replace('\\', os.sep)
            destination = os.path.join(pkg_dir, rel)
            os.makedirs(os.path.dirname(destination), exist_ok=True)
            committed = os.path.join(overlay_pkg_dir, rel)
            if os.path.isfile(committed):
                shutil.copyfile(committed, destination)
                count['committed'] += 1
                continue
            exported_bmp = exported.get(name.lower())
            if exported_bmp is None:
                fail(f'{class_file}: no exported or committed texture for {name} ({rel})')
            if rel.lower().endswith('.pcx'):
                bmp8_to_pcx(exported_bmp, destination)
            else:
                shutil.copyfile(exported_bmp, destination)
            count['exported'] += 1
    return count


# ---------------------------------------------------------------- sources

def copy_uc(src_dir: str, dst_dir: str) -> int:
    """Copy .uc files, converting LF to CRLF for UCC; other bytes pass through unchanged.

    Returns:
        How many files were copied.
    """
    os.makedirs(dst_dir, exist_ok=True)
    copied = 0
    for class_file in os.listdir(src_dir):
        if class_file.endswith('.uc'):
            source = read_bytes(os.path.join(src_dir, class_file))
            with open(os.path.join(dst_dir, class_file), 'wb') as out:
                out.write(source.replace(b'\r\n', b'\n').replace(b'\n', b'\r\n'))
            copied += 1
    return copied


def add_obj_load(uc_path: str, pkg: str) -> None:
    """Insert '#exec OBJ LOAD FILE=<pkg>' after a class declaration, in place."""
    source = read_bytes(uc_path).decode('latin-1')
    declaration = re.search(r'^class\s+\w+\s+(?:extends|expands)\s+[\w.]+[^;]*;\r\n', source, re.I | re.M)
    if not declaration:
        fail(f'{uc_path}: no class declaration to anchor #exec OBJ LOAD on')
    source = (source[:declaration.end()] + f'\r\n#exec OBJ LOAD FILE={pkg}\r\n'
              + source[declaration.end():])
    with open(uc_path, 'wb') as f:
        f.write(source.encode('latin-1'))


def count_classes(pkg_path: str) -> int:
    """Count class exports in a UE1 package by its export table."""
    package = parse(pkg_path)
    return sum(1 for entry in package.exports
               if class_name_of(entry.class_ref, package.imports, package.exports) == 'Class')


def publish(staged: str, out: str, results: Sequence[tuple[str, tuple[bool, list[str]]]]) -> None:
    """Print each (name, (ok, lines)) check result; rename staged to out only when every check passed.

    The install copies from out, so a failed or crashed build must leave none.
    An empty result list fails too: no check ran, so nothing was verified."""
    all_ok = bool(results)
    for name, (ok, lines) in results:
        log(f'{"PASS" if ok else "FAIL"}: {name}')
        for line in lines:
            print('   ', line)
        all_ok = all_ok and ok
    if not all_ok:
        fail(f'verification failed; the unverified packages are in {staged}')
    os.rename(staged, out)
    log(f'done: {out}')


# ---------------------------------------------------------------- main

def main() -> None:
    """Run the whole build: check inputs, export, assemble sources, compile, verify, publish."""
    ap = argparse.ArgumentParser()
    ap.add_argument('--game-dir', required=True)
    ap.add_argument('--dxc-release', required=True)
    ap.add_argument('--work', required=True)
    ap.add_argument('--transcended-deusex',
                    help="Transcended's own DeusEx.u; defaults to the one in Transcended's folder, "
                         "which a hand install replaces with the merge")
    args = ap.parse_args()

    game_system = os.path.join(args.game_dir, 'System')
    transcended_dir = os.path.join(args.game_dir, 'Optional Files', 'Transcended')
    transcended_deusex = args.transcended_deusex or os.path.join(transcended_dir, 'DeusEx.u')
    require_sha256(transcended_deusex, TRANSCENDED_DEUSEX_SHA256,
                   "Transcended's DeusEx.u (after a hand install, pass --transcended-deusex the original kept beside it)")
    for required in (os.path.join(game_system, 'UCC.exe'), os.path.join(game_system, 'HTK.dll'),
                     os.path.join(transcended_dir, 'RF.u'),
                     os.path.join(args.dxc_release, 'DXController.u'), os.path.join(args.dxc_release, 'DeusEx.u')):
        if not os.path.exists(required):
            fail(f'missing input: {required}')
    stock_ipdrv = os.path.join(game_system, '1112fm DeusEx', 'IpDrv.u')
    stock_deusex = os.path.join(game_system, '1112fm DeusEx', 'DeusEx.u')
    require_sha256(stock_ipdrv, STOCK_IPDRV_SHA256, 'stock 1112fm IpDrv.u')
    require_sha256(stock_deusex, STOCK_DEUSEX_SHA256, 'stock 1112fm DeusEx.u')
    # build.py inserts these loads into the exported source; a patch applied
    # after them would be written against the export without the load.
    for class_file, _ in OBJ_LOADS:
        if os.path.exists(os.path.join(uc_patches.PATCHES, class_file + uc_patches.SUFFIX)):
            fail(f'there is a patch for {class_file}; add #exec OBJ LOAD to it and drop it from OBJ_LOADS')
    dxc_classes = os.path.join(ROOT, 'DXController', 'Classes')
    dxc_changed, dxc_added = upstream_delta(ROOT, DXC_COMMIT, 'DXController/Classes')
    new_classes_dir = os.path.join(HERE, 'DeusEx', 'Classes')

    work = os.path.abspath(args.work)
    if os.path.exists(work):
        fail(f'{work} exists; remove it first so stale files cannot leak into the build')
    system = os.path.join(work, 'System')
    deps = os.path.join(work, 'deps')
    logs = os.path.join(work, 'logs')
    export = os.path.join(work, 'export')
    for folder in (deps, logs, export, os.path.join(work, 'Sounds')):
        os.makedirs(folder)

    log('copying the installed System folder')
    shutil.copytree(game_system, system, ignore=shutil.ignore_patterns('*.log'))
    for target in TARGETS:
        installed_package = os.path.join(system, target + '.u')
        if os.path.exists(installed_package):
            os.remove(installed_package)
    # The game loads Transcended's RF.u (its folder is first on the launcher's
    # Paths), not the Community Update's System copy, so compile against it.
    shutil.copyfile(os.path.join(transcended_dir, 'RF.u'), os.path.join(system, 'RF.u'))

    # Transcended's other packages go on Paths; its DeusEx.u must not, or UCC
    # would load it instead of rebuilding.
    # UCC searches System before deps while the game searches Transcended's
    # folder first, so a package in both would compile and run against
    # different copies.
    in_system = {f.lower() for f in os.listdir(system)}
    for f in os.listdir(transcended_dir):
        if f.lower().endswith(('.u', '.utx', '.uax', '.umx')) and f not in ('DeusEx.u', 'RF.u'):
            if f.lower() in in_system:
                fail(f'{f} is in both System and Transcended; compile and runtime would load different copies')
            shutil.copyfile(os.path.join(transcended_dir, f), os.path.join(deps, f))
    # Transcended's DeusEx.u loads "../Sounds/TranscendedSounds.uax" relative to System.
    shutil.copyfile(os.path.join(transcended_dir, 'TranscendedSounds.uax'), os.path.join(work, 'Sounds', 'TranscendedSounds.uax'))

    ini_path = os.path.join(system, 'DeusEx.ini')
    ini = read_latin1(ini_path).replace('\r\n', '\n')
    game_dir = args.game_dir
    paths = ['..\\System\\*.u', '..\\deps\\*.u', '..\\deps\\*.utx', '..\\deps\\*.uax', '..\\deps\\*.umx',
             game_dir + '\\Languages\\GOTYE\\System\\*.u', game_dir + '\\Textures\\*.utx',
             game_dir + '\\Sounds\\*.uax', game_dir + '\\Music\\*.umx']
    # Replace every Paths line, commented or not, with the build's own list at the first one.
    lines, paths_written = [], False
    for line in ini.split('\n'):
        if re.match(r'^;?Paths=', line):
            if not paths_written:
                lines += ['Paths=' + path for path in paths]
                paths_written = True
            continue
        lines.append(line)
    ini = '\n'.join(lines)
    if 'EditPackages=RF\n' not in ini:
        fail('DeusEx.ini has no EditPackages=RF line to anchor the build order on')
    ini = ini.replace('EditPackages=RF\n', 'EditPackages=RF\nEditPackages=DXController\n', 1)
    # Transcended's SecurityBot3 names a TranscendedModels.u texture unqualified
    # (Texture'SecurityBot3Tex3'), which only resolves when the package is
    # already loaded. Listing the prebuilt package ahead of DeusEx makes UCC
    # load it; it imports only Core, Engine and DeusExCharacters.
    if 'EditPackages=DeusEx\n' not in ini:
        fail('DeusEx.ini has no EditPackages=DeusEx line')
    ini = ini.replace('EditPackages=DeusEx\n', 'EditPackages=TranscendedModels\nEditPackages=DeusEx\n', 1)
    with open(ini_path, 'w', encoding='latin-1', newline='\r\n') as f:
        f.write(ini)

    def export_pkg(name: str, src_path: str, extra: Optional[list[str]] = None) -> int:
        """Place one package in System, FullBatchExport it, then remove it again.

        Args:
            name: The package's name, without '.u'.
            src_path: The file to export; it can be a backup copy under another name.
            extra: Packages the export needs loaded beside it.

        Returns:
            How many classes were exported.
        """
        # Placed under its package name: the source can be a .bak copy.
        placed = [os.path.join(system, name + '.u')]
        shutil.copyfile(src_path, placed[0])
        for dependency in extra or []:
            placed_dependency = os.path.join(system, os.path.basename(dependency))
            shutil.copyfile(dependency, placed_dependency)
            placed.append(placed_dependency)
        out_rel = '..\\export\\' + name
        code, _ = run_ucc(system, ['HTK.FullBatchExport', name + '.u', out_rel],
                          f'export-{name}.log', logs)
        for placed_file in placed:
            os.remove(placed_file)
        classes_dir = os.path.join(export, name, 'Classes')
        class_count = len([f for f in os.listdir(classes_dir) if f.endswith('.uc')]) \
            if os.path.isdir(classes_dir) else 0
        if code != 0 or class_count == 0:
            fail(f'export of {name} failed (exit {code}, {class_count} classes); see logs\\export-{name}.log')
        log(f'exported {name}: {class_count} classes')
        return class_count

    export_pkg('DeusEx', transcended_deusex)
    # DXController.u loads against the release DeusEx.u it was built with; the
    # export only supplies its textures, the classes come from the source tree.
    export_pkg('DXController', os.path.join(args.dxc_release, 'DXController.u'),
               extra=[os.path.join(args.dxc_release, 'DeusEx.u')])

    log('assembling package sources')
    export_deusex_classes = os.path.join(export, 'DeusEx', 'Classes')
    work_deusex_classes = os.path.join(work, 'DeusEx', 'Classes')
    copy_uc(export_deusex_classes, work_deusex_classes)
    for class_file, pkg in OBJ_LOADS:
        add_obj_load(os.path.join(work_deusex_classes, class_file), pkg)
        log(f'added #exec OBJ LOAD FILE={pkg} to {class_file}')
    try:
        patched = uc_patches.apply_all(export_deusex_classes)
    except uc_patches.PatchError as ex:
        fail(str(ex))
    for class_file, patched_text in patched.items():
        with open(os.path.join(work_deusex_classes, class_file), 'wb') as patched_file:
            patched_file.write(patched_text.replace('\n', '\r\n').encode('latin-1'))
    log(f'patched {len(patched)} Transcended class(es)')
    # merge/DeusEx/Classes holds only classes of our own; an edit to a
    # Transcended class goes in a patch, so a whole copy here is refused.
    replaces, new_classes = overlay_split(export_deusex_classes, new_classes_dir)
    if replaces:
        fail(f'merge/DeusEx/Classes replaces exported class(es) {replaces}; save them as patches with uc_patches.py')
    new_class_count = copy_uc(new_classes_dir, work_deusex_classes)
    log(f'added {new_class_count} new DeusEx class(es)')
    copy_uc(dxc_classes, os.path.join(work, 'DXController', 'Classes'))
    log(f'DXController: {len(dxc_changed)} class(es) changed and {len(dxc_added)} added since {DXC_COMMIT}')
    textures = import_textures(os.path.join(work, 'DXController', 'Classes'), os.path.join(export, 'DXController'),
                               os.path.join(work, 'DXController'), os.path.join(ROOT, 'DXController'))
    log(f'DXController: wrote {textures["exported"]} exported and {textures["committed"]} '
        f'committed texture import file(s)')

    # Each rebuilt package keeps the exported package's classes plus any class
    # this repository adds; the release export is DXController's baseline.
    added = {'DeusEx': new_classes, 'DXController': dxc_added}
    expected = {target: len([f for f in os.listdir(os.path.join(export, target, 'Classes')) if f.endswith('.uc')])
                + len(added[target]) for target in TARGETS}
    for target in TARGETS:
        if added[target]:
            log(f'{target}: adds {len(added[target])} class(es): {added[target]}')

    shutil.copyfile(stock_ipdrv, os.path.join(system, 'IpDrv.u'))
    log('compiling against the stock IpDrv.u')

    # A pass builds the packages whose dependencies exist, so it takes more than one.
    for make_pass in range(1, 6):
        missing = [target for target in TARGETS if not os.path.exists(os.path.join(system, target + '.u'))]
        if not missing:
            break
        code, text = run_ucc(system, ['make'], f'make-pass{make_pass}.log', logs, stdin_text='n\n' * 20)
        built = [target for target in missing if os.path.exists(os.path.join(system, target + '.u'))]
        log(f'make pass {make_pass}: exit {code}, built {built or "nothing"}')
        # Success needs UCC's own clean summary. Error lines are printed either
        # way; "Failed to load" for a package this pass is about to build is
        # UCC checking whether it already exists, so it isn't reported.
        expected_miss = tuple(f"'{prefix}{name}.u'" for name in missing
                              for prefix in ('', '..\\SystemConform\\'))
        problems = [line for line in text.splitlines()
                    if re.search(r'\bError\b|Warning|Critical|Failed', line)
                    and not line.rstrip().endswith(expected_miss)
                    and 'Success - 0 Errors, 0 Warnings' not in line]
        for problem in problems[:20]:
            print('   ', problem)
        if not re.search(r'Success - 0 Errors, 0 Warnings', text) or problems:
            fail(f'make pass {make_pass} did not report a clean compile; see logs\\make-pass{make_pass}.log')
        if not built:
            fail(f'make pass {make_pass} built nothing; still missing {missing}')
    missing = [target for target in TARGETS if not os.path.exists(os.path.join(system, target + '.u'))]
    if missing:
        fail(f'packages still missing after 5 passes: {missing}')

    # Packages wait in out.unverified until every check passes; publish() renames it to out.
    out = os.path.join(work, 'out')
    staged = os.path.join(work, 'out.unverified')
    os.makedirs(staged)
    counts_match = True
    for target in TARGETS:
        built_package = os.path.join(system, target + '.u')
        shutil.copyfile(built_package, os.path.join(staged, target + '.u'))
        class_count = count_classes(built_package)
        status = 'OK' if class_count == expected[target] else f'MISMATCH (expected {expected[target]})'
        counts_match = counts_match and class_count == expected[target]
        log(f'{target}.u  {os.path.getsize(built_package):>10} bytes  {class_count} classes  {status}  '
            f'{sha256(built_package)}')
    if not counts_match:
        fail('class counts do not match')

    log('verifying')
    import verify
    overlay_files = sorted(patched) + sorted(new_classes)
    for target in TARGETS:
        code, _ = run_ucc(system, ['HTK.FullBatchExport', target + '.u', '..\\reexport\\' + target], f'reexport-{target}.log', logs)
        if code != 0:
            fail(f're-export of {target}.u failed; see logs\\reexport-{target}.log')
    checks = [
        ('DeusEx.u re-exports to the source it was compiled from',
         verify.compare_trees(os.path.join(work, 'DeusEx', 'Classes'), os.path.join(work, 'reexport', 'DeusEx', 'Classes'))),
        ('DXController.u matches the release except the classes this repository changed',
         verify.compare_trees(os.path.join(export, 'DXController', 'Classes'),
                              os.path.join(work, 'reexport', 'DXController', 'Classes'),
                              expect_code_diff=dxc_changed,
                              allow_new=added['DXController'])),
        ('untouched Transcended classes bind to the same objects',
         verify.compare_bindings(transcended_deusex, os.path.join(staged, 'DeusEx.u'),
                                 [f[:-3] for f in overlay_files],
                                 '\n'.join(read_latin1(os.path.join(work_deusex_classes, f)) for f in overlay_files))),
        ('every DeusEx import in packages and maps resolves',
         verify.resolve_imports(os.path.join(staged, 'DeusEx.u'), 'DeusEx',
                                [game_system, transcended_dir, os.path.join(args.game_dir, 'Maps'),
                                 os.path.join(args.game_dir, 'Languages', 'GOTYE', 'System'),
                                 os.path.join(args.game_dir, 'Languages', 'Confix', 'System'),
                                 os.path.join(staged, 'DXController.u')])),
    ]
    # DeusExPlayer is native: vars the stock DeusEx.dll doesn't know must follow every stock var.
    stock_uc = os.path.join(work, 'stock-DeusExPlayer.uc')
    with open(stock_uc, 'w', encoding='latin-1') as f:
        f.write(script_text(stock_deusex, 'DeusExPlayer'))
    checks.append(('DeusExPlayer keeps the native layout',
                   verify.native_layout(stock_uc, os.path.join(export_deusex_classes, 'DeusExPlayer.uc'),
                                        os.path.join(work_deusex_classes, 'DeusExPlayer.uc'))))
    publish(staged, out, checks)


if __name__ == '__main__':
    main()
