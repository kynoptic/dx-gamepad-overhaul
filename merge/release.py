"""Build a release of Deus Ex Gamepad Overhaul: the player's one-file Setup.

Runs build.py, builds the launcher and the haptics probe, writes Setup's
payload (the files and expected hashes it installs from), builds Setup with
that payload inside, and then has Setup build DeusEx.u from this machine's
game the way it will on a player's. The release is refused unless Setup's
DeusEx.u is byte for byte the one build.py made, which keeps Setup's C++ port
of the build and this folder's Python in step. Nothing is written to the game
folder.

Usage, from the repository root (Windows, Python 3):
    py -X utf8 merge/release.py --game-dir "C:\\Games\\Deus Ex"
        --dxc-release <the extracted DXController-v1.6.1.zip>
        --work <a folder that does not exist yet> --version 0.9.0
        [--transcended-deusex <Transcended's own DeusEx.u>]

The release file is <work>\\release\\DeusExGamepadOverhaul-Setup-<version>.exe.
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

import build
from uscript_extract import PACKAGE_TAG

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)
sys.path.insert(0, os.path.join(ROOT, 'tools'))
import build_pad_sounds  # noqa: E402

LAUNCHER = os.path.join(ROOT, 'launcher')
COMMUNITY_UPDATE_URL = 'https://github.com/Defaultplayer001/Deus-Ex-Universe-Community-Update-/releases/tag/3.4.1'
ISSUES_URL = 'https://github.com/kynoptic/dx-gamepad-overhaul/issues/new'
SUPPORTED_URL = 'https://github.com/kynoptic/dx-gamepad-overhaul#requirements'
# The installed launcher's name; its ini, log and .int take the same name.
LAUNCHER_NAME = 'Deus Ex Gamepad Overhaul'
# The launcher reads <its name>.int for the window title and status lines.
LAUNCHER_INT = ('[General]\r\nStart=Deus Ex (Starting)\r\nExit=Deus Ex (Exiting)\r\n'
                'Run=Deus Ex (Running)\r\nProduct=Deus Ex\r\n')
PAYLOAD_HEADER = 'DXGO-PAYLOAD 1'


def fail(msg: str) -> NoReturn:
    """Print a failure and exit 1."""
    print(f'release: FAIL: {msg}')
    sys.exit(1)


def log(msg: str) -> None:
    """Print one progress line."""
    print(f'release: {msg}', flush=True)


def sha256_bytes(data: bytes) -> str:
    """Return the SHA-256 of bytes as uppercase hex."""
    return hashlib.sha256(data).hexdigest().upper()


def package_guid(data: bytes) -> str:
    """Return a version-68-or-later package's GUID (header bytes 36 to 51) as uppercase hex."""
    if len(data) < 52 or struct.unpack_from('<I', data, 0)[0] != PACKAGE_TAG:
        raise ValueError('not an Unreal package')
    if struct.unpack_from('<H', data, 4)[0] < 68:
        raise ValueError('the package is older than version 68 and has no header GUID')
    return data[36:52].hex().upper()


def linker_version(exe: bytes) -> str:
    """Return a PE file's linker version as 'major.minor', the VC++ toolset that built it."""
    pe = struct.unpack_from('<I', exe, 0x3C)[0]
    if exe[pe:pe + 4] != b'PE\0\0':
        raise ValueError('not a PE file')
    optional = pe + 24
    return '%d.%d' % (exe[optional + 2], exe[optional + 3])


_NAME_CHAR = rb'[^\\/:*?"<>|\x00-\x1f\x7f-\xff]'
_USER_FOLDER_ASCII = re.compile(rb'[A-Za-z]:\\[Uu]sers\\' + _NAME_CHAR + rb'+')
_USER_FOLDER_UTF16 = re.compile(rb'[A-Za-z]\x00:\x00\\\x00[Uu]\x00s\x00e\x00r\x00s\x00\\\x00(?:' + _NAME_CHAR + rb'\x00)+')


def user_folder_paths(data: bytes) -> list[str]:
    """Return each Windows user folder named in a file's bytes, as ASCII or UTF-16 text, once and sorted.

    A linker writes the debug file's full path into a program, so a build made
    under a user folder would publish that folder's name.
    """
    found = {m.group(0).decode('ascii') for m in _USER_FOLDER_ASCII.finditer(data)}
    found |= {m.group(0).decode('utf-16-le') for m in _USER_FOLDER_UTF16.finditer(data)}
    return sorted(found)


def write_payload(path: str, meta: Sequence[tuple[str, str]], files: Sequence[tuple[str, bytes]]) -> None:
    """Write Setup's payload archive; launcher/setup/PayloadArchive.h describes the format.

    Args:
        path: Where to write it.
        meta: (key, value) pairs; a key may repeat. Neither may hold a newline, nor the key a space.
        files: (folder/name, bytes) in the order Setup should see them.
    """
    lines = [PAYLOAD_HEADER]
    for key, value in meta:
        if not key or ' ' in key or '\n' in key or '\n' in value:
            raise ValueError(f'bad meta entry {key!r}')
        lines.append(f'meta {key} {value}')
    for name, data in files:
        parts = name.split('/')
        if len(parts) < 2 or any(p in ('', '.', '..') for p in parts) or ':' in name or '\\' in name or '\n' in name:
            raise ValueError(f'bad file name {name!r}')
        lines.append(f'file {len(data)} {name}')
    lines.append('end')
    with open(path, 'wb') as f:
        f.write(('\n'.join(lines) + '\n').encode('utf-8'))
        for _, data in files:
            f.write(data)


def payload_contents(version: str, out_dir: str, game_dir: str) -> tuple[list[tuple[str, str]], list[tuple[str, bytes]]]:
    """Collect the payload's metadata and files from a finished build and the launcher's outputs.

    Args:
        version: The release's version.
        out_dir: build.py's verified output folder, holding DeusEx.u and DXController.u.
        game_dir: The game folder the build used, for the Revision Framework files' tested hashes.
    """
    deusex = build.read_bytes(os.path.join(out_dir, 'DeusEx.u'))
    launcher_exe = build.read_bytes(os.path.join(LAUNCHER, 'Release', 'DeusEx.exe'))
    with open(os.path.join(LAUNCHER, 'sdl3.version'), encoding='ascii') as f:
        sdl3_version = f.read().split()[0]
    meta = [('version', version),
            ('deusex_sha256', sha256_bytes(deusex)),
            ('deusex_guid', package_guid(deusex)),
            ('transcended_sha256', build.TRANSCENDED_DEUSEX_SHA256),
            ('stock_ipdrv_sha256', build.STOCK_IPDRV_SHA256),
            ('framework_sha256', 'Optional Files\\Transcended\\RF.u ' + build.sha256(
                os.path.join(game_dir, 'Optional Files', 'Transcended', 'RF.u'))),
            ('framework_sha256', 'System\\OpenAugTree.u ' + build.sha256(
                os.path.join(game_dir, 'System', 'OpenAugTree.u'))),
            ('vc_runtime_min', linker_version(launcher_exe)),
            ('sdl3_version', sdl3_version),
            ('launcher_name', LAUNCHER_NAME),
            ('url_community_update', COMMUNITY_UPDATE_URL),
            ('url_issues', ISSUES_URL),
            ('url_supported', SUPPORTED_URL)]
    meta += [('obj_load', f'{class_file} {pkg}') for class_file, pkg in build.OBJ_LOADS]
    meta += [('pad_sound', pattern) for pattern in build_pad_sounds.PAD_SOUNDS]

    files: list[tuple[str, bytes]] = []
    patches = os.path.join(HERE, 'DeusEx', 'patches')
    for name in sorted(os.listdir(patches)):
        if name.endswith('.patch'):
            files.append((f'patches/{name}', build.read_bytes(os.path.join(patches, name))))
    classes = os.path.join(HERE, 'DeusEx', 'Classes')
    for name in sorted(os.listdir(classes)):
        if name.endswith('.uc'):
            files.append((f'classes/{name}', build.read_bytes(os.path.join(classes, name))))
    files += [('files/DXController.u', build.read_bytes(os.path.join(out_dir, 'DXController.u'))),
              ('files/DeusEx.exe', launcher_exe),
              ('files/hapticsprobe.exe', build.read_bytes(os.path.join(LAUNCHER, 'probe', 'Release', 'hapticsprobe.exe'))),
              ('files/SDL3.dll', build.read_bytes(os.path.join(LAUNCHER, 'external', 'SDL3', 'lib', 'x86', 'SDL3.dll'))),
              (f'files/{LAUNCHER_NAME}.int', LAUNCHER_INT.encode('ascii'))]
    return meta, files


def run(what: str, args: list[str], cwd: str, env: Optional[dict[str, str]] = None) -> None:
    """Run a step, streaming its output; fail the release if it exits non-zero."""
    log(what)
    code = subprocess.call(args, cwd=cwd, env=env)
    if code != 0:
        fail(f'{what} exited {code}')


def msbuild() -> str:
    """Find MSBuild the way launcher/build-launcher.ps1 does: $env:MSBUILD, else vswhere."""
    if os.environ.get('MSBUILD'):
        return os.environ['MSBUILD']
    vswhere = os.path.join(os.environ.get('ProgramFiles(x86)', ''), 'Microsoft Visual Studio', 'Installer', 'vswhere.exe')
    if os.path.exists(vswhere):
        found = subprocess.run([vswhere, '-latest', '-products', '*', '-requires', 'Microsoft.Component.MSBuild',
                                '-find', 'MSBuild\\**\\Bin\\MSBuild.exe'], capture_output=True, text=True).stdout
        paths = [line.strip() for line in found.splitlines() if line.strip()]  # one path per line; paths hold spaces
        if paths:
            return paths[0]
    fail('MSBuild not found; set MSBUILD or install Visual Studio Build Tools')


def main() -> None:
    """Build, assemble and verify one release."""
    ap = argparse.ArgumentParser(description='Build the player Setup.exe for one release.')
    ap.add_argument('--game-dir', required=True)
    ap.add_argument('--dxc-release', required=True)
    ap.add_argument('--work', required=True)
    ap.add_argument('--version', required=True)
    ap.add_argument('--transcended-deusex')
    args = ap.parse_args()
    work = os.path.abspath(args.work)
    if os.path.exists(work):
        fail(f'{work} exists; remove it first so stale files cannot leak into the release')
    os.makedirs(work)

    build_work = os.path.join(work, 'build')
    build_args = [sys.executable, '-X', 'utf8', os.path.join(HERE, 'build.py'), '--game-dir', args.game_dir,
                  '--dxc-release', args.dxc_release, '--work', build_work]
    if args.transcended_deusex:
        build_args += ['--transcended-deusex', args.transcended_deusex]
    run('building DeusEx.u and DXController.u', build_args, HERE)
    out_dir = os.path.join(build_work, 'out')

    powershell = os.path.join(os.environ.get('SystemRoot', 'C:\\Windows'), 'System32', 'WindowsPowerShell', 'v1.0',
                              'powershell.exe')
    # Run from PowerShell 7, this script inherits its PSModulePath, which stops Windows PowerShell 5.1
    # loading its own modules (Get-FileHash goes missing); without it, 5.1 uses its defaults.
    clean_env = {k: v for k, v in os.environ.items() if k.upper() != 'PSMODULEPATH'}
    run('building the launcher, the probe and Setup', [powershell, '-NoProfile', '-ExecutionPolicy', 'Bypass', '-File',
                                                       os.path.join(LAUNCHER, 'build-launcher.ps1')], ROOT, clean_env)

    payload_dir = os.path.join(work, 'payload')
    os.makedirs(payload_dir)
    meta, files = payload_contents(args.version, out_dir, args.game_dir)
    write_payload(os.path.join(payload_dir, 'payload.bin'), meta, files)
    log(f'payload: {len(files)} files, {os.path.getsize(os.path.join(payload_dir, "payload.bin"))} bytes')
    run('building Setup', [msbuild(), os.path.join(LAUNCHER, 'setup', 'setup.vcxproj'), '-p:Configuration=Release',
                           '-p:Platform=Win32', f'-p:PayloadDir={payload_dir}', '-t:Rebuild', '-m',
                           '-verbosity:minimal', '-nologo'], ROOT)
    setup_exe = os.path.join(LAUNCHER, 'setup', 'Release', 'Setup.exe')

    gate = os.path.join(work, 'gate')
    os.makedirs(gate)
    gate_out = os.path.join(gate, 'DeusEx.u')
    log("checking that Setup's build matches build.py's")
    gate_args = [setup_exe, '/build', args.game_dir, gate_out]
    if args.transcended_deusex:  # the same Transcended build.py read, wherever it is
        gate_args += ['/transcended', os.path.abspath(args.transcended_deusex)]
    proc = subprocess.run(gate_args, capture_output=True)
    with open(os.path.join(gate, 'setup-build.log'), 'wb') as f:
        f.write(proc.stdout + proc.stderr)
    expected = build.read_bytes(os.path.join(out_dir, 'DeusEx.u'))
    if proc.returncode != 0 or not os.path.exists(gate_out) or build.read_bytes(gate_out) != expected:
        fail(f"Setup's build differs from build.py's (exit {proc.returncode}); see {gate}\\setup-build.log")
    log(f"Setup's DeusEx.u matches build.py's: {sha256_bytes(expected)}")

    release_dir = os.path.join(work, 'release')
    os.makedirs(release_dir)
    final = os.path.join(release_dir, f'DeusExGamepadOverhaul-Setup-{args.version}.exe')
    shutil.copyfile(setup_exe, final)
    # Setup holds the launcher and the probe as stored payload files, so one scan covers all three programs.
    named = user_folder_paths(build.read_bytes(final))
    if named:
        os.remove(final)
        fail(f'the release names {len(named)} user folder(s) of this machine, such as a debug file path; '
             'build from a folder outside the user folder, or check /PDBALTPATH in the project files')
    log(f'done: {final}  {os.path.getsize(final)} bytes  {build.sha256(final)}')


if __name__ == '__main__':
    main()
