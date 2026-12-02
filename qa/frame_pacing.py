"""Measure Stage 1 SDL presentation intervals and pad-sample age on a dummy display."""
import argparse
import math
import os
from pathlib import Path
import shlex
import statistics
import subprocess
import sys
import tempfile

from stv_accuracy import CLOCK, menu

HERE = Path(__file__).resolve().parent


def measure(edition, binary, media, count):
    arcade = edition != 'saturn'
    if arcade:
        steps = [f"{field}:{'X' if key == 'COIN' else key}" for field, key in sorted(menu(1).items())]
    else:
        steps = [s for s in (HERE / 'stage1.input').read_text().strip().split(',')
                 if int(s.partition(':')[0]) < 2980] + ['2980:A', '2982:']
    start = 3050 if arcade else 3964
    with tempfile.TemporaryDirectory() as directory:
        work = Path(directory)
        trace = work / 'frames'
        mac = sys.platform == 'darwin'
        lib = work / ('timing.dylib' if mac else 'timing.so')
        cflags = shlex.split(subprocess.check_output(['pkg-config', '--cflags', 'sdl3'], text=True))
        ldflags = ['-dynamiclib', '-undefined', 'dynamic_lookup'] if mac else ['-shared', '-ldl']
        subprocess.run(['cc', '-O2', '-fPIC', *cflags, HERE / 'frame_pacing.c', '-o', lib, *ldflags], check=True)
        env = {**os.environ, 'SDL_VIDEO_DRIVER': 'dummy', 'SDL_AUDIO_DRIVER': 'dummy',
               'SDL_RENDER_DRIVER': 'software', 'TERRA_FRAME_TRACE': str(trace),
               'DYLD_INSERT_LIBRARIES' if mac else 'LD_PRELOAD': str(lib)}
        cmd = [binary, '--cartridge' if arcade else '--cue', media, '--settings', '-', '--save', '-',
               '--input', ','.join(steps), '--clock', CLOCK, '--scale', '1', '--out', work,
               '--resume', str(start), '--vblanks', str(start + 20 + count)]
        if edition == 'enhanced':
            cmd.append('--enhanced')
        subprocess.run(cmd, env=env, cwd=work, check=True, stdout=subprocess.DEVNULL)
        rows = [tuple(map(int, row.split())) for row in trace.read_text().splitlines()][-count - 1:]
        if len(rows) != count + 1 or any(not sample or sample > shown for shown, sample in rows):
            raise RuntimeError('Missing presentations or pad samples during gameplay.')
    intervals = [(b[0] - a[0]) / 1e6 for a, b in zip(rows, rows[1:])]
    ages = [(shown - sample) / 1e6 for shown, sample in rows[1:]]
    for name, values in [('Presentation interval', intervals), ('Pad sample to presentation', ages)]:
        values.sort()
        p95 = values[math.ceil(count * .95) - 1]
        p99 = values[math.ceil(count * .99) - 1]
        print(f'{name} ({count} frames): mean {statistics.mean(values):.2f} ms, '
              f'median {statistics.median(values):.2f} ms, p95 {p95:.2f} ms, p99 {p99:.2f} ms')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('edition', choices=('saturn', 'stv', 'enhanced'))
    for name in ('binary', 'media'):
        parser.add_argument(name, type=lambda path: Path(path).resolve(strict=True))
    parser.add_argument('--frames', type=int, default=360)
    args = parser.parse_args()
    if args.frames < 1:
        parser.error('--frames must be positive')
    measure(args.edition, args.binary, args.media, args.frames)
