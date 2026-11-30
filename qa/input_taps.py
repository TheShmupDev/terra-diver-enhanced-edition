"""Check short keyboard and SDL gamepad presses at the Stage 1 player and in the saved input tape."""
import argparse
import os
from pathlib import Path
import random
import re
import subprocess
import tempfile
import time

from Xlib import X, XK, display
from Xlib.ext import xtest

from input_latency import wait_for

HERE = Path(__file__).resolve().parent


def check(binary, cue, count):
    screen = display.Display()
    try:
        with tempfile.TemporaryDirectory() as temp:
            work = Path(temp)
            library, fifo = work / 'pad.so', work / 'pad.fifo'
            subprocess.run(['cc', '-shared', '-fPIC', HERE / 'controls_pad.c', '-o', library, '-lSDL3', '-ldl'],
                           check=True)
            os.mkfifo(fifo)
            log, tape, settings = work / 'game.log', work / 'input.txt', work / 'settings.ini'
            settings.write_text('[keyboard]\na = V\n[display]\nvsync = off\n')
            args = [binary, '--cue', cue, '--fast-drive', '--save', '-', '--settings', settings,
                    '--clock', '1997-01-28T12:00:00', '--input', '@' + str(HERE / 'stage1.input'),
                    '--resume', '2980', '--scale', '1', '--watch', '060C55A0:060C55A1',
                    '--watch-vblanks', '2980:99999', '--record-input', tape, '--out', work]
            env = {**os.environ, 'SDL_AUDIODRIVER': 'dummy', 'SDL_RENDER_DRIVER': 'software',
                   'LD_PRELOAD': str(library), 'TERRA_QA_CONTROLLERS': str(fifo)}
            with fifo.open('r+b', buffering=0) as pad, log.open('w') as writer, subprocess.Popen(
                    args, env=env, stdout=writer, stderr=writer) as game:
                try:
                    wait_for(lambda: 'resumed at VBlank' in log.read_text(), game, 45)
                    win = next(w for w in screen.screen().root.query_tree().children if w.get_wm_name() == 'Terra Diver')
                    win.set_input_focus(X.RevertToParent, X.CurrentTime)
                    screen.sync()
                    pad.write(b'+\0\0')
                    wait_for(lambda: 'QA Flight Pad' in log.read_text(), game, 5)
                    time.sleep(0.1)
                    first_sample = log.stat().st_size
                    key = screen.keysym_to_keycode(XK.string_to_keysym('v'))
                    for source in ('keyboard', 'gamepad'):
                        rng = random.Random(10616)
                        start_log, start_tape = log.stat().st_size, tape.stat().st_size
                        for _ in range(count):
                            time.sleep(rng.uniform(0.045, 0.075))
                            for down in (True, False):
                                if source == 'keyboard':
                                    xtest.fake_input(screen, X.KeyPress if down else X.KeyRelease, key)
                                    screen.sync()
                                else:
                                    # SDL gamepad west, mapped to Saturn A in the default profile.
                                    pad.write(bytes((ord('b' if down else 'u'), 0, 2)))
                                if down:
                                    time.sleep(0.002)
                        time.sleep(0.1)
                        words = re.findall(rb'store16 060C55A0 = ([0-9A-F]{4}) in ', log.read_bytes()[start_log:])
                        held = [False] + [bool(int(word, 16) & 0x0400) for word in words]
                        presses = sum(b and not a for a, b in zip(held, held[1:]))
                        releases = sum(a and not b for a, b in zip(held, held[1:]))
                        recorded = re.findall(rb'\d+:([^,]*),', tape.read_bytes()[start_tape:])
                        if (presses, releases) != (count, count) or recorded != [b'A', b''] * count:
                            raise AssertionError(f'{source}: {count} taps, {presses} player presses, '
                                                 f'{releases} releases, {len(recorded)} recorded changes')
                        print(f'{source}: {count} short taps reached the player and replay tape exactly once.')
                finally:
                    game.terminate()
                    game.wait(timeout=5)
            pattern = rb'store16 060C55A0 = ([0-9A-F]{4}) in \S+ \(pr 06007F48, VBlank (\d+)\)'
            live = re.findall(pattern, log.read_bytes()[first_sample:])
            first, last = int(live[0][1]), int(live[-1][1])
            replay = subprocess.run([binary, '--cue', cue, '--headless', '--save', '-', '--settings', settings,
                                     '--fast-drive', '--clock', '1997-01-28T12:00:00', '--input', '@' + str(tape),
                                     '--watch', '060C55A0:060C55A1', '--watch-vblanks', f'{first}:{last}',
                                     '--vblanks', str(last + 1), '--out', work],
                                    stdout=subprocess.PIPE, stderr=subprocess.STDOUT, timeout=60, check=True)
            if re.findall(pattern, replay.stdout) != live:
                raise AssertionError('The recorded tape did not reproduce the live player input on the same fields.')
            print(f'Replay reproduced the player input on all {len(live)} observed updates.')
    finally:
        screen.close()


if __name__ == '__main__':
    cli = argparse.ArgumentParser(description=__doc__)
    cli.add_argument('binary', type=Path)
    cli.add_argument('cue', type=Path)
    cli.add_argument('--pairs', type=int, default=32)
    options = cli.parse_args()
    if options.pairs < 1:
        cli.error('--pairs must be positive')
    check(options.binary.resolve(), options.cue.resolve(), options.pairs)
