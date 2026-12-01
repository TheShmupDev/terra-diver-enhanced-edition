"""Deliver SDL pulses between two game samples and count the resulting Stage 1 player updates."""
import argparse
import os
from pathlib import Path
import re
import shlex
import shutil
import subprocess
import sys
import tempfile
import time

from stv_accuracy import CLOCK, menu

HERE = Path(__file__).resolve().parent


def wait_for(check, game, seconds=10):
    end = time.monotonic() + seconds
    while time.monotonic() < end and game.poll() is None:
        if check():
            return
        time.sleep(.01)
    raise RuntimeError('Game stopped or timed out waiting for Stage 1 input')


def check(binary, media, edition, pairs=8):
    arcade = edition != 'saturn'
    start = 3050 if arcade else 3964
    word, caller = ('060BDA1C', '06005FE8') if arcade else ('060C55A0', '06007F48')
    buttons = (1, 0x40) if arcade else (0x400, 0x8000)
    if arcade:
        steps = ','.join(f"{f}:{'X' if key == 'COIN' else key}" for f, key in sorted(menu(1).items()))
    else:
        steps = ','.join(s for s in (HERE / 'stage1.input').read_text().strip().split(',')
                         if int(s.partition(':')[0]) < 2980) + ',2980:A,2982:'
    with tempfile.TemporaryDirectory() as temp:
        work = Path(temp)
        lib = work / ('pad.dylib' if sys.platform == 'darwin' else 'pad.so')
        flags = []
        if shutil.which('pkg-config'):
            flags = shlex.split(subprocess.check_output(['pkg-config', '--cflags', 'sdl3'], text=True))
        if sys.platform == 'darwin':
            # Resolve SDL against the game, including builds with their own bundled library.
            flags += ['-dynamiclib', '-undefined', 'dynamic_lookup']
        else:
            flags += ['-shared', '-lSDL3', '-ldl']
            if shutil.which('pkg-config'):
                flags += shlex.split(subprocess.check_output(['pkg-config', '--libs-only-L', 'sdl3'], text=True))
        subprocess.run(['cc', '-fPIC', HERE / 'controls_pad.c', '-o', lib, *flags], check=True)
        fifo = work / 'controller'
        os.mkfifo(fifo)
        cfg = work / 'settings.ini'
        cfg.write_text('[gamepad]\na = x, righttrigger\nz = leftshoulder\n')
        tape = work / 'input.txt'
        cmd = [binary, '--cartridge' if arcade else '--cue', media, '--settings', cfg, '--save', '-',
               '--out', work, '--scale', '1', '--record-input', tape, '--input', steps, '--resume', str(start), '--clock', CLOCK,
               '--watch', f'{word}:{int(word, 16) + 1:08X}', '--watch-vblanks', f'{start}:99999']
        if edition == 'enhanced':
            cmd.append('--enhanced')
        env = {**os.environ, 'SDL_VIDEO_DRIVER': 'dummy', 'SDL_AUDIO_DRIVER': 'dummy', 'SDL_RENDER_DRIVER': 'software',
               'TERRA_QA_CONTROLLERS': str(fifo),
               'DYLD_INSERT_LIBRARIES' if sys.platform == 'darwin' else 'LD_PRELOAD': str(lib)}
        log = work / 'game.log'
        player = re.compile(rf'store16 {word} = ([0-9A-F]{{4}}) in \S+ \(pr {caller}, VBlank (\d+)')
        with fifo.open('r+b', buffering=0) as pad, log.open('wb') as writer, subprocess.Popen(
                cmd, env=env, cwd=work, stdout=writer, stderr=writer) as game:
            try:
                wait_for(lambda: 'resumed at VBlank' in log.read_text(errors='replace'), game, 100)
                pad.write(b'+\0\0')
                wait_for(lambda: 'QA Flight Pad' in log.read_text(errors='replace'), game)
                def words(offset):
                    with log.open('rb') as f:
                        f.seek(offset)
                        return player.findall(f.read().decode(errors='replace'))
                for name, pulse, bit in [('keyboard', b'k\0\x1d', buttons[0]),
                                         ('button', b'b\0\x02u\0\x02', buttons[0]),
                                         ('trigger', b't\0\x01t\0\0', buttons[0]),
                                         ('stick', b'h\0\x64h\0\0', buttons[1])]:
                    hits = 0
                    for _ in range(pairs):
                        offset = log.stat().st_size
                        pad.write(pulse)
                        wait_for(lambda: len(words(offset)) >= 5, game)
                        values = [int(word, 16) & bit for word, _ in words(offset)]
                        if values.count(bit) == 1 and values[-1] == 0:
                            hits += 1
                    print(f'{edition} {name}: {hits}/{pairs} taps reached exactly one player update', flush=True)
                    if hits != pairs:
                        raise AssertionError(f'{edition} lost or repeated {name} input')
                pad.write(b'+\x01\0')
                wait_for(lambda: 'QA Arcade Pad' in log.read_text(errors='replace'), game)
                offset = tape.stat().st_size
                # Both pads press and release in one event pump, before either port is read.
                pad.write(b'b\0\x02u\0\x02b\x01\x02u\x01\x02')
                def changes():
                    with tape.open('rb') as f:
                        f.seek(offset)
                        return re.findall(rb'(\d+):(2\.)?(A?),', f.read())
                wait_for(lambda: len(changes()) >= 4, game)
                first = int(changes()[0][0])
                observed = [(int(field) - first, slot, button) for field, slot, button in changes()]
                if observed != [(0, b'', b'A'), (0, b'2.', b'A'), (1, b'', b''), (1, b'2.', b'')]:
                    raise AssertionError(f'{edition} two-player tap fields {observed}')
                print(f'{edition}: both ports recorded the tap and release on the same fields', flush=True)
            finally:
                game.terminate()
                game.wait(timeout=10)


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('edition', choices=['saturn', 'stv', 'enhanced'])
    parser.add_argument('binary', type=Path)
    parser.add_argument('media', type=Path)
    args = parser.parse_args()
    check(args.binary.resolve(), args.media.resolve(), args.edition)
