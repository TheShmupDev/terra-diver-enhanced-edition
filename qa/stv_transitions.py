"""Check the ST-V ranking fade and the background change after the Stage 6 midboss."""
import argparse
from pathlib import Path
import tempfile

from high_scores import enter_initials
from stv_accuracy import CLOCK, agent, menu


def check(binary, cartridge):
    launch = ','.join(f'{field}:{"X" if key == "COIN" else key}' for field, key in menu(1).items())
    args = ['--cartridge', str(cartridge), '--headless', '--clock', CLOCK, '--settings', '-', '--save', '-']
    # Qualify for the rankings and keep a second credit for Start.
    buttons = (launch + ',3000:RIGHT+A,3060:A,3250:LEFT+A,3290:,6150:X,6160:,'
               + enter_initials(6250) + ',6500:START,6508:')
    with tempfile.TemporaryDirectory() as folder, agent.start(str(binary), [
        *args, '--input', buttons, '--write', '3350:060BDA30=0076AC48,3350:060BDA28=00'
    ], folder) as game:
        game.step(6480 - game.vblank)
        assert game.read(0x0608DA80, 2) == b'\x07\x02' and any(game.frame().rgb), 'Missing rankings'
        for field in range(6511, 6546):
            game.step(field - game.vblank)
            assert not any(game.frame().rgb), f'Ranking art leaked through the fade at {field}'
        game.step(6570 - game.vblank)
        assert game.read(0x0608DA80, 2) == b'\x0a\x01' and any(game.frame().rgb), 'Missing pilot select'
        print('Ranking exit stayed black until pilot selection.')

    # Starting at the boss would skip the map transfer. Keep this credit
    # alive from stage entry and let the game run the midboss destruction.
    with tempfile.TemporaryDirectory() as folder, agent.start(str(binary), [
        *args, '--input', launch
    ], folder) as game:
        game.step(3250 - game.vblank)
        game._ask('practise-stage 6 117 4 3 10 stage continue')
        game.pad('Z')
        for field in range(3360, 15584, 120):
            game.step(field - game.vblank)
            game.write(0x060BDA28, b'\x09')
        game.step(15583 - game.vblank)
        assert game.read32(0x0608DB98) == 5 and game.read32(0x060BD9A8) == 12245
        before = game.frame().rgb
        game.step()
        assert game.frame().rgb == before, 'Partial map or repeated HUD during the Stage 6 transfer'
        game.step()
        assert game.frame().rgb != before and game.read32(0x060BD9A8) == 12246
        print('Stage 6 finished the outgoing picture and advanced on the next refresh.')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ('binary', 'cartridge'):
        parser.add_argument(name, type=lambda arg: Path(arg).resolve(strict=True))
    check(**vars(parser.parse_args()))
