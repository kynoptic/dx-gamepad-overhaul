"""Refuse commits and pushes that would publish private material.

This repository is meant to be public. The check looks for three things:

- text that names a private machine or person: a Windows user-profile path,
  a local downloads or Steam library path, a home LAN address, and whatever
  patterns this machine keeps in its git configuration (see LOCAL_KEY)
- file types that never belong in the repository: audio, and the game's own
  packages and binaries
- any single file over SIZE_CAP bytes

Usage, from the repository root:

    py -X utf8 tools/check_public.py --staged        what the next commit adds
    py -X utf8 tools/check_public.py --push          what a push sends (the pre-push
                                                     hook's stdin, or pre-commit's
                                                     ref range)
    py -X utf8 tools/check_public.py --all           every tracked file
    py -X utf8 tools/check_public.py --commits A..B  messages and identities of
                                                     a commit range, plus the
                                                     files it touches

Exit status 0 means nothing matched. Exit status 1 lists every hit. Exit
status 2 means the check could not read its input; that also blocks.
"""

import argparse
import os
import re
import subprocess
import sys
from typing import Optional

SIZE_CAP = 2 * 1024 * 1024

PATTERNS = [
    ("user-profile path", re.compile(r"[a-z]:[\\/]+users[\\/]", re.I)),
    ("downloads path", re.compile(r"[a-z]:[\\/]+downloads[\\/]", re.I)),
    ("Steam library path", re.compile(r"steamlibrary", re.I)),
    ("LAN address", re.compile(r"\b192\.168\.\d")),
]

# A pattern that would itself give away what it guards (a person's name, a
# private host) stays out of this file. Each machine keeps its own in its git
# configuration, one "label=regex" value per pattern, matched without regard
# to case:
#     git config --add checkpublic.pattern "user name=<regex>"
# A clone starts with none, so the closing line says how many were read.
LOCAL_KEY = "checkpublic.pattern"
local_patterns: list[tuple[str, re.Pattern[str]]] = []

BANNED_SUFFIXES = (
    ".wav", ".ogg", ".flac", ".mp3", ".wem", ".bnk",
    ".u", ".utx", ".uax", ".umx", ".dx",
    ".exe", ".dll", ".pdb", ".pyc",
)

# This file has to spell the patterns out, so it is the one file the content
# check skips. Its suffix and size are still checked.
SELF = "tools/check_public.py"

# Upstream lines that are already public and match a pattern on purpose:
# Deus Exe's own path-conversion test cases use its author's profile path.
# Only the named pattern is skipped in the named file; every other pattern,
# the local ones included, still applies there.
ALLOW = {
    ("launcher/src/FileManagerDeusExe.cpp", "user-profile path"),
}

ZERO_SHA = "0" * 40


class InputError(Exception):
    """The check could not read what it was asked to check; exit status 2."""


# A file to check: its repository path and its content.
FileContent = tuple[str, bytes]
# Commits being published, and the commit whose tree holds the files they touched.
PushTarget = tuple[list[str], str]


def git(*args: str, stdin: Optional[bytes] = None) -> bytes:
    """Run git and return its stdout.

    Raises:
        InputError: git exited non-zero.
    """
    proc = subprocess.run(
        ["git", *args], input=stdin, capture_output=True, check=False
    )
    if proc.returncode != 0:
        raise InputError(
            "git %s failed: %s"
            % (" ".join(args), proc.stderr.decode("utf-8", "replace").strip())
        )
    return proc.stdout


def read_local_patterns() -> list[tuple[str, re.Pattern[str]]]:
    """Return this machine's own patterns from its git configuration.

    Raises:
        InputError: git could not be read, or a value is not "label=regex"
            with a regex that compiles. A pattern that cannot be used blocks,
            so a typo never passes for a clean check.
    """
    proc = subprocess.run(
        ["git", "config", "--get-all", LOCAL_KEY], capture_output=True, check=False
    )
    # git exits 1 with no output when the key is unset.
    if proc.returncode == 1 and not proc.stdout.strip():
        return []
    if proc.returncode != 0:
        raise InputError(
            "git config --get-all %s failed: %s"
            % (LOCAL_KEY, proc.stderr.decode("utf-8", "replace").strip())
        )
    found = []
    for value in proc.stdout.decode("utf-8").splitlines():
        name, sep, regex = value.partition("=")
        if not sep or not name.strip() or not regex:
            raise InputError('%s value is not "label=regex": %s' % (LOCAL_KEY, name))
        try:
            found.append((name.strip(), re.compile(regex, re.I)))
        except re.error as err:
            raise InputError("%s pattern %s does not compile: %s" % (LOCAL_KEY, name, err))
    return found


def scan_text(label: str, text: str) -> list[str]:
    """Return one 'label:line: pattern name' hit for each private pattern a line matches.

    Args:
        label: What the text is, for the report: a file path or 'commit <sha>'.
        text: The text to scan.
    """
    hits = []
    for lineno, line in enumerate(text.splitlines(), 1):
        for name, pattern in PATTERNS + local_patterns:
            if (label, name) in ALLOW:
                continue
            if pattern.search(line):
                hits.append("%s:%d: %s" % (label, lineno, name))
    return hits


def scan_file(path: str, content: bytes) -> list[str]:
    """Return the problems with one file: a banned type, its size, private text.

    Content with a NUL byte in its first 8 KiB is treated as binary and not
    text-scanned. This file itself is exempt from the text scan only.
    """
    hits = []
    if path.lower().endswith(BANNED_SUFFIXES):
        hits.append("%s: file type not allowed" % path)
    if len(content) > SIZE_CAP:
        hits.append("%s: %d bytes is over the %d-byte cap" % (path, len(content), SIZE_CAP))
    if path != SELF and b"\0" not in content[:8192]:
        hits.extend(scan_text(path, content.decode("utf-8", "replace")))
    return hits


def split_z(raw: bytes) -> list[str]:
    """Split git's NUL-separated (-z) output into paths."""
    return [path for path in raw.decode("utf-8").split("\0") if path]


def staged_files() -> list[FileContent]:
    """Return the files the next commit adds or changes, as staged."""
    names = split_z(git("diff", "--cached", "--name-only", "--diff-filter=ACMR", "-z"))
    return [(name, git("show", ":" + name)) for name in names]


def tracked_files(rev: str = "HEAD") -> list[FileContent]:
    """Return every file in a revision's tree."""
    names = split_z(git("ls-tree", "-r", "--name-only", "-z", rev))
    return [(name, git("show", "%s:%s" % (rev, name))) for name in names]


def range_files(commits: list[str], tip: str) -> list[FileContent]:
    """Return the files the commits added or changed, as they are at tip.

    A file a commit touched and a later one deleted is skipped: the tip is
    what the push publishes.
    """
    names = set()
    for sha in commits:
        names.update(split_z(git(
            "diff-tree", "--no-commit-id", "--name-only", "-r", "-z",
            "--diff-filter=ACMR", "--root", sha)))
    present = set(split_z(git("ls-tree", "-r", "--name-only", "-z", tip)))
    return [(name, git("show", "%s:%s" % (tip, name))) for name in sorted(names & present)]


def scan_commits(commits: list[str]) -> list[str]:
    """Return the private-pattern hits in each commit's author, committer and message."""
    hits = []
    for sha in commits:
        meta = git("show", "-s", "--format=%an <%ae>%n%cn <%ce>%n%B", sha)
        hits.extend(scan_text("commit " + sha[:10], meta.decode("utf-8", "replace")))
    return hits


def push_targets(stdin_text: str) -> list[PushTarget]:
    """Return (commits, tip) pairs for each ref the pre-push hook reports.

    Args:
        stdin_text: The hook's stdin: one 'local-ref local-sha remote-ref remote-sha' line per ref.
    """
    targets = []
    saw_ref = False
    for line in stdin_text.splitlines():
        parts = line.split()
        if len(parts) != 4:
            continue
        saw_ref = True
        _local_ref, local_sha, _remote_ref, remote_sha = parts
        if local_sha == ZERO_SHA:
            continue  # a deletion sends no content
        if remote_sha == ZERO_SHA:
            revs = git("rev-list", local_sha, "--not", "--remotes")
        else:
            revs = git("rev-list", "%s..%s" % (remote_sha, local_sha))
        targets.append((revs.decode().split(), local_sha))
    if not saw_ref:
        targets = fallback_targets()
    return targets


def fallback_targets() -> list[PushTarget]:
    """Targets when no ref lines arrived on stdin, as under the pre-commit framework.

    pre-commit keeps the hook's stdin and exports the range instead. With no
    range either, check every commit no remote has; having nothing to check
    is an error, so an empty read can never pass for a clean push.
    """
    start = os.environ.get("PRE_COMMIT_FROM_REF")
    tip = os.environ.get("PRE_COMMIT_TO_REF")
    if start and tip:
        revs = git("rev-list", "%s..%s" % (start, tip))
    else:
        tip = "HEAD"
        revs = git("rev-list", "HEAD", "--not", "--remotes")
    commits = revs.decode().split()
    if not commits:
        raise InputError("no commits to check for this push")
    return [(commits, tip)]


def main(argv: Optional[list[str]] = None) -> int:
    """Run the mode named on the command line; return the exit status (0 clean, 1 hits, 2 unreadable)."""
    parser = argparse.ArgumentParser(description=(__doc__ or "").splitlines()[0])
    mode = parser.add_mutually_exclusive_group(required=True)
    mode.add_argument("--staged", action="store_true")
    mode.add_argument("--push", action="store_true")
    mode.add_argument("--all", action="store_true")
    mode.add_argument("--commits", metavar="A..B")
    args = parser.parse_args(argv)

    global local_patterns
    try:
        local_patterns = read_local_patterns()
        hits = []
        checked = 0
        if args.staged:
            files = staged_files()
            checked = len(files)
            for path, content in files:
                hits.extend(scan_file(path, content))
        elif args.all:
            files = tracked_files()
            if not files:
                raise InputError("no tracked files at HEAD")
            checked = len(files)
            for path, content in files:
                hits.extend(scan_file(path, content))
        else:
            if args.push:
                targets = push_targets(sys.stdin.read())
            else:
                tip = args.commits.split("..")[-1] or "HEAD"
                targets = [(git("rev-list", args.commits).decode().split(), tip)]
            for commits, tip in targets:
                hits.extend(scan_commits(commits))
                files = range_files(commits, tip)
                checked += len(files)
                for path, content in files:
                    hits.extend(scan_file(path, content))
    except InputError as err:
        print("check_public: %s" % err, file=sys.stderr)
        return 2

    if hits:
        print("check_public: %d problem(s) block this:" % len(hits), file=sys.stderr)
        for hit in hits:
            print("  " + hit, file=sys.stderr)
        return 1
    print(
        "check_public: %d file(s) checked against %d general and %d local pattern(s), "
        "nothing private found" % (checked, len(PATTERNS), len(local_patterns))
    )
    return 0


if __name__ == "__main__":
    sys.exit(main())
