"""Compare a live stage with repeated practise retries and a cold save-slot load."""
import argparse
import fcntl
import hashlib
from pathlib import Path
import struct
import tempfile
import zlib

from stv_accuracy import CLOCK, agent, menu


def check(binary, media, arcade, work, oubu=False, enhanced=False, fast_drive=False):
    edition = 'stv' if arcade else 'saturn'
    if enhanced:
        edition = 'enhanced'
    if oubu:
        edition += '-oubu'
    profile = work / 'backup'
    args = ['--headless', '--settings', '-', '--save', str(profile), '--clock', CLOCK]
    if arcade:
        args += ['--cartridge', str(media)]
        if enhanced:
            args += ['--enhanced']
        if oubu:
            args += ['--oubu']
        script = ','.join(f'{field}:{"X" if buttons == "COIN" else buttons}'
                          for field, buttons in menu(2 if oubu else 1).items())
        script += ',3280:RIGHT+A,3300:LEFT+A,3360:RIGHT,3400:B,3404:,3410:A'
    else:
        args += ['--cue', str(media), '--fast-drive' if fast_drive else '--accurate-drive']
        if oubu:
            from tools.oubu import saturn_tables
            args += ['--oubu', '--cheat', saturn_tables(media)]
        script = Path(__file__).with_name('stage1.input').read_text().strip()
        if oubu:
            select_ship = '1970:RIGHT,1980:' if fast_drive else '2010:RIGHT,2018:'
            script = script.replace('2050:A', select_ship + ',2050:A')

    def open_game(name, settings=None):
        launch = list(args)
        if settings:
            launch[launch.index('--settings') + 1] = str(settings)
        return agent.start(str(binary), [*launch, '--input', script], str(work / name))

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
    speed_key = 'enhanced_no_slowdown' if enhanced else 'no_slowdown'
    original_config = work / 'original.ini'
    original_config.write_text(f'[game]\n{speed_key} = {str(enhanced).lower()}\n')
    with open_game('original', original_config) as game:
        refused(game, 'load', 3)
        refused(game, 'previous', 2)
        refused(game, 'practise', 1)
        game.step(3250 - game.vblank)
        # The disc can still be streaming the stage on the normal drive setting.
        if not arcade:
            while game.vblank < 5000 and (game.read(0x0608ffb8, 2) != b'\x06\x02' or game.read32(0x060c552c) < 40):
                game.step(20)
            assert game.read(0x0608ffb8, 2) == b'\x06\x02', 'Stage did not start'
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
        previous_point = snapshot(game)
        refused(game, 'previous', 2)
        action(game, 'save', 2)
        game.step(60)
        expected = snapshot(game)
        assert (slots / 'slot-2.tds').read_bytes() != previous, 'Slot overwrite failed'
        assert (slots / 'slot-2.previous.tds').read_bytes() == previous
        action(game, 'practise')
        game.step(70)
        practice = snapshot(game)
        # Capture the same future dispatch twice inside practice. Both passes
        # have the same cabinet persistence rules, so every device byte can match.
        action(game, 'save', 4)
        game.step(12)
        drill = snapshot(game)
        action(game, 'retry')
        game.step()
        game.step(practice[0] - game.vblank)
        action(game, 'save', 5)
        game.step(12)
        assert (slots / 'slot-4.tds').read_bytes() == (slots / 'slot-5.tds').read_bytes(), 'Retry changed machine state'
        if arcade:
            backup = Path(str(profile) + '.bram')
            original_bram = backup.read_bytes()
            # Change one otherwise unused byte through the actual cabinet bus.
            marker = 0x0018fffd
            original_byte = game.read(marker, 1)
            game.write(marker, bytes([original_byte[0] ^ 0xff]))
            game.step(4)
            assert backup.read_bytes() == original_bram, 'Practise wrote to the cabinet save'

        # Load a different slot mid-attempt, retry it twice, then recover the
        # original credit. A failed load must leave both return points intact.
        action(game, 'load', 2)
        game.step()
        game.step(expected[0] - game.vblank)
        assert snapshot(game) == expected
        refused(game, 'load', 3)
        action(game, 'previous', 2)
        game.step()
        game.step(previous_point[0] - game.vblank)
        assert snapshot(game) == previous_point
        for _ in range(2):
            action(game, 'retry')
            game.step()
            game.step(previous_point[0] - game.vblank)
            assert snapshot(game) == previous_point, 'Retry lost the recovered drill'
        action(game, 'finish')
        assert game.step() < practice[0]
        game.step(practice[0] - game.vblank)
        assert snapshot(game) == practice, f'{edition} diverged after finish'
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

    # A new process has a different speed preference and no current credit.
    config = work / 'cold.ini'
    config.write_text(f'[game]\n{speed_key} = {str(not enhanced).lower()}\n')
    with open_game('cold', config) as game:
        action(game, 'previous', 2)
        game.step()
        game.step(previous_point[0] - game.vblank)
        assert snapshot(game) == previous_point, 'Cold recovery diverged'
        for slot in (99, 0):
            action(game, 'load', slot)
            game.step()
            game.step(boundaries[slot][0] - game.vblank)
            assert snapshot(game) == boundaries[slot], f'{edition} slot {slot} cold load diverged'
        action(game, 'load', 2)
        game.step()
        game.step(expected[0] - game.vblank)
        assert snapshot(game) == expected, f'{edition} cold load diverged'
        action(game, 'load', 4)
        game.step()
        game.step(drill[0] - game.vblank)
        assert snapshot(game) == drill, 'Cold practice slot diverged'

        corrupt = bytearray((slots / 'slot-2.tds').read_bytes())
        corrupt[-100] ^= 1
        (slots / 'slot-3.tds').write_bytes(corrupt)
        refused(game, 'load', 3)
        game.step()

    with open_game('blocked-backup') as game:
        action(game, 'load', 0)
        game.step()
        primary = slots / 'slot-0.tds'
        before = primary.read_bytes()
        (slots / 'slot-0.previous.tds').mkdir()
        action(game, 'save', 0)
        game.step(12)
        assert primary.read_bytes() == before, 'Failed backup replaced the original slot'
        assert not list(slots.glob('*.tmp*')), 'Failed backup left temporary files'
        (slots / 'slot-0.previous.tds').rmdir()

        with (slots / 'slot-0.tds.lock').open('ab') as competing_writer:
            fcntl.flock(competing_writer, fcntl.LOCK_EX)
            action(game, 'save', 0)
            game.step(12)
            assert primary.read_bytes() == before, 'Competing save replaced the slot'
        action(game, 'save', 0)
        game.step(12)
        assert primary.read_bytes() != before, 'Saving stayed locked after the competing writer exited'
        assert (slots / 'slot-0.previous.tds').read_bytes() == before

    # Original TDSTATE/1 files start directly with the machine part.
    header, data = (slots / 'slot-2.tds').read_bytes().split(b'\n', 1)
    payload = data[4:]
    assert payload[12:21] == b'\x08training'
    size = struct.unpack_from('=Q', payload, 21)[0]
    old_payload = payload[:12] + payload[29 + size:]
    (slots / 'slot-6.tds').write_bytes(header + b'\n' + struct.pack('=I', zlib.crc32(old_payload)) + old_payload)
    with open_game('legacy', original_config) as game:
        action(game, 'load', 6)
        game.step()
        game.step(expected[0] - game.vblank)
        assert snapshot(game) == expected, 'Legacy slot diverged'
    print(f'{edition} passed save, live load, cold load, repeated retries, finish and damaged-slot checks.')


if __name__ == '__main__':
    cli = argparse.ArgumentParser(description=__doc__)
    cli.add_argument('edition', choices=('saturn', 'stv', 'enhanced'))
    cli.add_argument('binary', type=Path)
    cli.add_argument('media', type=Path)
    cli.add_argument('--oubu', action='store_true')
    cli.add_argument('--fast-drive', action='store_true', help='use accelerated Saturn disc timing')
    options = cli.parse_args()
    with tempfile.TemporaryDirectory() as folder:
        if options.edition == 'enhanced' and options.oubu:
            cli.error('Enhanced uses the standard arcade cartridge')
        check(options.binary.resolve(), options.media.resolve(), options.edition != 'saturn', Path(folder),
              options.oubu, options.edition == 'enhanced', options.fast_drive)
