"""Compare Stage 1 movement, a primary-shot volley or an untargeted bomb with the PlayStation disc."""
import argparse
import ctypes
from pathlib import Path
import shutil
import struct
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[2]
sys.path[:0] = [str(ROOT), str(ROOT / 'vendor/saturn-recomp/src')]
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


# The consoles poll at different points. Press one update earlier on PlayStation
# to launch on gameplay update 221 on all three machines.
LAUNCH = 221
BOMB_SEED = 17947


def bomb_entities(data, endian, stride, callbacks, position, damage):
    entities = []
    for offset in range(0, len(data), stride):
        callback = struct.unpack_from(endian + 'I', data, offset + 4)[0]
        if data[offset] and callback in callbacks:
            motion = struct.unpack_from(endian + '6i', data, offset + position)
            entities.append((offset // stride, callbacks.index(callback), data[offset + 2],
                             data[offset + damage], *motion))
    return entities


def attack(samples, bomb):
    active = [tick for tick, rows in sorted(samples.items()) if rows]
    if not active or active[0] != LAUNCH or max(samples) - active[-1] < 4:
        raise ValueError('The attack did not launch on the expected update and retire within the capture.')
    if sorted(samples) != list(range(218, (350 if bomb else 275) + 1)):
        raise ValueError('The replay missed a gameplay update.')
    if bomb and not any(role == 1 and damage for rows in samples.values()
                        for _, role, _, damage, *_ in rows):
        raise ValueError('The bomb did not produce damaging fragments.')
    return [samples[tick] for tick in range(LAUNCH, active[-1] + 2)]


def playstation(args, work):
    from replay_rank import BUTTONS, PlayStation, menu
    shutil.copyfile(args.bios, work / 'scph5500.bin')
    keys = {**BUTTONS, 'UP': 4}
    start = menu(1)
    game = PlayStation(str(args.core.resolve()), str(work), str(args.disc.resolve()), ports=1,
                       save_dir=str(work), options={'pcsx_rearmed_bios': 'auto', 'pcsx_rearmed_drc': 'disabled'})
    try:
        ram = game.lib.retro_get_memory_data(2)
        positions = {}
        end = 350 if args.bomb else 275
        for frame in range(6000):
            if frame in start:
                key = start[frame]
                game.pads[0] = set() if key == 'NONE' else {keys[key]}
            game.run()
            tick = ctypes.c_uint32.from_address(ram + 0x4e010).value
            if frame > 2200 and 218 <= tick <= end and tick not in positions and ctypes.c_uint8.from_address(ram + 0x4e178).value == 6:
                if args.bomb:
                    if tick in (219, 225):
                        game.pads[0] = {9} if tick == 219 else set()  # Triangle, Bomb
                    pool = ctypes.string_at(ram + 0x5cdb0 + 16 * 256, 84 * 256)
                    positions[tick] = bomb_entities(pool, '<', 256, (0x800d0604, 0x800d0af0), 0x40, 0xd8)
                    if tick == LAUNCH:
                        ctypes.c_uint32.from_address(ram + 0x115d70).value = BOMB_SEED
                elif args.shot_power is not None:
                    if tick == 219:
                        ctypes.c_uint8.from_address(ram + 0x4e018).value = args.shot_power
                        game.pads[0] = {1}  # Square, Shot/Web
                    pool = ctypes.string_at(ram + 0x5cdb0 + 16 * 256, 44 * 256)
                    positions[tick] = shots(pool, '<', 256, 0x800d63b4, 0x40, 0xd8)
                else:
                    positions[tick] = struct.unpack('<ii', ctypes.string_at(ram + 0x5dbf0, 8))
                    game.pads[0] = {keys[k] for k in direction(tick).split('+') if k}
                if tick == end:
                    break
        return positions
    finally:
        game.close()


def tracking_target(age):
    vx = 0x6400 if age % 46 < 22 else -0x9500
    y = (10 << 16) + age * 0xb300 if age <= 154 else 384 << 16
    return ((90 << 16) + age * vx, y, (20 << 16) + age * 0x3000, vx, 0xb300, 0x3000)


def start_tracking(game, pool, shot_callback, web_callback, beam):
    # Reuse the real primary shot the game allocated this tick. A controlled
    # target in unused low work RAM gives both Sega programs the same input.
    target = 0x00270000
    bank = game.read(pool + 16 * 192, 44 * 192)
    slot = next(i for i in range(44) if bank[i * 192] and
                struct.unpack_from('>I', bank, i * 192 + 4)[0] == shot_callback)
    address = pool + (16 + slot) * 192
    shot = bytearray(192)
    shot[0], shot[2], shot[0x99] = bank[slot * 192], 1, 1
    struct.pack_into('>III', shot, 4, web_callback, target, target)
    struct.pack_into('>9i', shot, 0x34, 10 << 16, 150 << 16, 0, 0, 0, 0, 7 << 16, 130 << 16, 3 << 16)
    struct.pack_into('>HH', shot, 0x78, 0 if beam else 2, 60 if beam else 0)
    struct.pack_into('>I', shot, 0x88, target + 192)
    game.write(address, shot)
    entity = bytearray(192)
    entity[0], entity[2], entity[0x90] = 1, 1, 0x20
    game.write(target, entity + bytes([1]) + bytes(7))
    return address, target


def sega(binary, data, arcade, work, power, bomb, tracking=None):
    if arcade:
        args = ['--oubu', '--cartridge', str(data)]
        replay = '1950:X,1960:,2050:START,2060:,2160:RIGHT,2165:,2270:A,2280:,2700:A,2800:'
        clock, position, capacity = 0x060bd9a8, 0x060bd9cc, 0x060c1076
        pool, callback, level = 0x0607b9c0, 0x06016efa, 0x060bd9f2
        callbacks, rng = (0x060182fa, 0x06017b56), 0x06078834
        homing_callback, beam_callback = 0x0601d4fc, 0x0601c506
    else:
        args = ['--cue', str(data), '--cheat', saturn_tables(data), '--fast-drive']
        replay = '1450:START,1517:,1670:START,1680:,1850:A,1860:,1970:RIGHT,1980:,2050:A,2060:,2290:A,2300:'
        clock, position, capacity = 0x060c552c, 0x060c554c, 0x060c8bfa
        pool, callback, level = 0x0607def8, 0x060192a8, 0x060c5572
        callbacks, rng = (0x0601a6f2, 0x06019f18), 0x0607ad6c
        homing_callback, beam_callback = 0x060205bc, 0x0601f5ca
    args += ['--input', replay, '--headless', '--settings', '-', '--save', '-', '--clock', '1997-01-28T12:00:00']
    positions = {}
    with agent.start(str(binary.resolve()), args, str(work)) as game:
        game.step(2400)
        beam = tracking == 'beam'
        end = 350 if bomb else 275
        if tracking:
            end = LAUNCH + (32 if beam else 155)
        for _ in range(2500):
            game.step()
            tick = game.read32(clock)
            if 218 <= tick <= end and tick not in positions:
                if game.read(capacity, 2) != bytes([0, 9]):
                    raise ValueError('The replay did not select Ōbu.')
                if tracking:
                    if tick == 220:
                        game.pad('A')
                    if tick == LAUNCH:
                        web = beam_callback if beam else homing_callback
                        address, target = start_tracking(game, pool, callback, web, beam)
                        game.pad('')
                    if tick >= LAUNCH:
                        age = tick - LAUNCH
                        obj = game.read(address, 192)
                        status = game.read(target + 192, 1)[0] if beam else int.from_bytes(obj[0x70:0x72], 'big')
                        positions[tick] = (obj[2], status, *struct.unpack_from('>6i', obj, 0x34))
                        motion = list(tracking_target(age + 1))
                        if beam and age + 1 >= 31:
                            motion[1] = (384 << 16) - int(age + 1 == 31)
                        game.write(target + 0x34, struct.pack('>6i', *motion))
                    else:
                        positions[tick] = None
                elif bomb:
                    if tick in (220, 225):
                        game.pad('B' if tick == 220 else '')
                    entities = game.read(pool + 16 * 192, 84 * 192)
                    positions[tick] = bomb_entities(entities, '>', 192, callbacks, 0x34, 0x98)
                    if tick == LAUNCH:
                        game.write(rng, BOMB_SEED.to_bytes(4, 'big'))
                elif power is None:
                    positions[tick] = struct.unpack('>ii', game.read(position, 8))
                    game.pad(direction(tick))
                else:
                    if tick == 220:
                        game.write(level, bytes([power]))
                        game.pad('A')
                    positions[tick] = shots(game.read(pool + 16 * 192, 44 * 192), '>', 192, callback, 0x34, 0x98)
                if tick == end:
                    break
    return positions


if __name__ == '__main__':
    cli = argparse.ArgumentParser(description=__doc__)
    for name in ('disc', 'core', 'bios', 'saturn_binary', 'oubu_cue', 'stv_binary', 'cartridge'):
        cli.add_argument(name, type=Path)
    mode = cli.add_mutually_exclusive_group()
    mode.add_argument('--bomb', action='store_true', help='compare the untargeted bomb through its last fragment')
    mode.add_argument('--shot-power', type=int, choices=range(6), help='compare projectile positions and damage for this power level')
    args = cli.parse_args()
    with tempfile.TemporaryDirectory() as temp:
        work = Path(temp)
        runs = {}
        for label, binary, data, arcade in [('Saturn', args.saturn_binary, args.oubu_cue, False),
                                            ('ST-V', args.stv_binary, args.cartridge, True)]:
            runs[label] = sega(binary, data.resolve(), arcade, work / label, args.shot_power, args.bomb)
        # Load the libretro core after the native processes have exited. It
        # installs process-wide signal handlers on macOS.
        def measured(samples):
            if args.bomb or args.shot_power is not None:
                return attack(samples, args.bomb)
            return displacements(samples)

        expected = measured(playstation(args, work))
        for label, samples in runs.items():
            observed = measured(samples)
            what = 'untargeted bomb' if args.bomb else ('movement' if args.shot_power is None
                                                        else f'power-{args.shot_power} primary shot')
            for index, (actual, original) in enumerate(zip(observed, expected)):
                if actual != original:
                    raise ValueError(f'{label} {what}, compared tick {index}: Sega {actual}, PS {original}')
            if len(observed) != len(expected):
                raise ValueError(f'{label} {what} lasted {len(observed)} updates, PS {len(expected)}.')
            print(f'{label}: {what} matched the PlayStation on all {len(expected)} compared ticks.', flush=True)
