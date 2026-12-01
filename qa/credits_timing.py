"""Replay the six-stage Saturn ship-one route and verify the post-credits ranking."""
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
