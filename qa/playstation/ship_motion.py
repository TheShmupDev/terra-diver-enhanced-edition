"""Compare Stage 1 movement or a primary-shot volley with the PlayStation disc."""
import argparse
import ctypes
from pathlib import Path
import shutil
import struct
import tempfile

from replay_rank import BUTTONS, PlayStation, menu
from saturnrecomp import agent
from tools.oubu import saturn_tables


def direction(tick):
    if 220 <= tick < 232 or 250 <= tick < 267:
        return 'RIGHT'
    if 235 <= tick < 247:
        return 'UP+LEFT'
    return ''


def displacements(positions):
    if sorted(positions) != list(range(218, 276)):
        raise ValueError('The replay missed a gameplay tick.')
    # Each console polls the controller at a different point in its field.
    # Compare every moving tick, including the first and last of each hold.
    steps = []
    for tick in range(219, 276):
        x, y = positions[tick]
        prev_x, prev_y = positions[tick - 1]
        if (x, y) != (prev_x, prev_y):
            steps.append((x - prev_x, y - prev_y))
    if len(steps) != 41 or len(set(steps)) != 2:
        raise ValueError('The ship did not complete all three directional holds.')
    return steps


def shots(data, endian, stride, callback, position, damage):
    return sorted((*struct.unpack_from(endian + 'iii', data, i + position), data[i + damage])
                  for i in range(0, len(data), stride)
                  if data[i] and struct.unpack_from(endian + 'I', data, i + 4)[0] == callback)


def volley(samples):
    start = next((tick for tick in sorted(samples) if samples[tick]), None)
    if start is None or start + 13 not in samples:
        raise ValueError('The replay did not fire a complete volley.')
    return [samples[tick] for tick in range(start, start + 14)]


def playstation(args, work):
    shutil.copyfile(args.bios, work / 'scph5500.bin')
    keys = {**BUTTONS, 'UP': 4}
    start = menu(1)
    game = PlayStation(str(args.core.resolve()), str(work), str(args.disc.resolve()), ports=1,
                       save_dir=str(work), options={'pcsx_rearmed_bios': 'auto', 'pcsx_rearmed_drc': 'disabled'})
    try:
        ram = game.lib.retro_get_memory_data(2)
        positions = {}
        for frame in range(6000):
            if frame in start:
                key = start[frame]
                game.pads[0] = set() if key == 'NONE' else {keys[key]}
            game.run()
            tick = ctypes.c_uint32.from_address(ram + 0x4e010).value
            if frame > 2200 and 218 <= tick <= 275 and ctypes.c_uint8.from_address(ram + 0x4e178).value == 6:
                if args.shot_power is None:
                    positions[tick] = struct.unpack('<ii', ctypes.string_at(ram + 0x5dbf0, 8))
                    game.pads[0] = {keys[k] for k in direction(tick).split('+') if k}
                else:
                    if tick == 220:
                        ctypes.c_uint8.from_address(ram + 0x4e018).value = args.shot_power
                        game.pads[0] = {1}  # Square, Shot/Web
                    pool = ctypes.string_at(ram + 0x5cdb0 + 16 * 256, 44 * 256)
                    positions[tick] = shots(pool, '<', 256, 0x800d63b4, 0x40, 0xd8)
                if tick == 275:
                    break
        return displacements(positions) if args.shot_power is None else volley(positions)
    finally:
        game.close()


def sega(binary, data, arcade, work, power):
    if arcade:
        args = ['--oubu', '--cartridge', str(data)]
        replay = '1950:X,1960:,2050:START,2060:,2160:RIGHT,2165:,2270:A,2280:,2700:A,2800:'
        clock, position, capacity = 0x060bd9a8, 0x060bd9cc, 0x060c1076
        pool, callback, level = 0x0607b9c0, 0x06016efa, 0x060bd9f2
    else:
        args = ['--cue', str(data), '--cheat', saturn_tables(data), '--fast-drive']
        replay = '1450:START,1517:,1670:START,1680:,1850:A,1860:,1970:RIGHT,1980:,2050:A,2060:,2290:A,2300:'
        clock, position, capacity = 0x060c552c, 0x060c554c, 0x060c8bfa
        pool, callback, level = 0x0607def8, 0x060192a8, 0x060c5572
    args += ['--input', replay, '--headless', '--settings', '-', '--save', '-', '--clock', '1997-01-28T12:00:00']
    positions = {}
    with agent.start(str(binary.resolve()), args, str(work)) as game:
        game.step(2400)
        for _ in range(2500):
            game.step()
            tick = game.read32(clock)
            if 218 <= tick <= 275 and tick not in positions:
                if game.read(capacity, 2) != bytes([0, 9]):
                    raise ValueError('The replay did not select Ōbu.')
                if power is None:
                    positions[tick] = struct.unpack('>ii', game.read(position, 8))
                    game.pad(direction(tick))
                else:
                    if tick == 220:
                        game.write(level, bytes([power]))
                        game.pad('A')
                    positions[tick] = shots(game.read(pool + 16 * 192, 44 * 192), '>', 192, callback, 0x34, 0x98)
                if tick == 275:
                    break
    return displacements(positions) if power is None else volley(positions)


if __name__ == '__main__':
    cli = argparse.ArgumentParser(description=__doc__)
    for name in ('disc', 'core', 'bios', 'saturn_binary', 'oubu_cue', 'stv_binary', 'cartridge'):
        cli.add_argument(name, type=Path)
    cli.add_argument('--shot-power', type=int, choices=range(6), help='compare projectile positions and damage for this power level')
    args = cli.parse_args()
    with tempfile.TemporaryDirectory() as temp:
        work = Path(temp)
        runs = {}
        for label, binary, data, arcade in [('Saturn', args.saturn_binary, args.oubu_cue, False),
                                            ('ST-V', args.stv_binary, args.cartridge, True)]:
            runs[label] = sega(binary, data.resolve(), arcade, work / label, args.shot_power)
        # Load the libretro core after the native processes have exited. It
        # installs process-wide signal handlers on macOS.
        expected = playstation(args, work)
        for label, observed in runs.items():
            what = 'movement' if args.shot_power is None else f'power-{args.shot_power} primary shot'
            if observed != expected:
                frame = next(i for i, pair in enumerate(zip(observed, expected)) if pair[0] != pair[1])
                raise ValueError(f'{label} {what}, compared tick {frame}: Sega {observed[frame]}, PS {expected[frame]}')
            print(f'{label}: {what} matched the PlayStation on all {len(expected)} compared ticks.', flush=True)
