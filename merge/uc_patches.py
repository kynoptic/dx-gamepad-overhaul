"""Keep edits to Transcended's classes as patches, never as whole files.

Transcended's source is not ours to publish, so the merge stores each edited
Transcended class as a unified diff against that class as HTK exports it from
the pinned Transcended DeusEx.u. The build applies the patches; a developer
applies them into a working folder, edits whole files there, and saves the
patches back.

Patches are applied strictly: every context and removed line must match the
export at the line the hunk names, with no fuzz and no offset search. A pinned
export never moves, so a mismatch means the base changed and the patch needs
redoing, which should stop the build rather than land an edit in the wrong
place.

Text is latin-1, the encoding UnrealScript sources use, and line endings are
LF; HTK's CRLF export is normalized first.

Usage, from this folder:
    py -X utf8 uc_patches.py apply --export <work>/export/DeusEx/Classes --out work/DeusEx
    py -X utf8 uc_patches.py save  --export <work>/export/DeusEx/Classes --work work/DeusEx

<work> is a build's work folder, which holds the export after any build run.
"""
import argparse
import difflib
import os
import re
import sys
from typing import Optional

HERE = os.path.dirname(os.path.abspath(__file__))
PATCHES = os.path.join(HERE, 'DeusEx', 'patches')
SUFFIX = '.patch'
NO_EOL = '\\ No newline at end of file\n'
HUNK = re.compile(r'^@@ -(\d+)(?:,(\d+))? \+(\d+)(?:,(\d+))? @@')


class PatchError(Exception):
    """A patch that can't be applied or saved; the message names the class."""


def normalize(text: str) -> str:
    """Return text with CRLF line endings turned into LF."""
    return text.replace('\r\n', '\n')


def read_text(path: str) -> str:
    """Read a latin-1 source or patch file with LF line endings."""
    with open(path, 'rb') as f:
        return normalize(f.read().decode('latin-1'))


def make_patch(name: str, base: str, new: str) -> str:
    """Return a unified diff from base to new, or '' when they are equal."""
    if base == new:
        return ''
    out = []
    for line in difflib.unified_diff(base.splitlines(True), new.splitlines(True),
                                     'a/' + name, 'b/' + name, n=3):
        if line.endswith('\n'):
            out.append(line)
        else:
            out.append(line + '\n' + NO_EOL)
    return ''.join(out)


def apply_patch(name: str, base: str, patch: str) -> str:
    """Apply a patch made by make_patch to base, strictly.

    Args:
        name: The class file's name, which the patch's header must carry.
        base: The exported class text the patch was made against.
        patch: The unified diff, or '' for no change.

    Returns:
        The patched text.

    Raises:
        PatchError: The patch is for another class, is malformed, or a hunk's
            context or removed lines don't match base at the line it names.
    """
    if not patch:
        return base
    patch_lines = patch.splitlines(True)
    if (len(patch_lines) < 2 or patch_lines[0] != '--- a/%s\n' % name
            or patch_lines[1] != '+++ b/%s\n' % name):
        raise PatchError('%s: the patch is not for this class' % name)
    base_lines = base.splitlines(True)
    # base_pos is the first base line no hunk has consumed yet; cursor walks the patch.
    result, base_pos, cursor, hunk_no = [], 0, 2, 0
    while cursor < len(patch_lines):
        header = HUNK.match(patch_lines[cursor])
        if not header:
            raise PatchError('%s: expected a hunk header at patch line %d' % (name, cursor + 1))
        hunk_no += 1
        old_start, old_len = int(header.group(1)), int(header.group(2) or 1)
        new_len = int(header.group(4) or 1)
        cursor += 1
        # The hunk's two sides, and which of them the line just read went to,
        # so a no-newline marker can strip the newline from the right ones.
        old, new, last_sides = [], [], None
        while cursor < len(patch_lines) and not patch_lines[cursor].startswith('@@'):
            line = patch_lines[cursor]
            tag, body = line[:1], line[1:]
            if line == NO_EOL:
                if last_sides is None:
                    raise PatchError('%s: hunk %d starts with a no-newline marker' % (name, hunk_no))
                for side in last_sides:
                    side[-1] = side[-1][:-1]
            elif tag == ' ':
                old.append(body)
                new.append(body)
                last_sides = (old, new)
            elif tag == '-':
                old.append(body)
                last_sides = (old,)
            elif tag == '+':
                new.append(body)
                last_sides = (new,)
            else:
                raise PatchError('%s: hunk %d has an unreadable line %d' % (name, hunk_no, cursor + 1))
            cursor += 1
        if len(old) != old_len or len(new) != new_len:
            raise PatchError('%s: hunk %d is truncated or miscounted' % (name, hunk_no))
        # A hunk that removes nothing names the line after which it inserts.
        start = old_start if old_len == 0 else old_start - 1
        if start < base_pos:
            raise PatchError('%s: hunk %d overlaps the hunk before it' % (name, hunk_no))
        if base_lines[start:start + old_len] != old:
            raise PatchError('%s: hunk %d does not match the export at line %d; '
                             'the base has changed, so redo this patch' % (name, hunk_no, start + 1))
        result.extend(base_lines[base_pos:start])
        result.extend(new)
        base_pos = start + old_len
    result.extend(base_lines[base_pos:])
    return ''.join(result)


def exported_names(export_dir: str) -> dict[str, str]:
    """Map each exported class file's lowercased name to its name as exported.

    UnrealScript names are case-insensitive, so a patch or working copy may
    spell a class's file name in another case than the export does."""
    return {f.lower(): f for f in os.listdir(export_dir) if f.endswith('.uc')}


def apply_all(export_dir: str, patches_dir: str = PATCHES) -> dict[str, str]:
    """Return {class file name: patched text} for every patch in patches_dir.

    Raises:
        PatchError: A patch names a class the export lacks, or doesn't apply.
    """
    names = exported_names(export_dir)
    texts = {}
    for patch_file in sorted(os.listdir(patches_dir)):
        if not patch_file.endswith(SUFFIX):
            continue
        name = patch_file[:-len(SUFFIX)]
        exported_name = names.get(name.lower())
        if exported_name is None:
            raise PatchError('%s: there is a patch but the export has no such class' % name)
        texts[exported_name] = apply_patch(exported_name, read_text(os.path.join(export_dir, exported_name)),
                                           read_text(os.path.join(patches_dir, patch_file)))
    return texts


def save_all(export_dir: str, work_dir: str, patches_dir: str = PATCHES) -> dict[str, list[str]]:
    """Write a patch for each working copy that differs from the export.

    Removes patches whose working copy now matches the export. Every .uc in
    work_dir must be an exported class: a new class is not a patch.

    Returns:
        The class files whose patch was 'written' and whose patch was 'removed'.

    Raises:
        PatchError: A working copy isn't an exported class.
    """
    names = exported_names(export_dir)
    written, removed = [], []
    os.makedirs(patches_dir, exist_ok=True)
    for working_copy in sorted(os.listdir(work_dir)):
        if not working_copy.endswith('.uc'):
            continue
        exported_name = names.get(working_copy.lower())
        if exported_name is None:
            raise PatchError('%s: not in the export, so it is a new class; '
                             'put it in DeusEx/Classes instead' % working_copy)
        patch = make_patch(exported_name, read_text(os.path.join(export_dir, exported_name)),
                           read_text(os.path.join(work_dir, working_copy)))
        patch_path = os.path.join(patches_dir, exported_name + SUFFIX)
        if patch:
            with open(patch_path, 'wb') as out:
                out.write(patch.encode('latin-1'))
            written.append(exported_name)
        elif os.path.exists(patch_path):
            os.remove(patch_path)
            removed.append(exported_name)
    return {'written': written, 'removed': removed}


def write_texts(texts: dict[str, str], out_dir: str) -> None:
    """Write texts as LF files; refuse to overwrite a file already there."""
    os.makedirs(out_dir, exist_ok=True)
    for name, text in sorted(texts.items()):
        path = os.path.join(out_dir, name)
        if os.path.exists(path):
            raise PatchError('%s exists; save or remove the working copies first' % path)
        with open(path, 'wb') as f:
            f.write(text.encode('latin-1'))


def main(argv: Optional[list[str]] = None) -> int:
    """Run the apply or save verb; return the process exit code."""
    ap = argparse.ArgumentParser(description='Apply or save the Transcended class patches.')
    verbs = ap.add_subparsers(dest='verb', required=True)
    apply_parser = verbs.add_parser('apply', help='write patched working copies')
    apply_parser.add_argument('--export', required=True)
    apply_parser.add_argument('--out', required=True)
    save_parser = verbs.add_parser('save', help='turn working copies back into patches')
    save_parser.add_argument('--export', required=True)
    save_parser.add_argument('--work', required=True)
    for verb_parser in (apply_parser, save_parser):
        verb_parser.add_argument('--patches', default=PATCHES)
    args = ap.parse_args(argv)
    try:
        if args.verb == 'apply':
            texts = apply_all(args.export, args.patches)
            write_texts(texts, args.out)
            print('uc_patches: wrote %d patched class(es) to %s' % (len(texts), args.out))
        else:
            report = save_all(args.export, args.work, args.patches)
            print('uc_patches: wrote %d patch(es), removed %d: %s'
                  % (len(report['written']), len(report['removed']), report))
    except (PatchError, OSError) as err:
        print('uc_patches: FAIL: %s' % err, file=sys.stderr)
        return 1
    return 0


if __name__ == '__main__':
    sys.exit(main())
