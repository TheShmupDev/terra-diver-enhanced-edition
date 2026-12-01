"""Compare a live stage with repeated practise retries and a cold save-slot load."""
import argparse
import hashlib
from pathlib import Path
import tempfile

from stv_accuracy import CLOCK, agent, menu


def check(binary, media, arcade, work, oubu=False):
    edition = 'stv' if arcade else 'saturn'
    if oubu:
        edition += '-oubu'
    profile = work / 'backup'
    args = ['--headless', '--settings', '-', '--save', str(profile), '--clock', CLOCK]
    if arcade:
        args += ['--cartridge', str(media)]
        if oubu:
            args += ['--oubu']
        script = ','.join(f'{field}:{"X" if buttons == "COIN" else buttons}'
                          for field, buttons in menu(2 if oubu else 1).items())
    else:
        args += ['--cue', str(media), '--fast-drive']
        if oubu:
            from tools.oubu import saturn_tables
            args += ['--oubu', '--cheat', saturn_tables(media)]
        script = Path(__file__).with_name('stage1.input').read_text().strip()
        if oubu:
            script = script.replace('2050:A', '1970:RIGHT,1980:,2050:A')

    def open_game(name):
        return agent.start(str(binary), [*args, '--input', script], str(work / name))

    def action(game, name, slot=1):
        assert game._ask(f'player-state {name} {slot}') == 'ok'

    def snapshot(game):
        return (game.vblank, hashlib.sha256(game.frame().rgb).digest(),
                hashlib.sha256(game.read(0x06000000, 0x100000)).digest())

    def refused(game, name, slot):
        try:
            action(game, name, slot)
        except agent.AgentError:
            return
        raise AssertionError(f'{name} unexpectedly succeeded')

    slots = work / ('backup.states/' + edition)
    boundaries = {}
    with open_game('original') as game:
        refused(game, 'load', 3)
        refused(game, 'practise', 1)
        game.step(3250 - game.vblank)
        # The Sega firmware publishes the slave-ready word before the first sprite job.
        ready = b'D2RD' if arcade else b'2RDS'
        assert game.read(0x06000244, 4) == ready, 'Missing slave firmware handshake'
        stack = int.from_bytes(game.read(0x060002AC, 4), 'big')
        assert stack == (0x060FF000 if arcade else 0), 'Unexpected firmware stack selection'
        sprite_return = 0x0605EEEA if arcade else 0x0606432A
        saved_return = game.read((stack or 0x06001000) - 4, 4)
        assert saved_return == sprite_return.to_bytes(4, 'big'), 'Sprite job used the wrong slave stack'
        if oubu:
            pilot = 0x060bd9f6 if arcade else 0x060c5576
            assert game.read(pilot, 1) == b'\x02', 'Second pilot was not selected'
        for invalid in (-1, 100):
            refused(game, 'save', invalid)
        for slot in (0, 99):
            action(game, 'save', slot)
            game.step(12)
            assert (slots / f'slot-{slot}.tds').is_file()
            boundaries[slot] = snapshot(game)
        action(game, 'save', 2)
        game.step(30)
        previous = (slots / 'slot-2.tds').read_bytes()
        action(game, 'save', 2)
        game.step(60)
        expected = snapshot(game)
        assert (slots / 'slot-2.tds').read_bytes() != previous, 'Slot overwrite failed'
        action(game, 'practise')
        game.step(70)
        practice = snapshot(game)
        if arcade:
            backup = Path(str(profile) + '.bram')
            original_bram = backup.read_bytes()
            # Change one otherwise unused byte through the actual cabinet bus.
            marker = 0x0018fffd
            original_byte = game.read(marker, 1)
            game.write(marker, bytes([original_byte[0] ^ 0xff]))
            game.step(4)
            assert backup.read_bytes() == original_bram, 'Practise wrote to the cabinet save'
        for kind in ['retry', 'retry', 'finish']:
            action(game, kind)
            assert game.step() < practice[0]
            game.step(practice[0] - game.vblank)
            assert snapshot(game) == practice, f'{edition} diverged after {kind}'
        refused(game, 'retry', 1)
        if arcade:
            assert game.read(marker, 1) == original_byte, 'Finish did not restore cabinet RAM'
            game.write(marker, bytes([original_byte[0] ^ 0xff]))
            game.step(4)
            assert backup.read_bytes() != original_bram, 'Regular cabinet saves stayed disabled'
            regular_bram = backup.read_bytes()
        action(game, 'load', 2)
        game.step()
        game.step(expected[0] - game.vblank)
        assert snapshot(game) == expected, f'{edition} live load diverged'
        if arcade:
            game.write(marker, bytes([original_byte[0] ^ 0x55]))
            game.step(4)
            assert backup.read_bytes() == regular_bram, 'Loading a slot overwrote the regular cabinet save'

    with open_game('cold') as game:
        for slot in (99, 0):
            action(game, 'load', slot)
            game.step()
            game.step(boundaries[slot][0] - game.vblank)
            assert snapshot(game) == boundaries[slot], f'{edition} slot {slot} cold load diverged'
        action(game, 'load', 2)
        game.step()
        game.step(expected[0] - game.vblank)
        assert snapshot(game) == expected, f'{edition} cold load diverged'
        corrupt = bytearray((slots / 'slot-2.tds').read_bytes())
        corrupt[-100] ^= 1
        (slots / 'slot-3.tds').write_bytes(corrupt)
        refused(game, 'load', 3)
        game.step()
    print(f'{edition} passed save, live load, cold load, repeated retries, finish and damaged-slot checks.')


if __name__ == '__main__':
    cli = argparse.ArgumentParser(description=__doc__)
    cli.add_argument('edition', choices=('saturn', 'stv'))
    cli.add_argument('binary', type=Path)
    cli.add_argument('media', type=Path)
    cli.add_argument('--oubu', action='store_true')
    options = cli.parse_args()
    with tempfile.TemporaryDirectory() as folder:
        check(options.binary.resolve(), options.media.resolve(), options.edition == 'stv', Path(folder), options.oubu)
