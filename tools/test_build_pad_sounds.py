import os
import sys
import tempfile
import unittest

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import build_pad_sounds as bps  # noqa: E402


class ChosenTests(unittest.TestCase):
    def test_should_take_every_weapon_sound_and_only_the_named_generic_ones(self):
        names = ['DeusExSounds.Weapons.PistolReload', 'DeusExSounds.Generic.DryFire', 'DeusExSounds.Generic.Beep6',
                 'DeusExSounds.Player.MaleJump']
        self.assertEqual(bps.chosen(names), ['DeusExSounds.Generic.DryFire', 'DeusExSounds.Weapons.PistolReload'])

    def test_should_leave_a_thrown_or_placed_grenades_sounds_to_the_tv(self):
        self.assertEqual(bps.chosen(['DeusExSounds.Generic.Beep4', 'DeusExSounds.Generic.MetalBounce1']), [])


class MainTests(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.src, self.out = os.path.join(self.tmp.name, 'src'), os.path.join(self.tmp.name, 'out')
        os.makedirs(self.src)
        os.makedirs(self.out)

    def tearDown(self):
        self.tmp.cleanup()

    def touch(self, folder, name):
        with open(os.path.join(folder, name), 'wb') as f:
            f.write(b'RIFF')

    def test_should_copy_the_routed_sounds_and_remove_ones_no_longer_routed(self):
        for p in bps.PAD_SOUNDS:
            self.touch(self.src, p.replace('*', 'PistolReload') + '.wav')
        self.touch(self.src, 'DeusExSounds.Player.MaleJump.wav')
        self.touch(self.out, 'DeusExSounds.Generic.Old.wav')
        self.assertEqual(bps.main(['x', '--sounds', self.src, '--out', self.out]), 0)
        got = sorted(os.listdir(self.out))
        self.assertIn('DeusExSounds.Weapons.PistolReload.wav', got)
        self.assertNotIn('DeusExSounds.Player.MaleJump.wav', got)
        self.assertNotIn('DeusExSounds.Generic.Old.wav', got)

    def test_should_refuse_when_a_named_sound_is_missing(self):
        self.touch(self.src, 'DeusExSounds.Weapons.PistolReload.wav')
        self.assertEqual(bps.main(['x', '--sounds', self.src, '--out', self.out]), 1)
        self.assertEqual(os.listdir(self.out), [])


if __name__ == '__main__':
    unittest.main()
