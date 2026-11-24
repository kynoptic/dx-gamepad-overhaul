"""Tests for uc_patches.py. They need no game install.

Run from this folder: py -X utf8 -m unittest test_uc_patches -v
"""
import os
import tempfile
import unittest

import uc_patches as up


def lines(*items):
    return ''.join(item + '\n' for item in items)


BASE = lines(*('line %d' % i for i in range(1, 41)))


def edit(text, fn):
    parts = text.split('\n')[:-1]
    fn(parts)
    return lines(*parts)


class RoundTrip(unittest.TestCase):
    def check(self, base, new):
        patch = up.make_patch('X.uc', base, new)
        self.assertEqual(up.apply_patch('X.uc', base, patch), new)
        return patch

    def test_change_in_the_middle(self):
        patch = self.check(BASE, edit(BASE, lambda p: p.__setitem__(19, 'changed')))
        self.assertIn('-line 20\n+changed\n', patch)

    def test_insert_at_start_and_delete_at_end(self):
        def fn(p):
            p.insert(0, 'first')
            del p[-3:]
        self.check(BASE, edit(BASE, fn))

    def test_several_hunks(self):
        def fn(p):
            p[2] = 'a'
            p[20] = 'b'
            p.insert(35, 'c')
        patch = self.check(BASE, edit(BASE, fn))
        self.assertEqual(patch.count('\n@@ '), 3)

    def test_missing_final_newline_on_either_side(self):
        self.check(BASE, BASE[:-1])
        self.check(BASE[:-1], BASE)
        self.check(BASE[:-1], BASE[:-1].replace('line 40', 'last'))

    def test_empty_base(self):
        self.check('', lines('class New extends Object;'))

    def test_latin1_bytes_survive(self):
        base = lines('a', 'caf\xe9', 'b')
        self.check(base, base.replace('b', '\xa9 2000'))

    def test_identical_text_gives_no_patch(self):
        self.assertEqual(up.make_patch('X.uc', BASE, BASE), '')
        self.assertEqual(up.apply_patch('X.uc', BASE, ''), BASE)


class Failures(unittest.TestCase):
    def test_context_mismatch_names_class_and_hunk(self):
        new = edit(BASE, lambda p: p.__setitem__(19, 'changed'))
        patch = up.make_patch('HUDObjectBelt.uc', BASE, new)
        moved = BASE.replace('line 19', 'upstream edit')
        with self.assertRaises(up.PatchError) as ctx:
            up.apply_patch('HUDObjectBelt.uc', moved, patch)
        self.assertIn('HUDObjectBelt.uc', str(ctx.exception))
        self.assertIn('hunk 1', str(ctx.exception))

    def test_patch_for_another_file_is_refused(self):
        patch = up.make_patch('A.uc', BASE, BASE.replace('line 3', 'x'))
        with self.assertRaises(up.PatchError):
            up.apply_patch('B.uc', BASE, patch)

    def test_truncated_hunk_is_refused(self):
        patch = up.make_patch('X.uc', BASE, BASE.replace('line 3', 'x'))
        with self.assertRaises(up.PatchError):
            up.apply_patch('X.uc', BASE, patch.rsplit('\n', 3)[0] + '\n')


class Folders(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        root = self.tmp.name
        self.export = os.path.join(root, 'export')
        self.patches = os.path.join(root, 'patches')
        self.work = os.path.join(root, 'work')
        for d in (self.export, self.patches, self.work):
            os.makedirs(d)
        # The export is CRLF, as HTK writes it; patches and working copies are LF.
        self.write(self.export, 'A.uc', BASE.replace('\n', '\r\n'))
        self.write(self.export, 'B.uc', BASE.replace('\n', '\r\n'))

    def tearDown(self):
        self.tmp.cleanup()

    def write(self, folder, name, text):
        with open(os.path.join(folder, name), 'wb') as f:
            f.write(text.encode('latin-1'))

    def read(self, folder, name):
        with open(os.path.join(folder, name), 'rb') as f:
            return f.read().decode('latin-1')

    def test_save_writes_only_changed_classes_and_apply_restores_them(self):
        new_a = BASE.replace('line 7', 'merged')
        self.write(self.work, 'A.uc', new_a)
        self.write(self.work, 'B.uc', BASE)
        self.write(self.patches, 'B.uc.patch', 'stale')
        report = up.save_all(self.export, self.work, self.patches)
        self.assertEqual(sorted(os.listdir(self.patches)), ['A.uc.patch'])
        self.assertEqual(report, {'written': ['A.uc'], 'removed': ['B.uc']})
        out = os.path.join(self.tmp.name, 'out')
        texts = up.apply_all(self.export, self.patches)
        self.assertEqual(texts, {'A.uc': new_a})
        up.write_texts(texts, out)
        self.assertEqual(self.read(out, 'A.uc'), new_a)
        self.assertFalse(os.path.exists(os.path.join(out, 'B.uc')))

    def test_save_refuses_a_class_the_export_lacks(self):
        self.write(self.work, 'New.uc', lines('class New extends Object;'))
        with self.assertRaises(up.PatchError) as ctx:
            up.save_all(self.export, self.work, self.patches)
        self.assertIn('New.uc', str(ctx.exception))

    def test_apply_refuses_a_patch_whose_class_is_not_exported(self):
        self.write(self.patches, 'Gone.uc.patch', up.make_patch('Gone.uc', BASE, BASE + 'x\n'))
        with self.assertRaises(up.PatchError) as ctx:
            up.apply_all(self.export, self.patches)
        self.assertIn('Gone.uc', str(ctx.exception))

    def test_write_texts_refuses_to_overwrite(self):
        out = os.path.join(self.tmp.name, 'out')
        up.write_texts({'A.uc': BASE}, out)
        with self.assertRaises(up.PatchError):
            up.write_texts({'A.uc': BASE}, out)


if __name__ == '__main__':
    unittest.main()
