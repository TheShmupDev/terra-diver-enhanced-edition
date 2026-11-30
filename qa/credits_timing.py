"""Replay the six-stage Saturn ship-one route and verify the post-credits ranking."""
import argparse
from hashlib import blake2b, sha256
from pathlib import Path
import tempfile

from behavior import compare


def check_ending(game):
    # The origin is the first field with the ending overlay resident. On the
    # original Rev A replay the measured window starts 5400 fields later.
    origin = game.vblank
    game.pad('')
    sequence = sha256()
    for elapsed in range(5400, 6201):
        game.step(origin + elapsed - game.vblank)
        sequence.update(blake2b(game.frame().rgb, digest_size=12).digest())
    if sequence.hexdigest() != '9f96fa16ccdfab4eda42ecce0bdc98141e8a689fca9cbcb8ccb0cb5c36751901':
        raise AssertionError('The post-credits ranking differs from the original 801-field sequence')
    print('All 801 post-credits refreshes matched the Saturn reference.')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ('binary', 'cue', 'ship_one_reference'):
        parser.add_argument(name, type=lambda p: Path(p).resolve(strict=True))
    args = parser.parse_args()
    with tempfile.TemporaryDirectory() as tmp:
        compare(args.binary, args.cue, args.ship_one_reference, 1, Path(tmp) / 'results.json',
                on_ending=check_ending)
