"""Tests for check_public.py, each run in a throwaway git repository.

The private strings are assembled at run time so this file never contains
them whole and passes its own check. The patterns a machine keeps in its git
configuration are stood in for by made-up ones, set on each throwaway repository.
"""

import contextlib
import io
import os
import subprocess
import sys
import tempfile
import unittest

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import check_public  # noqa: E402  # pyright: ignore[reportMissingImports]

SEP = "\\"
PRIVATE_SAMPLES = {
    "user name": "built by zap" + "hod",
    "user-profile path": "C:" + SEP + "Us" + "ers" + SEP + "someone" + SEP + "game",
    "downloads path": "D:" + SEP + "Down" + "loads" + SEP + "x",
    "Steam library path": "D:/Steam" + "Library/steamapps",
    "private Git host": "https://forge" + ".internal/repo",
    "LAN address": "host 192." + "168.1.20",
    "personal mail host": "me@mailhost" + ".example",
    "reference folder": "copied from private" + "-refs/x",
}
LOCAL_PATTERNS = {
    "user name": "zap" + "hod",
    "private Git host": "forge" + "[.]internal",
    "personal mail host": "mailhost" + "[.]example",
    "reference folder": "private" + "-refs",
}


def git(repo, *args):
    subprocess.run(["git", "-C", repo, *args], check=True, capture_output=True)


class RepoCase(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.repo = self.tmp.name
        git(self.repo, "init", "-q", "-b", "main")
        git(self.repo, "config", "user.name", "tester")
        git(self.repo, "config", "user.email", "tester@example.invalid")
        git(self.repo, "config", "core.autocrlf", "false")
        for name, regex in LOCAL_PATTERNS.items():
            git(self.repo, "config", "--add", check_public.LOCAL_KEY, name + "=" + regex)
        self.old_cwd = os.getcwd()
        os.chdir(self.repo)

    def tearDown(self):
        os.chdir(self.old_cwd)
        self.tmp.cleanup()

    def write(self, rel, data):
        path = os.path.join(self.repo, rel)
        os.makedirs(os.path.dirname(path) or ".", exist_ok=True)
        mode = "wb" if isinstance(data, bytes) else "w"
        with open(path, mode) as fh:
            fh.write(data)
        git(self.repo, "add", rel)

    def run_check(self, *argv):
        err = io.StringIO()
        out = io.StringIO()
        with contextlib.redirect_stderr(err), contextlib.redirect_stdout(out):
            code = check_public.main(list(argv))
        return code, out.getvalue() + err.getvalue()


class StagedTests(RepoCase):
    def test_each_private_pattern_blocks(self):
        for name, sample in PRIVATE_SAMPLES.items():
            with self.subTest(pattern=name):
                self.write("notes.txt", "fine line\n" + sample + "\n")
                code, out = self.run_check("--staged")
                self.assertEqual(code, 1, out)
                self.assertIn("notes.txt:2: " + name, out)

    def test_clean_file_passes_and_counts(self):
        self.write("README.md", "Install to C:/Games/Deus Ex\n")
        code, out = self.run_check("--staged")
        self.assertEqual(code, 0, out)
        self.assertIn("1 file(s) checked", out)

    def test_banned_suffixes_block(self):
        for name in ("cue.wav", "System/DeusEx.u", "launcher.exe", "Maps/x.dx"):
            with self.subTest(file=name):
                self.write(name, b"RIFF")
                code, out = self.run_check("--staged")
                self.assertEqual(code, 1, out)
                self.assertIn(name + ": file type not allowed", out)
                git(self.repo, "rm", "-q", "--cached", name)

    def test_size_cap_blocks(self):
        self.write("big.txt", b"a" * (check_public.SIZE_CAP + 1))
        code, out = self.run_check("--staged")
        self.assertEqual(code, 1, out)
        self.assertIn("big.txt:", out)
        self.assertIn("over the", out)

    def test_binary_content_is_not_text_scanned(self):
        self.write("icon.pcx", b"\0\1" + PRIVATE_SAMPLES["user name"].encode())
        code, out = self.run_check("--staged")
        self.assertEqual(code, 0, out)

    def test_allowlist_skips_only_the_named_pattern(self):
        path, pattern = next(iter(check_public.ALLOW))
        self.write(path, PRIVATE_SAMPLES[pattern] + "\n")
        code, out = self.run_check("--staged")
        self.assertEqual(code, 0, out)
        self.write(path, PRIVATE_SAMPLES[pattern] + "\n" + PRIVATE_SAMPLES["user name"] + "\n")
        code, out = self.run_check("--staged")
        self.assertEqual(code, 1, out)
        self.assertIn(path + ":2: user name", out)
        self.assertNotIn(path + ":1:", out)

    def test_checker_itself_is_exempt_from_content_scan(self):
        self.write(check_public.SELF, PRIVATE_SAMPLES["private Git host"] + "\n")
        code, out = self.run_check("--staged")
        self.assertEqual(code, 0, out)

    def test_should_pass_a_local_sample_when_no_local_pattern_is_set(self):
        git(self.repo, "config", "--unset-all", check_public.LOCAL_KEY)
        self.write("notes.txt", PRIVATE_SAMPLES["user name"] + "\n")
        code, out = self.run_check("--staged")
        self.assertEqual(code, 0, out)
        self.assertIn("0 local pattern(s)", out)

    def test_should_still_block_general_patterns_when_no_local_pattern_is_set(self):
        git(self.repo, "config", "--unset-all", check_public.LOCAL_KEY)
        self.write("notes.txt", PRIVATE_SAMPLES["LAN address"] + "\n")
        code, out = self.run_check("--staged")
        self.assertEqual(code, 1, out)
        self.assertIn("notes.txt:1: LAN address", out)

    def test_should_count_local_patterns_when_they_are_set(self):
        self.write("notes.txt", "clean\n")
        code, out = self.run_check("--staged")
        self.assertEqual(code, 0, out)
        self.assertIn("%d local pattern(s)" % len(LOCAL_PATTERNS), out)

    def test_should_refuse_to_run_when_a_local_pattern_is_malformed(self):
        for value in ("no-separator", "name=", "bad=("):
            with self.subTest(value=value):
                git(self.repo, "config", "--replace-all", check_public.LOCAL_KEY, value)
                self.write("notes.txt", "clean\n")
                code, out = self.run_check("--staged")
                self.assertEqual(code, 2, out)

    def test_should_keep_the_owner_patterns_out_of_the_tracked_checker(self):
        names = [entry[0] for entry in check_public.PATTERNS]
        for name in LOCAL_PATTERNS:
            self.assertNotIn(name, names)

    def test_should_block_compiled_python_when_it_is_staged(self):
        self.write("assets/__pycache__/gen.cpython-314.pyc", b"\0\1")
        code, out = self.run_check("--staged")
        self.assertEqual(code, 1, out)
        self.assertIn("file type not allowed", out)


class TreeAndHistoryTests(RepoCase):
    def commit(self, message):
        git(self.repo, "commit", "-q", "-m", message)

    def test_all_reads_every_tracked_file(self):
        self.write("a.txt", "clean\n")
        self.write("b/c.txt", PRIVATE_SAMPLES["downloads path"] + "\n")
        self.commit("add files")
        code, out = self.run_check("--all")
        self.assertEqual(code, 1, out)
        self.assertIn("b/c.txt:1: downloads path", out)
        self.assertNotIn("a.txt", out)

    def test_all_with_nothing_tracked_is_an_input_error(self):
        self.write("a.txt", "clean\n")
        self.commit("one")
        git(self.repo, "rm", "-q", "a.txt")
        self.commit("empty tree")
        code, out = self.run_check("--all")
        self.assertEqual(code, 2, out)

    def test_commit_message_is_checked(self):
        self.write("a.txt", "clean\n")
        self.commit("base")
        self.write("b.txt", "clean\n")
        self.commit("copied from " + PRIVATE_SAMPLES["user-profile path"])
        code, out = self.run_check("--commits", "HEAD~1..HEAD")
        self.assertEqual(code, 1, out)
        self.assertIn("user-profile path", out)

    def test_commit_identity_is_checked(self):
        self.write("a.txt", "clean\n")
        self.commit("base")
        git(self.repo, "config", "user.email", "x@mailhost" + ".example")
        self.write("b.txt", "clean\n")
        self.commit("clean message")
        code, out = self.run_check("--commits", "HEAD~1..HEAD")
        self.assertEqual(code, 1, out)
        self.assertIn("personal mail host", out)

    def test_range_checks_only_files_it_touched(self):
        self.write("old.txt", PRIVATE_SAMPLES["LAN address"] + "\n")
        self.commit("base")
        self.write("new.txt", "clean\n")
        self.commit("second")
        code, out = self.run_check("--commits", "HEAD~1..HEAD")
        self.assertEqual(code, 0, out)
        self.assertIn("1 file(s) checked", out)

    def test_push_with_no_remote_checks_whole_history(self):
        self.write("a.txt", PRIVATE_SAMPLES["Steam library path"] + "\n")
        self.commit("base")
        self.write("b.txt", "clean\n")
        self.commit("second")
        head = subprocess.run(
            ["git", "rev-parse", "HEAD"], capture_output=True, text=True, check=True
        ).stdout.strip()
        stdin = "refs/heads/main %s refs/heads/main %s\n" % (head, check_public.ZERO_SHA)
        old_stdin = sys.stdin
        sys.stdin = io.StringIO(stdin)
        try:
            code, out = self.run_check("--push")
        finally:
            sys.stdin = old_stdin
        self.assertEqual(code, 1, out)
        self.assertIn("a.txt:1: Steam library path", out)

    def run_push(self, stdin_text, env):
        names = ("PRE_COMMIT_FROM_REF", "PRE_COMMIT_TO_REF")
        saved = {name: os.environ.pop(name, None) for name in names}
        os.environ.update(env)
        old_stdin = sys.stdin
        sys.stdin = io.StringIO(stdin_text)
        try:
            return self.run_check("--push")
        finally:
            sys.stdin = old_stdin
            for name in names:
                os.environ.pop(name, None)
                previous = saved[name]
                if previous is not None:
                    os.environ[name] = previous

    def rev(self, name):
        return subprocess.run(
            ["git", "rev-parse", name], capture_output=True, text=True, check=True
        ).stdout.strip()

    def test_push_under_pre_commit_reads_its_ref_range(self):
        self.write("old.txt", PRIVATE_SAMPLES["LAN address"] + "\n")
        self.commit("base")
        self.write("new.txt", PRIVATE_SAMPLES["downloads path"] + "\n")
        self.commit("second")
        env = {"PRE_COMMIT_FROM_REF": self.rev("HEAD~1"), "PRE_COMMIT_TO_REF": self.rev("HEAD")}
        code, out = self.run_push("", env)
        self.assertEqual(code, 1, out)
        self.assertIn("new.txt:1: downloads path", out)
        self.assertNotIn("old.txt", out)

    def test_push_with_no_refs_checks_commits_no_remote_has(self):
        self.write("a.txt", PRIVATE_SAMPLES["Steam library path"] + "\n")
        self.commit("base")
        code, out = self.run_push("", {})
        self.assertEqual(code, 1, out)
        self.assertIn("a.txt:1: Steam library path", out)

    def test_push_with_nothing_to_check_is_an_input_error(self):
        self.write("a.txt", "clean\n")
        self.commit("base")
        git(self.repo, "update-ref", "refs/remotes/far/main", "HEAD")
        code, out = self.run_push("", {})
        self.assertEqual(code, 2, out)


if __name__ == "__main__":
    unittest.main()
