"""Check two-player autofire at the ST-V cabinet inputs and against manual shots in Stage 1."""
import argparse
from hashlib import sha256
from pathlib import Path
import tempfile

from stv_accuracy import CLOCK, agent, menu


def check_ports(game):
    # Stagger the two triggers by one field, then mix in manual fire and movement.
    game.pad('Z+LEFT')
    for field in range(12):
        if field == 1:
            game.pad('Z+RIGHT', pad=2)
        if field == 6:
            game.pad('Z+A+LEFT')
        if field == 8:
            game.pad('LEFT')
        if field == 10:
            game.pad('Z+LEFT')
            game.pad('RIGHT', pad=2)
        p1 = field in (0, 1, 4, 5, 6, 7, 10, 11)
        p2 = field in (1, 2, 5, 6, 9)
        expected = bytes([0x7f ^ p1, 0xff, (0xbf if field else 0xff) ^ p2, 0xff, 0xff])
        for _ in range(2):
            assert game.read(0x00400001, 5) == expected, f'Cabinet switches at field {field}'
        game.step()


def stage_frames(binary, args, work, mode):
    with agent.start(str(binary), args, str(work / mode)) as game:
        for field, buttons in sorted(menu(1).items()):
            game.step(field - game.vblank)
            game.pad('X' if buttons == 'COIN' else buttons)
        game.step(3050 - game.vblank)
        frames = []
        for elapsed in range(120):
            if mode == 'auto' and elapsed == 0:
                game.pad('Z')
            if mode == 'manual' and elapsed % 2 == 0:
                game.pad('A' if elapsed % 4 == 0 else '')
            game.step()
            if elapsed % 15 == 14:
                frames.append(sha256(game.frame().rgb).digest())
        return frames


def check(binary, cart):
    args = ['--cartridge', str(cart), '--headless', '--settings', '-', '--save', '-', '--clock', CLOCK]
    with tempfile.TemporaryDirectory() as temp:
        work = Path(temp)
        with agent.start(str(binary), args, str(work / 'ports')) as game:
            game.step(2100 - game.vblank)
            check_ports(game)
        auto = stage_frames(binary, args, work, 'auto')
        assert auto == stage_frames(binary, args, work, 'manual'), 'Stage 1 diverged from manual shots'
        assert auto != stage_frames(binary, args, work, 'idle'), 'Stage 1 did not react to firing'


if __name__ == '__main__':
    cli = argparse.ArgumentParser(description=__doc__)
    cli.add_argument('binary', type=Path)
    cli.add_argument('cartridge', type=Path)
    options = cli.parse_args()
    check(options.binary.resolve(), options.cartridge.resolve())
    print('Both cabinet shot switches and Stage 1 autofire matched the expected inputs.')
