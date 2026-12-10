"""Exercise the translated JUET pickup handler and its score table on a live Stage 1."""
import argparse
from pathlib import Path
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'vendor/saturn-recomp/src'))
from saturnrecomp import agent

STOCK = 0x060bda2a
SCORE = 0x060bda30
BONUS = 0x060bd9f9
PLAYER = 0x0607b9c0 + 14 * 192
PICKUP = 0x06015b48
MENU = '1950:X,1960:,2050:START,2060:,2300:A,2310:,2700:A,2710:'


def run(binary, cart, root, name, aggregate, legacy, fixed):
    case = root / name
    case.mkdir()
    cfg = case / 'options.ini'
    profile = '[game]\n'
    if aggregate is not None:
        profile += f'scoring_fixes = {str(aggregate).lower()}\n'
    if legacy is not None:
        profile += ''.join(f'enhanced_{key} = {str(value).lower()}\n'
                           for key, value in zip(('bonus_step', 'bonus_cap', 'bomb_stock'), legacy))
    cfg.write_text(profile)
    args = ['--headless', '--cartridge', str(cart), '--settings', str(cfg),
            '--save', '-', '--clock', '1997-01-28T12:00:00', '--input', MENU]
    args.append('--unified-arcade')
    with agent.start(str(binary), args, str(case)) as game:
        game.step(2960 - game.vblank)
        normal = game.read(PLAYER + 4, 4)
        assert int.from_bytes(normal, 'big') == 0x060195a0
        # Route the player's next scheduled callback through the original pickup
        # handler. Sound, HUD, score, per-pilot stock and bonus resets are live.
        game.write(PLAYER + 4, PICKUP.to_bytes(4, 'big'))
        game.write(PLAYER + 0x70, bytes(2))
        game.write(STOCK, bytes([6]))
        game.write(BONUS, bytes(1))
        index = 0
        previous = game.read32(SCORE)
        for collected in range(10):
            game.step()
            current = game.read32(SCORE)
            expected = 0 if collected == 0 else [1000,2000,4000,8000,16000,32000,655371][index]
            assert current - previous == expected, (case.name, collected, current - previous, expected)
            if collected:
                index = min(index + (1 if fixed else 2), 5 if fixed else 6)
            assert game.read(BONUS, 1)[0] == index
            expected_stock = min(7 + collected, 9 if fixed else 7)
            assert game.read(STOCK, 1)[0] == expected_stock
            previous = current
        game.write(PLAYER + 4, normal)
        game.pad('B')
        game.step(4)
        assert game.read(STOCK, 1)[0] == (9 if fixed else 6), case.name
    print(f'{case.name} passed', flush=True)


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('binary', type=lambda p: Path(p).resolve(strict=True))
    parser.add_argument('cartridge', type=lambda p: Path(p).resolve(strict=True))
    args = parser.parse_args()
    with tempfile.TemporaryDirectory() as tmp:
        cases = [('fresh-Fixed', None, None, True), ('legacy-mixed-Original', None, (False,True,True), False),
                 ('explicit-Fixed', True, (False,False,True), True),
                 ('explicit-Original', False, (True,True,True), False)]
        for switches in cases:
            run(args.binary, args.cartridge, Path(tmp), *switches)
