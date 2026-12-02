"""Compare the ST-V game's INTBACK replies with a fresh boot of the JUET cartridge."""
import argparse
import ctypes
from pathlib import Path
from tempfile import TemporaryDirectory

from reference_layers import state_sections
from stv_accuracy import CLOCK, ORIGINAL_VIDEO, agent, menu, original_cabinet


def compare(core, bios, rom, binary, cartridge):
    inputs = menu(2)
    # Press different cabinet switches on each side, then release them.
    play = {3020: ('A+RIGHT', 'C+LEFT'), 3080: ('B', 'A+DOWN'), 3170: ('', '')}
    samples = (3050, 3085, 3100, 3260)
    with TemporaryDirectory() as temp:
        args = ['--headless', '--settings', str(ORIGINAL_VIDEO), '--save', '-',
                '--clock', CLOCK, '--cartridge', str(cartridge)]
        with original_cabinet(core, bios, rom, Path(temp)) as original, agent.start(str(binary), args, temp) as native:
            native._ask('sample-phase field-end')
            lib = original.lib
            lib.retro_serialize_size.restype = ctypes.c_size_t
            lib.retro_serialize.argtypes = [ctypes.c_void_p, ctypes.c_size_t]
            lib.retro_serialize.restype = ctypes.c_bool
            state = ctypes.create_string_buffer(lib.retro_serialize_size())
            previous = 0
            for field in sorted(inputs.keys() | play.keys() | set(samples)):
                for _ in range(field - previous):
                    original.run()
                    original.audio.clear()
                previous = field
                native.step(field - native.vblank)
                if field in samples:
                    if not lib.retro_serialize(state, len(state)):
                        raise RuntimeError('Could not capture the cartridge SMPC.')
                    chip = state_sections(state.raw, (b'SMPC',))[b'SMPC']
                    clocks = int.from_bytes(chip[b'JRS.OptReadTime'], 'little')
                    if clocks != 1132:
                        raise AssertionError(f'Refresh {field}: cartridge scan took {clocks} SMPC clocks')
                    actual = native.read(0x20100021, 63)[::2]
                    # The first two bytes are the port reports. The scan leaves the
                    # date, time and command code in their output registers. The
                    # cold boots can fall on opposite sides of a one-second tick.
                    indices = (0, 1, 2, 3, 4, 5, 6, 31)
                    for i in indices:
                        if actual[i] != chip[b'OREG'][i]:
                            raise AssertionError(f'Refresh {field}: OREG{i} is {actual[i]:02x}, '
                                                 f'cartridge {chip[b"OREG"][i]:02x}')
                    if native.read(0x20100061, 1) != chip[b'SR'] or native.read(0x20100063, 1) != chip[b'SF']:
                        raise AssertionError(f'Refresh {field}: INTBACK status or busy flag differs')
                if field in inputs or field in play:
                    buttons = play.get(field, (inputs.get(field, ''), ''))
                    for port, held in enumerate(buttons):
                        original.pads[port] = set(filter(None, held.split('+')))
                        native.pad(held.replace('COIN', 'X'), pad=port + 1)
    print(f'Cabinet scan matched on {len(samples)} refreshes. Cartridge scan time was 1,132 SMPC clocks.')


if __name__ == '__main__':
    cli = argparse.ArgumentParser(description=__doc__)
    for name in ('core', 'bios', 'rom', 'binary', 'cartridge'):
        cli.add_argument(name, type=lambda value: Path(value).resolve(strict=True))
    compare(**vars(cli.parse_args()))
