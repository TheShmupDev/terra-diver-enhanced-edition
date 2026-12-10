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


def measure(edition, binary, media, count, picture, crt, scale, assert_sound):
    arcade = edition != 'saturn'
    if arcade:
        steps = [f"{field}:{'X' if key == 'COIN' else key}" for field, key in sorted(menu(1).items())]
    else:
        steps = [s for s in (HERE / 'stage1.input').read_text().strip().split(',')
                 if int(s.partition(':')[0]) < 2980] + ['2980:A', '2982:']
    start = 3050 if arcade else 3964
    with tempfile.TemporaryDirectory() as directory:
        work = Path(directory)
        trace, audio_trace = work / 'frames', work / 'audio'
        settings = work / 'display.ini'
        settings.write_text(f'[display]\nvsync = off\npicture_scale = {picture}\ncrt_filter = {crt}\n')
        mac = sys.platform == 'darwin'
        lib = work / ('timing.dylib' if mac else 'timing.so')
        cflags = shlex.split(subprocess.check_output(['pkg-config', '--cflags', 'sdl3'], text=True))
        ldflags = ['-dynamiclib', '-undefined', 'dynamic_lookup'] if mac else ['-shared', '-ldl']
        subprocess.run(['cc', '-O2', '-fPIC', *cflags, HERE / 'frame_pacing.c', '-o', lib, *ldflags], check=True)
        env = {**os.environ, 'SDL_VIDEO_DRIVER': 'dummy', 'SDL_AUDIO_DRIVER': 'dummy',
               'SDL_RENDER_DRIVER': 'software', 'TERRA_FRAME_TRACE': str(trace), 'TERRA_AUDIO_TRACE': str(audio_trace),
               'DYLD_INSERT_LIBRARIES' if mac else 'LD_PRELOAD': str(lib)}
        cmd = [binary, '--cartridge' if arcade else '--cue', media, '--settings', settings, '--save', '-',
               '--input', ','.join(steps), '--clock', CLOCK, '--scale', str(scale), '--out', work,
               '--resume', str(start), '--vblanks', str(start + 20 + count)]
        if edition == 'enhanced':
            cmd.append('--enhanced')
        run = subprocess.run(cmd, env=env, cwd=work, check=True, stdout=subprocess.DEVNULL,
                             stderr=subprocess.PIPE, text=True)
        for line in run.stderr.splitlines():
            if 'audio stream:' in line or 'CRT:' in line:
                print(line.strip())
        silence = len(audio_trace.read_text().splitlines()) if audio_trace.exists() else 0
        print(f'Artificial 50 ms silent chunks: {silence}')
        if assert_sound and (silence or 'audio stream:' not in run.stderr):
            raise RuntimeError('Expected an active audio stream with no synthetic silence padding.')
        rows = [tuple(map(int, row.split())) for row in trace.read_text().splitlines()][-count - 1:]
        if len(rows) != count + 1 or any(not 0 < sample <= submit <= returned
                                         for returned, sample, submit in rows):
            raise RuntimeError('Missing presentations or pad samples during gameplay.')
    intervals = [(b[0] - a[0]) / 1e6 for a, b in zip(rows, rows[1:])]
    ages = [(returned - sample) / 1e6 for returned, sample, _ in rows[1:]]
    submits = [(b[2] - a[2]) / 1e6 for a, b in zip(rows, rows[1:])]
    durations = [(returned - submit) / 1e6 for returned, _, submit in rows[1:]]
    for name, values in [('Presentation interval', intervals), ('Pad sample to presentation', ages),
                         ('App submit interval', submits),
                         ('Time in SDL_RenderPresent', durations)]:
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
    parser.add_argument('--picture-scale', choices=('tv', 'integer-4x3', 'integer', 'square-fit'), default='tv')
    parser.add_argument('--crt', choices=('off', 'lottes-fast', 'royale'), default='off')
    parser.add_argument('--scale', type=int, default=1)
    parser.add_argument('--assert-sound', action='store_true')
    args = parser.parse_args()
    if args.frames < 1 or args.scale < 1:
        parser.error('--frames and --scale must be positive')
    measure(args.edition, args.binary, args.media, args.frames, args.picture_scale,
            args.crt, args.scale, args.assert_sound)
