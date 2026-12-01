"""Start practise at the title, switch all four ships, then release a real HO-SEN lock."""
import argparse
from pathlib import Path
import struct
import tempfile

from PIL import Image

from stv_accuracy import CLOCK, agent


def verify(binary, media, library, arcade, enhanced=False):
    scene, stage, cursor, locks, targets = (
        (0x0608da80, 0x0608db98, 0x060bd9f6, 0x060c1076, 0x060c10ac) if arcade else
        (0x0608ffb8, 0x06090114, 0x060c5576, 0x060c8bfa, 0x060c8c30))
    args = ['--cartridge', str(media)] if arcade else ['--fast-drive', '--cue', str(media)]
    if enhanced:
        args.append('--enhanced')
    words = struct.unpack('>8H', (library / 'oubu-web.bin').read_bytes()[-16:])
    palette = [tuple(((word >> shift) & 31) * 8 for shift in (0, 5, 10)) for word in words]
    with tempfile.TemporaryDirectory() as temp:
        settings = Path(temp) / 'settings.ini'
        settings.write_text('[game]\nsaturn_oubu = true\narcade_oubu = true\n')
        with agent.start(str(binary), [*args, '--headless', '--clock', CLOCK, '--save', '-',
                         '--settings', str(settings), '--ship-library', str(library)], temp) as game:
            game.step(1950 if arcade else 1730)
            for ship, capacity in ((4, 9), (3, 8), (2, 7), (1, 6), (4, 9)):
                assert game._ask(f'practise-stage 1 0 0 3 10 stage repeat {ship}') == 'ok'
                for _ in range(240):
                    game.step(12)
                    if (game.read(scene, 2) == bytes([6, 2]) and game.read32(stage) == 0 and
                            game.read(cursor, 1) == bytes([2 if ship == 4 else ship]) and
                            game.read(locks, 2) == bytes([0, capacity])):
                        break
                else:
                    raise AssertionError(f'Ship {ship} did not enter stage 1 with {capacity} locks')

            # Hold Fire until a target enters the web, then release. Check the
            # displayed pixels against the imported PS1 words as the trail grows.
            for attempt in range(12):
                game.pad('A+UP' if attempt % 3 == 2 else 'A')
                for _ in range(12):
                    game.step(12)
                    if any(game.read(targets, 64)[::8]):
                        break
                else:
                    game.pad('')
                    continue
                game.pad('')
                for _ in range(50):
                    game.step(2)
                    frame = game.frame()
                    image = Image.frombytes('RGB', (frame.width, frame.height), frame.rgb)
                    counts = {colour: n for n, colour in image.getcolors(frame.width * frame.height)}
                    if all(counts.get(colour, 0) >= 4 for colour in palette[:4]):
                        print(binary.name, 'passed title launch, four ships and rendered HO-SEN colours')
                        return
            raise AssertionError('The lock-on release did not draw the donor trail colours')


if __name__ == '__main__':
    cli = argparse.ArgumentParser(description=__doc__)
    cli.add_argument('edition', choices=('saturn', 'stv', 'enhanced'))
    for name in ('binary', 'media', 'library'):
        cli.add_argument(name, type=lambda value: Path(value).resolve(strict=True))
    args = cli.parse_args()
    verify(args.binary, args.media, args.library, args.edition != 'saturn', args.edition == 'enhanced')
