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

            binding_page = 0

            def menu():
                nonlocal binding_page
                binding_page = 0
                key('Escape')
                for _ in range(3):  # Practise, Difficulty, Controls.
                    key('Down')
                key('Return')

            def resume():
                key('Escape')  # Controls -> Pause.
                key('Escape')  # Pause -> live game.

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
                    str(work / 'backup'),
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
                            if (w.get_wm_name() or '').startswith('Terra Diver')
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
                        bounds = win.get_geometry()
                        # Native pause coordinates inside the default 4:3 game picture.
                        per_page = 10
                        width = min(bounds.width, bounds.height * 4 // 3)
                        height = width * 3 // 4

                        def controls_click(x, y):
                            click(round((bounds.width - width) / 2 + x * width / 352),
                                  round((bounds.height - height) / 2 + y * height / 224))

                        def cell(row, pad_column=False):
                            nonlocal binding_page
                            while row // per_page != binding_page:
                                forward = row // per_page > binding_page
                                controls_click(122 if forward else 42, 178)
                                binding_page += 1 if forward else -1
                            controls_click(280 if pad_column else 188, 53 + 12 * (row % per_page))

                        def pad_profile():
                            return [name for name in ini() if name.startswith('gamepad ')]

                        if launch == 0:
                            key('F5')
                            wait_for(lambda: 'Saved to slot 1' in log.read_text(), game, 5)
                            key('Escape')
                            key('Down')  # Practise setup.
                            key('Return')
                            key('Up')  # Wrap from Stage to Start.
                            key('Return')
                            wait_for(lambda: 'Practising stage 1' in log.read_text(), game, 15)
                            key('Escape')
                            for _ in range(6):  # Save slot is only visible during practise.
                                key('Down')
                            key('Page_Down')
                            assert ini()['game']['save_slot'] == '11'
                            key('Page_Up')
                            assert ini()['game']['save_slot'] == '1'
                            key('Up')  # Save state sits directly above the selector.
                            key('Return')
                            wait_for(lambda: log.read_text().count('Saved to slot 1') == 2, game, 5)
                            key('Escape')
                            for _ in range(7):  # Load state appears below the occupied slot.
                                key('Down')
                            key('Return')
                            wait_for(lambda: 'Loaded slot 1' in log.read_text(), game, 5)
                            key('Escape')
                            for _ in range(8):  # Return to the regular run saved above.
                                key('Down')
                            key('Return')
                            wait_for(lambda: 'Loaded previous save in slot 1' in log.read_text(), game, 5)
                            menu()
                            if screenshot:
                                from PIL import Image
                                bounds = win.get_geometry()
                                pixels = win.get_image(0, 0, bounds.width, bounds.height, X.ZPixmap, 0xFFFFFFFF).data
                                Image.frombytes('RGB', (bounds.width, bounds.height), pixels, 'raw', 'BGRX').save(screenshot)
                            original = settings.read_bytes()
                            key('x')  # Browsing never binds a key.
                            assert settings.read_bytes() == original
                            key('Return')  # Quick Setup has initial focus.
                            key('u')
                            key('Escape')
                            assert settings.read_bytes() == original
                            key('Return')
                            key('F12')  # Reserved keys never advance.
                            key('u', X.KeyPress)
                            time.sleep(.7)
                            key('u', X.KeyRelease)
                            key('u')  # A duplicate is rejected too.
                            for name in ('n', 'Left', 'Right', 'x', 'z', 'h', 'j'):
                                key(name)
                            assert settings.read_bytes() == original
                            blocked_write = work / 'settings.ini.new'
                            blocked_write.mkdir()
                            key('Return')
                            assert settings.read_bytes() == original
                            blocked_write.rmdir()
                            key('Return')  # Retry Start without repeating the first eight bindings.
                            kb = ini()['keyboard']
                            assert [kb[k] for k in ('up', 'down', 'a', 'b', 'c', 'l')] == ['U', 'N', 'X, V', 'Z', 'H', 'J']
                            finished = settings.read_bytes()
                            key('p')
                            assert settings.read_bytes() == finished
                            key('Return')
                            press(8, slot=1)  # Only the selected pad can participate.
                            for button in (8, 12, 13, 14, 2, 0, 1, 9):
                                press(button)
                            assert not pad_profile()
                            pad('t', 1)
                            pad('t', 0)
                            profile, = pad_profile()
                            assert ini()[profile]['start'] == 'righttrigger'
                            assert ini()[profile]['up'] in ('rightstick', 'right_stick')
                            resume()
                            received('L', lambda: key('j', X.KeyPress))
                            key('j', X.KeyRelease)
                            for name in ('x', 'v'):
                                received('A', lambda: key(name, X.KeyPress))
                                key(name, X.KeyRelease)
                        elif launch == 1:
                            received('B', lambda: key('z', X.KeyPress))
                            key('z', X.KeyRelease)
                            received('START', lambda: pad('t', 1))
                            pad('t', 0)
                            # Change one binding using only the pad. Move down becomes unassigned.
                            press(4)
                            for _ in range(3):
                                pad('v', 120)
                                pad('v', 0)
                            press(0)
                            for _ in range(3):  # Device selector, Shot, Bomb.
                                press(12)
                            press(0)
                            press(12)
                            profile, = pad_profile()
                            assert ini()[profile]['b'] in ('dpdown', 'dpad_down')
                            assert ini()[profile]['down'] == ''
                            press(4)
                            press(4)
                            received('B', lambda: pad('b', 12))
                            pad('u', 12)
                            menu()
                            cell(6)
                            key('comma')
                            assert ini()['keyboard']['down'] == 'Comma'
                            # Switch controllers from the heading, then select any row directly.
                            controls_click(280, 38)
                            cell(0, True)
                            press(8, slot=1)
                            assert len(pad_profile()) == 2
                            pad('-', slot=1)
                            pad('+', slot=1)
                            controls_click(295, 19)  # Controls -> Pause only.
                            key('Escape')  # Pause -> live game.
                            received('DOWN', lambda: key('comma', X.KeyPress))
                            key('comma', X.KeyRelease)
                            menu()
                            cell(13)
                            key('i')
                            cell(14)
                            key('o')
                            cell(13, True)
                            press(7)  # Left stick click.
                            cell(14, True)
                            press(8)  # Moves that input away from Move up.
                            assert ini()['keyboard']['save_state'] == 'I'
                            assert ini()['keyboard']['load_state'] == 'O'
                            resume()
                            key('F6')
                            key('F6')
                            assert ini()['game']['save_slot'] == '99'
                            key('i')
                            wait_for(lambda: 'Saved to slot 99' in log.read_text(), game, 5)
                            press(8)
                            wait_for(lambda: 'Loaded slot 99' in log.read_text(), game, 5)
                            key('F2')
                            key('Left')  # Wrap from stage 1 to stage 6.
                            for _ in range(8):  # Stage, section, ship, four loadout values and the clear action.
                                key('Down')
                            key('Return')
                            wait_for(lambda: 'Practising stage 6' in log.read_text(), game, 15)
                            key('F3')
                            wait_for(lambda: 'Practise section restarted' in log.read_text(), game, 5)
                        else:
                            press(7)
                            wait_for(lambda: 'Saved to slot 99' in log.read_text(), game, 5)
                            key('o')
                            wait_for(lambda: 'Loaded slot 99' in log.read_text(), game, 5)
                            key('F2')
                            key('Up')
                            key('Return')
                            wait_for(lambda: 'Practising stage 1' in log.read_text(), game, 15)
                            key('Escape')
                            for _ in range(8):
                                key('Down')
                            key('Return')
                            wait_for(lambda: 'Loaded previous save in slot 99' in log.read_text(), game, 5)
                            menu()
                            previous = settings.read_bytes()
                            blocked_write = work / 'settings.ini.new'
                            blocked_write.mkdir()
                            cell(0)
                            key('g')
                            assert settings.read_bytes() == previous
                            blocked_write.rmdir()
                            key('g')  # A failed save leaves the same row ready to retry.
                            assert ini()['keyboard']['a'] == 'G, V'
                            cell(16)
                            key('k')
                            assert ini()['keyboard']['next_slot'] == 'K'
                            cell(17)
                            key('F2')
                            cell(18)
                            key('F3')  # Keep the retry shortcut on the last row.
                            finished = settings.read_bytes()
                            key('p')  # Finishing the last row must not restart assignment.
                            assert settings.read_bytes() == finished
                            # Reset remains a separate bulk action.
                            controls_click(188, 178)
                            controls_click(123, 138)
                            assert settings.read_bytes() == finished
                            controls_click(188, 178)
                            controls_click(229, 138)
                            assert ini()['keyboard']['a'] == 'Z' and ini()['keyboard']['down'] == 'Down'
                            assert ini()['keyboard']['l'] == 'Q' and len(pad_profile()) == 2
                            resume()
                            received('A', lambda: key('z', X.KeyPress))
                            key('z', X.KeyRelease)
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
    print('Passed Quick Setup, cancellation, manual edits, swaps, reconnect, reset, persistence and live game input.')
