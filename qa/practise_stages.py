"""Exercise the stage loader, starting loadout, retries and return to a live credit."""
import argparse
import hashlib
from pathlib import Path
import tempfile

from behavior_boundary import STAGES
from stv_accuracy import CLOCK, ROOT, agent, menu, stage_signatures


def verify(binary, media, arcade, work, oubu=False, two_players=False):
    scene, index, tick, rank, power, stock = (
        (0x0608da80, 0x0608db98, 0x060bd9a8, 0x0608dba4, 0x060bd9f2, 0x060bda28)
        if arcade else (0x0608ffb8, 0x06090114, 0x060c552c, 0x06090120, 0x060c5572, 0x060c55ac))
    if arcade:
        stages = stage_signatures(media)
        inputs = ','.join(f'{f}:{"X" if key == "COIN" else key}' for f, key in menu(1 if two_players else 2).items())
        args = ['--cartridge', str(media)]
        if oubu:
            args += ['--oubu']
    else:
        stages = {(ROOT / 'private/modules' / (name + '.BIN')).read_bytes()[:16]: n
                  for n, name in enumerate(STAGES, 1)}
        inputs = Path(__file__).with_name('stage1.input').read_text().split(',2980:')[0]
        args = ['--fast-drive', '--cue', str(media)]
        if oubu:
            from tools.oubu import saturn_tables
            args += ['--oubu', '--cheat', saturn_tables(media)]
            inputs = inputs.replace('2050:A', '1970:RIGHT,1980:,2050:A')
    if two_players:
        inputs += (',1970:X,1980:,2190:2.START,2200:2.,2303:2.A,2315:2.' if arcade else
                   ',1970:2.START,1980:2.,2062:2.A,2075:2.')
    args += ['--input', inputs, '--clock', CLOCK, '--headless', '--settings', '-', '--save', str(work/'backup')]

    with agent.start(str(binary), args, str(work / 'run')) as game:
        def snapshot():
            return hashlib.sha256(game.read(0x06000000, 0x100000)).digest(), hashlib.sha256(game.frame().rgb).digest()

        game.step(3250 - game.vblank)
        assert game._ask('player-state save 3') == 'ok'
        game.step(30)
        pilots = game.read(power + 4, 2)
        assert bool(pilots[1]) == two_players
        for invalid in ('7 0 0 0 1', '1 256 0 0 1', '1 0 6 0 1', '1 0 0 -1 1', '1 0 0 8 1', '1 0 0 0 0', '1 0 0 0 11'):
            try:
                game._ask('practise-stage ' + invalid)
            except agent.AgentError:
                continue
            raise AssertionError(invalid)
        for stage, level, shot, bombs, lives in [
            (6, 255, 5, 7, 10), (1, 0, 0, 0, 1), (2, 31, 2, 4, 3),
            (3, 77, 3, 5, 4), (4, 128, 1, 1, 2), (5, 200, 4, 2, 5),
        ]:
            assert game._ask(f'practise-stage {stage} {level} {shot} {bombs} {lives}') == 'ok'
            # A reconfiguration first restores the original credit, then the
            # guest loads stage assets. The first playable update owns the kit.
            for _ in range(160):
                game.step(8)
                if (game.read(scene, 2) == b'\x06\x02' and game.read32(index) == stage - 1
                        and 0 < game.read32(tick) < 50 and game.read32(rank) == level
                        and game.read(stock, 3)[::2] == bytes([lives - 1, bombs])):
                    break
            assert stages.get(game.read(0x060e0000, 16)) == stage, (stage, 'overlay')
            assert game.read32(rank) == level, (stage, 'rank', game.read32(rank))
            assert game.read(power, 1)[0] == shot, (stage, 'power')
            assert game.read(stock, 3)[::2] == bytes([lives - 1, bombs]), (stage, 'stock', game.read(stock, 3).hex(), game.read32(tick))
            assert game.read(power + 4, 2) == pilots, (stage, 'ship')
            if two_players:
                assert game.read(power + 1, 1)[0] == shot, (stage, 'P2 power')
                assert game.read(stock + 1, 3)[::2] == bytes([lives - 1, bombs]), (stage, 'P2 stock')
            game.step(60)
            field, expected = game.vblank, snapshot()
            assert game._ask('player-state retry') == 'ok'
            assert game.step() < field
            game.step(field - game.vblank)
            assert snapshot() == expected, (stage, 'retry')
        if not two_players:
            assert game._ask('practise-stage 1 200 3 0 1') == 'ok'
            game.step(540)
            for _ in range(700):
                previous = game.vblank
                if game.step(40) < previous:
                    break
            else:
                raise AssertionError('Losing the last ship did not restart practise')
            assert game.read32(index) == 0 and game.read32(tick) < 60
        assert game._ask('player-state finish') == 'ok'
        game.step()
        assert game.read32(index) == 0
        game.step(3450 - game.vblank)
        regular = snapshot()
        assert game._ask('player-state load 3') == 'ok'
        game.step()
        game.step(3450 - game.vblank)
        assert snapshot() == regular, 'Finishing practise changed the original run'
    print(f'{binary.name} passed all six stages, starting loadouts, retries and return to the original run.')


if __name__ == '__main__':
    cli = argparse.ArgumentParser(description=__doc__)
    cli.add_argument('edition', choices=('saturn', 'stv'))
    cli.add_argument('binary', type=Path)
    cli.add_argument('media', type=Path)
    cli.add_argument('--oubu', action='store_true')
    cli.add_argument('--two-players', action='store_true')
    args = cli.parse_args()
    with tempfile.TemporaryDirectory() as folder:
        verify(args.binary.resolve(), args.media.resolve(), args.edition == 'stv', Path(folder), args.oubu, args.two_players)
