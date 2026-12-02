"""Exercise native boss entrances, automatic repeats and ordinary campaign advancement."""
import argparse
from pathlib import Path
import tempfile

from stv_accuracy import CLOCK, agent, menu


def verify(binary, media, arcade, stages, two_players, enhanced=False, entrances_only=False):
    if arcade:
        tasks, scene, index, tick = 0x0607b9c0, 0x0608da80, 0x0608db98, 0x060bd9a8
        rank, power, lives = 0x0608dba4, 0x060bd9f2, 0x060bda28
        messages = (0x06033b10, 0x06033eda)
        inputs = ','.join(f'{f}:{"X" if key == "COIN" else key}' for f, key in menu(1).items())
        args = ['--cartridge', str(media)]
    else:
        tasks, scene, index, tick = 0x0607def8, 0x0608ffb8, 0x06090114, 0x060c552c
        rank, power, lives = 0x06090120, 0x060c5572, 0x060c55ac
        messages = (0x060372b4, 0x060376aa)
        inputs = Path(__file__).with_name('stage1.input').read_text().split(',2980:')[0]
        args = ['--fast-drive', '--cue', str(media)]

    if enhanced:
        args.append('--enhanced')
    if two_players:
        inputs += (',1970:X,1980:,2190:2.START,2200:2.,2303:2.A,2315:2.' if arcade else
                   ',1970:2.START,1980:2.,2062:2.A,2075:2.')
    with tempfile.TemporaryDirectory() as folder, agent.start(str(binary), [
        *args, '--input', inputs, '--headless', '--clock', CLOCK, '--settings', '-', '--save', '-'
    ], folder) as game:
        game.step(3250 - game.vblank)
        for stage in stages:
            after = 'continue' if stage % 2 == 0 else 'repeat'
            assert game._ask(f'practise-stage {stage} 117 4 0 4 boss {after}') == 'ok'
            # A boss launch must complete without playing a full stage in real time.
            for _ in range(120):
                game.step(20)
                try:
                    game._ask('player-state retry')
                    break
                except agent.AgentError:
                    pass
            else:
                raise AssertionError((stage, 'boss checkpoint unavailable', game.read32(tick)))
            game.step()
            start = game.read32(tick)
            # Windows from ordinary campaign play, independent of the practiser.
            entry_window = [(4400, 4700), (5500, 6100), (8500, 9000), (7000, 7600),
                            (6200, 6700), (15000, 20000)][stage - 1]
            assert entry_window[0] <= start <= entry_window[1] and game.read32(index) == stage - 1, (stage, start)
            pool = game.read(tasks, 384 * 192)
            assert any(pool[i] and int.from_bytes(pool[i+4:i+8], 'big') in messages
                       and pool[i+112:i+114] == b'\0\1' for i in range(0, len(pool), 192)), (stage, start)
            assert game.read32(rank) == 117 and game.read(power, 1) == b'\4'
            assert game.read(lives, 3)[::2] == bytes([3, 0])
            if two_players:
                assert game.read(power + 5, 1) != b'\0' and game.read(power + 1, 1) == b'\4'
                assert game.read(lives + 1, 3)[::2] == bytes([3, 0])
            field = game.step(90)
            picture = game.frame().rgb
            assert game._ask('player-state retry') == 'ok'
            game.step()
            game.step(field - game.vblank)
            assert game.frame().rgb == picture, (stage, 'boss retry picture')
            print(f'Stage {stage} entered its boss briefing at update {start}.', flush=True)
            if entrances_only:
                continue
            # Keep a live credit until the real boss leaves. Both an ordinary
            # boss timeout and a kill run through the game's stage-clear flow.
            for attempt in range(2 if stage == 1 else 1):
                for _ in range(400):
                    previous = game.vblank
                    game.write(lives, bytes([3]))
                    game.step(240)
                    if after == 'repeat' and game.vblank < previous:
                        assert start <= game.read32(tick) <= start + 240
                        break
                    if after == 'continue':
                        assert game.vblank > previous
                        if stage == 6 and game.read(scene, 1)[0] != 6:
                            break
                        if stage < 6 and game.read32(index) == stage and game.read(scene, 2) == b'\x06\x02':
                            break
                else:
                    raise AssertionError((stage, 'section did not ' + after, game.read32(tick)))
            print(f'Stage {stage} passed {after}.', flush=True)


if __name__ == '__main__':
    cli = argparse.ArgumentParser(description=__doc__)
    cli.add_argument('edition', choices=('saturn', 'stv', 'enhanced'))
    cli.add_argument('binary', type=Path)
    cli.add_argument('media', type=Path)
    cli.add_argument('stages', nargs='*', type=int, help='stage numbers, defaults to all six')
    cli.add_argument('--two-players', action='store_true')
    cli.add_argument('--entrances-only', action='store_true', help='check boss launches and retries without waiting for clears')
    args = cli.parse_args()
    verify(args.binary.resolve(), args.media.resolve(), args.edition != 'saturn', args.stages or range(1, 7),
           args.two_players, args.edition == 'enhanced', args.entrances_only)
