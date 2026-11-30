"""Compare live Ōbu rank with the Japanese PlayStation disc, by game tick."""
import argparse
import csv
import ctypes
import hashlib
import os
from pathlib import Path
import subprocess
import sys
import tempfile
import tomllib

from rank import ROOT, SCENE, STAGE, DIFFICULTY, TIMER, ACCUMULATED, BASE, POWER, FINAL, LEVELS, ACTIVE, qa_executable
from saturnrecomp.reference import Core, DEVICE_JOYPAD, MEMORY_SYSTEM_RAM

RNG = 0x80115d70
FIELDS = (0x800d7194, SCENE, STAGE, DIFFICULTY, 0x8004e1a4, 0x8004e010, TIMER,
          ACCUMULATED, BASE, POWER, FINAL, LEVELS, ACTIVE, RNG)
BUTTONS = {'CIRCLE': 8, 'LEFT': 6, 'RIGHT': 7, 'DOWN': 5, 'START': 3, 'SELECT': 2}


class PlayStation(Core):
    def _input(self, port, device, index, ident):
        if port or device != DEVICE_JOYPAD:
            return 0
        if ident == 256:
            return sum(1 << i for i in self.pads[0])
        return int(ident in self.pads[0])

    def _video(self, *args):
        pass

    def _batch(self, data, frames):
        return frames

    def _sample(self, left, right):
        pass


def menu(stage):
    presses = {280: 'START', 480: 'START', 680: 'START'}
    if stage == 1:
        presses.update({1160: 'START', 1650: 'LEFT', 1710: 'CIRCLE'})
    else:
        presses[1160] = 'SELECT'
        sequence = ['DOWN'] * 2 + ['LEFT'] * 3 + ['RIGHT'] * 8 + ['LEFT'] * 5 + ['RIGHT'] * 7 + ['LEFT'] * 4
        presses.update((1220 + i * 16, key) for i, key in enumerate(sequence))
        # The original stage-select code leaves the cursor on stage seven.
        steps = 7 - stage
        presses.update((1700 + i * 16, 'LEFT') for i in range(steps))
        offset = steps * 16
        presses.update({1744 + offset: 'CIRCLE', 2200 + offset: 'LEFT', 2260 + offset: 'CIRCLE'})
    return {**presses, **{frame + 4: 'NONE' for frame in presses}}


def compare(stage, native, original):
    last = max(original)
    if min(last, max(native)) < 1024 or native[max(native)][8] or original[last][8]:
        raise RuntimeError(f'Stage {stage} did not reach the last ship loss in both runs.')
    if max(native) != last:
        raise RuntimeError(f'Stage {stage} last loss: original tick {last}, native tick {max(native)}')
    for tick in range(1, last + 1):
        n, o = native[tick], original[tick]
        if n != o:
            raise RuntimeError(f'Stage {stage}, tick {tick}: original {o}, native {n}')
    print(f'Stage {stage}: matched through last loss at tick {last}, rank {o[6]}.', flush=True)


def replay_sample(stage, difficulty, column, values):
    # Timer, rank and player state on all stages. Stage one also tracks the
    # gameplay RNG used to choose the boss's movement before the last loss.
    return (difficulty, column, *values[:8 if stage == 1 else 7])


def run_stage(stage, binary, config, cue, core_path, bios_dir, work, beetle=False):
    events = menu(stage)
    pad = work / 'pad.txt'
    pad.write_text(''.join(f'{f} {key}\n' for f, key in sorted(events.items())))
    trace = work / 'native.csv'
    with (work / 'native.log').open('w') as log:
        run = subprocess.run([qa_executable(binary, work), '--game', config, '--disc', cue, '--no-launcher', '--hidden-window',
                        '--renderer', 'software', '--memcard-dir', work / 'saves', '--input-script', pad,
                        '--exit-at-frame', '7500'], cwd=work, stdout=log, stderr=subprocess.STDOUT,
                       env={**os.environ, 'TERRA_RANK_CSV': str(trace), 'SDL_AUDIODRIVER': 'dummy'})
    if run.returncode:
        raise RuntimeError((work / 'native.log').read_text(errors='replace')[-1500:])
    native = {}
    seeds = None
    last_press = max(events)
    with trace.open() as samples:
        for row in csv.reader(samples):
            frame, signature, scene, index, difficulty, column, tick, *values = map(int, row)
            if signature != 0x3c038005 or scene & 255 != 6 or index != stage - 1 or frame <= last_press:
                continue
            if tick == 0 and values[-2] and seeds is None:
                seeds = values[-2:]
            if tick:
                native.setdefault(tick, replay_sample(stage, difficulty, column, values))
    if seeds is None or not native or len(native) != max(native):
        raise RuntimeError(f'Stage {stage} native run has missing game ticks or initial RNG state.')
    if beetle:
        # The two cores reach the title and pilot screens on different VBlanks.
        presses = {280: 'START', 480: 'START', 680: 'START', 1160: 'START',
                   1680: 'START', 2290: 'LEFT', 2350: 'CIRCLE'}
        events = {**presses, **{frame + 4: 'NONE' for frame in presses}}
        last_press = max(events)
        options = {'beetle_psx_skip_bios': 'enabled', 'beetle_psx_cd_access_method': 'precache'}
    else:
        options = {'pcsx_rearmed_bios': 'auto', 'pcsx_rearmed_show_bios_bootlogo': 'disabled',
                   'pcsx_rearmed_drc': 'disabled', 'pcsx_rearmed_region': 'NTSC'}
    ref = PlayStation(str(core_path), str(bios_dir), str(cue), ports=1, save_dir=str(work), options=options)
    try:
        ram = ref.lib.retro_get_memory_data(MEMORY_SYSTEM_RAM)
        if not ram or ref.lib.retro_get_memory_size(MEMORY_SYSTEM_RAM) != 0x200000:
            raise RuntimeError('Expected 2 MiB of PlayStation main RAM.')
        words = [ctypes.c_uint32.from_address(ram + (addr & 0x1fffff)) for addr in FIELDS]
        retail_rand = ctypes.c_uint32.from_address(ram + 0x9010)
        seeded = False
        original = {}
        active = False
        for frame in range(8500):
            if frame in events:
                button = events[frame]
                ref.pads[0] = set() if button == 'NONE' else {BUTTONS[button]}
            ref.run()
            signature, scene, index, difficulty, column, tick, *values = (w.value for w in words)
            if signature != 0x3c038005 or scene & 255 != 6 or index != stage - 1 or frame <= last_press:
                continue
            if tick == 0 and values[-1] and not seeded:
                # The original draws the stage seed from BIOS rand(). Align both
                # generators once before tick 1. Never write a rank or player field.
                words[-1].value, retail_rand.value = seeds
                seeded = True
            if tick == 0 or tick in original:
                continue
            if not seeded or tick != len(original) + 1:
                raise RuntimeError(f'Stage {stage} reference skipped a game tick or its initial seed.')
            original[tick] = replay_sample(stage, difficulty, column, values)
            if active and values[6] == 0:
                compare(stage, native, original)
                return
            active |= bool(values[6])
        raise RuntimeError(f'Stage {stage} reference did not reach the last ship loss.')
    finally:
        ref.close()


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('binary', type=Path, help='QA binary configured with rank.cmake')
    parser.add_argument('core', type=Path, help='PlayStation libretro library (default PCSX ReARMed)')
    parser.add_argument('bios', type=Path, help='Japanese SCPH-5500 BIOS file from your console')
    parser.add_argument('--project', type=Path, default=ROOT / 'private/psx-special/TerraDiverSpecial')
    parser.add_argument('--stages', type=int, choices=range(1, 8), nargs='+')
    parser.add_argument('--beetle', action='store_true', help='use the Stage 1 Beetle PSX reference route')
    args = parser.parse_args()
    if args.stages is None:
        args.stages = [1] if args.beetle else list(range(1, 8))
    if args.beetle and args.stages != [1]:
        parser.error('The Beetle reference route covers Stage 1.')
    # Isolate libretro's process-wide callbacks and signal handlers per boot.
    if len(args.stages) > 1:
        for stage in args.stages:
            subprocess.run([sys.executable, __file__, args.binary, args.core, args.bios,
                            '--project', args.project, '--stages', str(stage)], check=True)
        return
    bios = args.bios.read_bytes()
    if hashlib.sha1(bios).hexdigest() != 'b05def971d8ec59f346f2d9ac21fb742e3eb6917':
        parser.error('Expected Japanese SCPH-5500 BIOS.')
    config = args.project.resolve() / 'game.toml'
    cue = config.parent / tomllib.loads(config.read_text(encoding='utf-8'))['game']['disc']
    with tempfile.TemporaryDirectory() as temp:
        work = Path(temp)
        (work / 'scph5500.bin').write_bytes(bios)
        run_stage(args.stages[0], args.binary.resolve(), config, cue, args.core.resolve(), work, work, args.beetle)


if __name__ == '__main__':
    main()
