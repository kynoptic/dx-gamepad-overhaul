"""Fill the Deus Ex launcher's System\\PadSounds with the sounds the game may play on the pad's speaker.

The overhaul plays the sounds of the item in the player's hand on the
DualSense's own speaker when the launcher has the pad's audio device (see
docs/haptics-sound-map.md). The launcher reads each one from
System\\PadSounds\\<Package.Group.Name>.wav the first time the game asks for it;
a sound with no file there plays on the TV as usual. This copies the sounds
the game script routes, as extract_game_sounds.py wrote them.

The output is the game's own audio, so it stays on this machine: never commit it.

Usage:
    py -X utf8 build_pad_sounds.py --sounds <extract_game_sounds.py folder> --out <...\\System\\PadSounds> [--dry-run]
"""

import argparse
import fnmatch
import os
import shutil
import sys
from typing import Iterable

# What the game script hands to the pad: every weapon's own sounds (reloads,
# selects, melee swings, the GEP gun's lock-on), the dry click, and the
# lockpick and multitool loops and the nanokey ring's rattle. Only sounds from the item in the hand:
# a thrown or placed grenade's clack and beeps come from the world, so the TV keeps them.
PAD_SOUNDS = [
    'DeusExSounds.Weapons.*',
    'DeusExSounds.Generic.DryFire',
    'DeusExSounds.Generic.LockpickRattling',
    'DeusExSounds.Generic.MultitoolUse',
    'DeusExSounds.Generic.KeysRattling',
    'DeusExSounds.UserInterface.Menu_SoundTest',  # the speaker volume slider's test sound
]


def chosen(names: Iterable[str]) -> list[str]:
    """The sound names (no .wav) that PAD_SOUNDS takes from a list of names."""
    return sorted(name for name in names
                  if any(fnmatch.fnmatchcase(name, pattern) for pattern in PAD_SOUNDS))


def main(argv: list[str]) -> int:
    """Copy the routed sounds and drop stale ones; return 1 when a routed sound is missing."""
    ap = argparse.ArgumentParser(description='Copy the pad-speaker sounds into System\\PadSounds.')
    ap.add_argument('--sounds', required=True, help='folder from extract_game_sounds.py')
    ap.add_argument('--out', required=True, help="the launcher's System\\PadSounds folder")
    ap.add_argument('--dry-run', action='store_true')
    args = ap.parse_args(argv[1:])
    available = [f[:-4] for f in os.listdir(args.sounds) if f.lower().endswith('.wav')]
    names = chosen(available)
    missing = [pattern for pattern in PAD_SOUNDS if '*' not in pattern and pattern not in available]
    if missing or not names:
        print('Missing from %s: %s' % (args.sounds, ', '.join(missing) or 'every sound'))
        return 1
    if not args.dry_run:
        os.makedirs(args.out, exist_ok=True)
    wanted = {name + '.wav' for name in names}
    for name in names:
        if not args.dry_run:
            shutil.copyfile(os.path.join(args.sounds, name + '.wav'), os.path.join(args.out, name + '.wav'))
    stale = sorted(wav for wav in (os.listdir(args.out) if os.path.isdir(args.out) else [])
                   if wav.lower().endswith('.wav') and wav not in wanted)
    for wav in stale:
        print('removing %s (no longer routed to the pad)' % wav)
        if not args.dry_run:
            os.remove(os.path.join(args.out, wav))
    print('%d pad sounds%s' % (len(names), ' (dry run)' if args.dry_run else ' in ' + args.out))
    return 0


if __name__ == '__main__':
    sys.exit(main(sys.argv))
