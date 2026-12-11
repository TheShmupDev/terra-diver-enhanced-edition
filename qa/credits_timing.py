"""Replay the six-stage Saturn ship-one route and check the ending and initials entry."""
import argparse
from hashlib import blake2b, sha256
from pathlib import Path
import tempfile

from behavior import compare


# Unscaled RGB output on the first refresh of each original Rev A game update.
STAGE_FRAMES = {
    ('STG_C', 16514): '7191ff7ea751230a21ae7e74555cbf6b',
    ('STG_S', 12141): '4098a30ffd52995b2fe5460d959ec139',
    ('STG_S', 12411): '432398fda5a34478ae37d3e6014d4359',
    ('STG_L', 30): '6c8b68be571d581fc01bc3ef444b5a6d',
    ('STG_L', 44324): '8a876791649fd7db3eaaaebeab724203',
    ('STG_L', 44364): '1beead36c4a73d48b8a22cd574bafa80',
}


# The first field with STG_E resident after Stage 6 is field zero. Each
# SHA-256 covers consecutive BLAKE2b-96 digests of unscaled 352x224 RGB
# pictures, excluding the eight border rows on either side of the display.
ENDING_WINDOWS = (
    ('ending and credits', 0, 5594, '8edf882923b33a1dfc49bb40f2ddede41e9fcca431ad0ee5e6cd1ef657a2e3e7'),
    ('initials entry', 5595, 6679, '073556a0a72930e64b2b21b8790475b139992a6bd0de62d0d41277f2e090fe82'),
    ('high-score table', 6680, 7432, '6aa8f35a323312bb8180f3e75f59337a4d098054fa30d46dec10d3df3a47a891'),
    ('return to the title sequence', 7433, 8024, '5e959dba1c49fbbc9a1ad8c42a23acadc0bb6045cfb3664c711ca9823e5627db'),
)

# Retain the shorter comparison for the separate update-driven replay.
INITIALS_WINDOW = ('initials entry', 5400, 6200, '9f96fa16ccdfab4eda42ecce0bdc98141e8a689fca9cbcb8ccb0cb5c36751901')


def check_ending(game, *, full=False):
    origin = game.vblank
    game.pad('')
    windows = ENDING_WINDOWS if full else (INITIALS_WINDOW,)
    for label, start, end, expected in windows:
        sequence = sha256()
        for elapsed in range(start, end + 1):
            if elapsed:
                game.step(origin + elapsed - game.vblank)
            sequence.update(blake2b(game.frame().rgb, digest_size=12).digest())
        if sequence.hexdigest() != expected:
            raise AssertionError(f'Saturn {label} differs from the disc at refreshes {start} through {end}')
    count = windows[-1][2] - windows[0][1] + 1
    print(f'All {count:,} ending refreshes matched the Saturn reference.')
    return count


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ('binary', 'cue', 'ship_one_reference'):
        parser.add_argument(name, type=lambda p: Path(p).resolve(strict=True))
    parser.add_argument('--stage-frames', action='store_true',
                        help='also check the six stage images at their exact gameplay updates')
    parser.add_argument('--sprite-uploads', action='store_true',
                        help='also check the Stage 6 boss textures after the background CD transfer')
    args = parser.parse_args()
    observed = {}
    turret_texture_hash = None

    def sample(stage, tick, game):
        global turret_texture_hash
        if args.stage_frames and (stage, tick) in STAGE_FRAMES:
            observed[stage, tick] = blake2b(game.frame().rgb, digest_size=16).hexdigest()
        if args.sprite_uploads and (stage, tick) == ('STG_L', 19800):
            turret_texture_hash = sha256(game.read(0x05C4EF20, 0x3100)).hexdigest()

    with tempfile.TemporaryDirectory() as tmp:
        compare(args.binary, args.cue, args.ship_one_reference, 1, Path(tmp) / 'results.json',
                sample=sample if args.stage_frames or args.sprite_uploads else None, on_ending=check_ending)
    if args.sprite_uploads:
        if turret_texture_hash != '15968f254dcefb7e5886122c38ecc0fbd0545734bfa1866f6799de3bc531d3a7':
            raise AssertionError('Stage 6 turret texture memory differs from the Saturn disc replay')
        print('All 12,544 bytes of the Stage 6 turret texture bank matched.')
    if args.stage_frames:
        different = [f'{stage} update {tick}' for (stage, tick), image in STAGE_FRAMES.items()
                     if observed.get((stage, tick)) != image]
        if different:
            raise AssertionError('Missing or different Saturn images at ' + ', '.join(different))
        print('All six stage images matched on their original updates.')
