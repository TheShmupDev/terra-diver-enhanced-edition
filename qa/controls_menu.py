"""Test the interactive controls editor on a private Linux Xvfb display."""

import argparse
import configparser
import os
import re
import subprocess
import tempfile
import time
from pathlib import Path

from input_latency import wait_for
from Xlib import XK, X, display
from Xlib.ext import xtest


def check(binary, cue, screenshot=None):
    x = display.Display()
    with tempfile.TemporaryDirectory() as tmp:
        work = Path(tmp)
        library = work / 'qa-pad.so'
        subprocess.run(
            [
                'cc',
                '-shared',
                '-fPIC',
                str(Path(__file__).with_name('controls_pad.c')),
                '-o',
                str(library),
                '-lSDL3',
                '-ldl',
            ],
            check=True,
        )
        fifo = work / 'pads'
        os.mkfifo(fifo)
        settings = work / 'settings.ini'
        settings.write_text(
            '[keyboard]\na = Z, V\nb = X\n[gamepad]\nb = y\nx = a\n[display]\nvsync = off\n', encoding='utf-8'
        )

        def ini():
            config = configparser.ConfigParser()
            config.read(settings)
            return config

        with fifo.open('r+b', buffering=0) as pipe:

            def pad(op, button=0, slot=0):
                pipe.write(bytes([ord(op), slot, button]))
                time.sleep(0.07)

            def press(button, slot=0):
                pad('b', button, slot)
                pad('u', button, slot)

            def key(name, held=None):
                code = x.keysym_to_keycode(XK.string_to_keysym(name))
                for event in [held] if held else [X.KeyPress, X.KeyRelease]:
                    xtest.fake_input(x, event, code)
                    x.sync()
                time.sleep(0.08)

            def menu():
                key('Escape')
                key('Right')
                key('Return')

            def resume():
                key('Escape')
                key('Escape')

            fixture = {
                **os.environ,
                'LD_PRELOAD': str(library),
                'TERRA_QA_CONTROLLERS': str(fifo),
                'SDL_AUDIODRIVER': 'dummy',
                'SDL_RENDER_DRIVER': 'software',
            }
            record, log = work / 'inputs.txt', work / 'game.log'
            for launch in range(3):
                args = [
                    str(binary.resolve()),
                    '--cue',
                    str(cue.resolve()),
                    '--fast-drive',
                    '--save',
                    '-',
                    '--settings',
                    str(settings),
                    '--input',
                    '@' + str(Path(__file__).with_name('stage1.input').resolve()),
                    '--resume',
                    '3260',
                    '--scale',
                    '3',
                    '--record-input',
                    str(record),
                    '--clock',
                    '1997-01-28T12:00:00',
                    '--out',
                    tmp,
                ]
                with (
                    log.open('wb') as out,
                    subprocess.Popen(args, stdout=out, stderr=out, env=fixture) as game,
                ):
                    try:
                        wait_for(lambda: 'resumed at VBlank' in log.read_text(), game, 60)
                        win = next(
                            w
                            for w in x.screen().root.query_tree().children
                            if w.get_wm_name() == 'Terra Diver'
                        )
                        win.set_input_focus(X.RevertToParent, X.CurrentTime)
                        x.sync()

                        def click(px, py):
                            point = x.screen().root.translate_coords(win, px, py)
                            xtest.fake_input(x, X.MotionNotify, x=point.x, y=point.y)
                            xtest.fake_input(x, X.ButtonPress, 1)
                            xtest.fake_input(x, X.ButtonRelease, 1)
                            x.sync()
                            time.sleep(0.08)

                        def received(action, send):
                            before = record.stat().st_size if record.exists() else 0
                            send()
                            wait_for(
                                lambda: (
                                    record.exists()
                                    and re.search(r'\d+:' + action + ',', record.read_text()[before:])
                                ),
                                game,
                                3,
                            )

                        pad('+')
                        pad('+', slot=1)
                        wait_for(lambda: 'player 2' in log.read_text(), game, 5)
                        if launch == 0:
                            received('L', lambda: key('q', X.KeyPress))
                            key('q', X.KeyRelease)
                            received(r'2\.R', lambda: pad('b', 10, slot=1))
                            pad('u', 10, slot=1)
                            key('Escape')
                            # Top-right Back button in the 960 x 720 test window.
                            click(768, 112)
                            received('A', lambda: key('z', X.KeyPress))
                            key('z', X.KeyRelease)
                            # The bindings editor is the last pause row. Down wraps directly to Resume.
                            key('Escape')
                            key('Right')
                            key('Down')
                            key('Return')
                            received('A', lambda: key('z', X.KeyPress))
                            key('z', X.KeyRelease)
                            menu()
                            if screenshot:
                                from PIL import Image

                                bounds = win.get_geometry()
                                pixels = win.get_image(
                                    0, 0, bounds.width, bounds.height, X.ZPixmap, 0xFFFFFFFF
                                ).data
                                Image.frombytes(
                                    'RGB', (bounds.width, bounds.height), pixels, 'raw', 'BGRX'
                                ).save(screenshot)
                            for _ in range(3):
                                key('Down')
                            key('Return')
                            key('h')
                            assert ini()['keyboard']['l'] == 'H'
                            resume()
                            received('L', lambda: key('h', X.KeyPress))
                            key('h', X.KeyRelease)
                            menu()
                            original = settings.read_bytes()
                            key('Return')
                            key('F12')
                            key('Escape')
                            assert settings.read_bytes() == original
                            key('Return')
                            key('x')
                            key('Escape')
                            assert settings.read_bytes() == original
                            key('Return')
                            key('x')
                            key('Return')
                            assert ini()['keyboard']['a'] == 'X, V' and ini()['keyboard']['b'] == 'Z'
                            key('Right')
                            key('Return')
                            press(8, slot=1)  # Another connected controller must not take the binding.
                            assert not any(s.startswith('gamepad ') for s in ini())
                            pad('t', 1)
                            pad('t', 0)
                            key('Return')  # Confirm the swap with Saturn Z.
                            profiles = [s for s in ini() if s.startswith('gamepad ')]
                            assert len(profiles) == 1 and ini()[profiles[0]]['a'] == 'righttrigger'
                            key('Return')
                            pad('-')
                            pad('+')
                            assert ini()[profiles[0]]['a'] == 'righttrigger'
                            resume()
                            for binding in ('x', 'v'):
                                received('A', lambda binding=binding: key(binding, X.KeyPress))
                                key(binding, X.KeyRelease)
                            received('A', lambda: pad('t', 1))
                            pad('t', 0)
                        elif launch == 1:
                            received('L', lambda: key('h', X.KeyPress))
                            key('h', X.KeyRelease)
                            received('A', lambda: pad('t', 1))
                            pad('t', 0)
                            received('B', lambda: key('z', X.KeyPress))
                            key('z', X.KeyRelease)
                            # Open and navigate the editor entirely on the controller.
                            press(4)
                            pad('h', 120)
                            pad('h', 0)
                            press(0)
                            pad('v', 120)
                            pad('v', 110)  # A held tilt must advance just one row, to Bomb.
                            pad('v', 0)
                            press(0)
                            press(8)  # Capture a right-stick click.
                            profiles = [s for s in ini() if s.startswith('gamepad ')]
                            assert ini()[profiles[0]]['b'] in ('rightstick', 'right_stick')
                            # The GUI reset must override the custom global model even after reload.
                            for _ in range(12):
                                press(12)
                            press(0)
                            press(4)
                            assert ini()[profiles[0]]['b'] in ('rightstick', 'right_stick')
                            press(0)
                            press(14)
                            press(0)
                            assert ini()[profiles[0]]['b'] in ('a', 'south')
                            assert ini()['gamepad']['b'] == 'y' and ini()['keyboard']['a'] == 'X, V'
                            press(4)
                            press(4)
                            received('B', lambda: pad('b', 0))
                            pad('u', 0)
                        else:
                            received('B', lambda: pad('b', 0))
                            pad('u', 0)
                            menu()
                            width, height = win.get_geometry().width, win.get_geometry().height
                            px, py = (width - 680) // 2 + 320, (height - 606) // 2 + 91 + 32 * 6 + 15
                            click(px, py)
                            key('comma')
                            assert ini()['keyboard']['down'] == 'Comma'
                            resume()
                            received('DOWN', lambda: key('comma', X.KeyPress))
                            key('comma', X.KeyRelease)
                            menu()
                            key('Right')
                            key('Up')
                            key('Right')
                            key('Down')
                            key('Return')
                            press(8, slot=1)
                            assert len([s for s in ini() if s.startswith('gamepad ')]) == 2
                            resume()
                            received(r'2\.A', lambda: pad('b', 8, 1))
                            pad('u', 8, 1)
                            pad('-')
                            pad('-', slot=1)
                            menu()
                            previous = settings.read_bytes()
                            blocked_write = work / 'settings.ini.new'
                            blocked_write.mkdir()
                            key('Return')
                            key('g')
                            blocked_write.rmdir()
                            assert settings.read_bytes() == previous
                            resume()
                            received('A', lambda: key('x', X.KeyPress))
                            key('x', X.KeyRelease)
                            menu()
                            key('Up')
                            key('Return')
                            key('Right')
                            key('Return')
                            assert ini()['keyboard']['a'] == 'Z' and ini()['keyboard']['down'] == 'Down'
                            assert ini()['keyboard']['l'] == 'Q'
                            assert len([s for s in ini() if s.startswith('gamepad ')]) == 2
                    finally:
                        game.terminate()
                        game.wait(timeout=5)
    x.close()


if __name__ == '__main__':
    cli = argparse.ArgumentParser(description=__doc__)
    cli.add_argument('binary', type=Path)
    cli.add_argument('cue', type=Path)
    cli.add_argument('--screenshot', type=Path)
    args = cli.parse_args()
    check(args.binary, args.cue, args.screenshot)
    print('Passed editing, swaps, cancellation, gamepad reconnect, reset, persistence and live game input.')
