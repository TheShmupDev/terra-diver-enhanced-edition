"""Replay the Rev A title choices and compare screen timing to a cold Saturn disc run."""
import argparse
from hashlib import blake2b, sha256
from pathlib import Path
from struct import iter_unpack
import sys
import tempfile

from PIL import Image

from campaign import campaign_input

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'vendor/saturn-recomp/src'))
from saturnrecomp import agent
from saturnrecomp.reference import presses


# First fully drawn portrait or header after pressing A on an idle title menu.
# Only the static region is used for onset, so the cursor and prompts may blink.
SCREENS = (
    ('Ship select', 224, (190, 130, 345, 224), 158,
     'e3d59281355cc6df4ae0649fb0431a45c19b38243908cbb19f379b51249a323d'),
    ('Training', 448, (10, 5, 92, 80), 250,
     '15fb90672d7834fee4b905cd6256c9810782c3fd45f46fd4ab6a05610cfe0d6e'),
    ('Options', 448, (12, 5, 128, 70), 134,
     '20a81adfd947b2e2589e0388904a80b5c804ae9ea2b771024ebc42afef7d129d'),
)
# Full frames 261 through 380 include the scrolling ticker and pilot countdown.
SHIP_SEQUENCE = 'cab66b96a295c4266224a373e05edf118008e863524801635866761a2a768cf8'
# The original disc's first unattended ranking, fields 7773 through 8306.
ATTRACT_RANKING_SEQUENCE = 'e210bc82ddaf50edd4056be80dc4c480fcaa5e4651ff5c74c5c5ee67f864127d'

# Original fields after the first Stage 1 update. Each fingerprint covers
# either the red score digits or a strip of visible scenery beside the table.
RANKING = (
    (8970 - 4412, '78b2608d6bfc', '7de4e65a7576'),
    (9060 - 4412, 'd7c21f56ab16', 'ac16352dfc35'),
    (9330 - 4412, '30f9ad4c437f', '9ca2de21dd71'),
)


def tap(game, button, rest):
    game.pad(button)
    game.step(4)
    game.pad('')
    game.step(rest)


def ranking_layers(frame):
    im = Image.frombytes('RGB', (frame.width, frame.height), frame.rgb)
    digits = im.crop((145, 54, 276, 222))
    mask = bytearray((digits.width * digits.height + 7) // 8)
    for i, pixel in enumerate(iter_unpack('BBB', digits.tobytes())):
        if pixel == (248, 0, 8):
            mask[i // 8] |= 128 >> (i % 8)
    scenery = im.crop((332, 179, 351, 206)).tobytes()
    return sha256(mask).hexdigest()[:12], blake2b(scenery, digest_size=16).hexdigest()[:12]


def check_attract_ranking(binary, args, directory):
    with agent.start(str(binary), args, str(directory)) as game:
        game.step(6100 - game.vblank)
        # The demo finishes its 1800 mission updates before the ranking clock resets.
        while (game.read32(0x0609010C), game.read32(0x0608FFBC)) != (1817, 14):
            if game.vblank >= 10000:
                raise AssertionError('The first attract ranking never started')
            game.step()
        sequence = sha256()
        for _ in range(534):
            sequence.update(blake2b(game.frame().rgb, digest_size=16).digest())
            game.step()
        if sequence.hexdigest() != ATTRACT_RANKING_SEQUENCE:
            raise AssertionError('The scrolling ranking or its prompt blink differs from the original')
        print('All 534 refreshes of the attract ranking matched.')


def check_score_entry(binary, args, directory):
    tape = campaign_input()
    intro = [s for s in tape.split(',') if int(s.split(':')[0]) < 2980]
    intro.extend(('2980:A', '2982:'))
    with agent.start(str(binary), [*args, '--input', ','.join(intro)], str(directory)) as game:
        game.step(3300 - game.vblank)
        while game.read32(0x060C552C) != 1:
            if game.vblank >= 3700:
                raise AssertionError('The score-entry replay did not reach Stage 1')
            game.step()
        start = game.vblank
        # The recording starts Stage 1 on field 2521 of the accelerated input tape.
        events = {field - 2521: '+'.join(sorted(buttons)) for field, changes in presses(tape).items()
                  if 2980 <= field < 4789 for port, buttons in changes if port == 0}
        events[2268] = ''
        # Enter all three initials with the controller, then let the table scroll.
        for field, button in ((8700, 'UP'), (8715, 'RIGHT'), (8730, 'A'), (8750, 'DOWN'),
                              (8760, 'RIGHT'), (8780, 'A'), (8800, 'UP'), (8810, 'RIGHT'), (8830, 'A')):
            events[field - 4412] = button
            events[field + 5 - 4412] = ''
        for tick, buttons in sorted(events.items()):
            game.step(start + tick - 1 - game.vblank)
            game.pad(buttons)
        if game.read32(0x060C55B4) != 305140:
            raise AssertionError('The score-entry replay did not earn the reference score')
        for tick, digits, scenery in RANKING:
            samples = []
            for field in range(start + tick - 2, start + tick + 3):
                game.step(field - game.vblank)
                samples.append(ranking_layers(game.frame()))
            if digits not in {x for x, _ in samples} or scenery not in {y for _, y in samples}:
                raise AssertionError(f'Ranking rows or scrolling background differ at update {tick}')
        print('Manual initials and scrolling ranking layers matched within two refreshes.')


def check(binary, cue):
    with tempfile.TemporaryDirectory() as temp:
        args = ['--headless', '--cue', str(cue.resolve()), '--save', '-',
                '--clock', '1997-01-28T11:59:48', '--settings', str(ROOT / 'qa/original-video.ini')]
        for downs, (name, height, roi, expected, header) in enumerate(SCREENS):
            with agent.start(str(binary.resolve()), args, str(Path(temp) / str(downs))) as game:
                game.step(1450 - game.vblank)
                tap(game, 'START', 25)
                game.step(1669 - game.vblank)
                tap(game, 'START', 122)
                for _ in range(downs):
                    tap(game, 'DOWN', 25)
                game.pad('A')
                game.step(4)
                game.pad('')
                first = None
                sequence = sha256()
                for tick in range(5, 381 if downs == 0 else expected + 4):
                    game.step()
                    frame = game.frame()
                    if first is None and (frame.width, frame.height) == (352, height):
                        im = Image.frombytes('RGB', (frame.width, frame.height), frame.rgb)
                        if sha256(im.crop(roi).tobytes()).hexdigest() == header:
                            first = tick
                    if downs == 0 and tick >= 261:
                        sequence.update(blake2b(frame.rgb, digest_size=12).digest())
                print(f'{name} opened on refresh {first}, Saturn {expected}.')
                if first is None or abs(first - expected) > 1:
                    raise AssertionError(f'{name} missed its Saturn transition')
                if downs == 0 and sequence.hexdigest() != SHIP_SEQUENCE:
                    raise AssertionError('Ship-select animation differs from the original 120-refresh sequence')
        check_score_entry(binary.resolve(), args, Path(temp) / 'ranking')
        check_attract_ranking(binary.resolve(), args, Path(temp) / 'attract-ranking')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('binary', type=Path)
    parser.add_argument('cue', type=Path)
    options = parser.parse_args()
    check(options.binary, options.cue)
