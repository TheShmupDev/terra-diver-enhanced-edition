"""Exercise pending Enhanced options and restart through the real SDL pause menu."""
import argparse
import configparser
import os
from pathlib import Path
import subprocess
import sys
import tempfile
import time

from pad_fixture import build_pad

ESC, ENTER, RIGHT, LEFT, DOWN, UP, R = 41, 40, 79, 80, 81, 82, 21


def check(binary, cartridge):
    with tempfile.TemporaryDirectory() as temp:
        work = Path(temp)
        fifo = work / 'keys'
        os.mkfifo(fifo)
        settings = work / 'settings.ini'
        settings.write_text('[display]\nvsync = off\n[audio]\nvolume = 85\n')
        log = work / 'game.log'
        env = {**os.environ, 'SDL_VIDEO_DRIVER': 'dummy', 'SDL_AUDIO_DRIVER': 'dummy',
               'SDL_RENDER_DRIVER': 'software', 'TERRA_QA_CONTROLLERS': str(fifo),
               'DYLD_INSERT_LIBRARIES' if sys.platform == 'darwin' else 'LD_PRELOAD': str(build_pad(work))}
        args = [binary, '--enhanced', '--cartridge', cartridge, '--settings', settings, '--save', work / 'backup',
                '--out', work, '--resume', '1950', '--input', '1:']
        with fifo.open('r+b', buffering=0) as pad, log.open('wb') as out, subprocess.Popen(
                args, env=env, cwd=work, stdout=out, stderr=out) as game:
            def press(*keys):
                for key in keys:
                    pad.write(bytes([ord('k'), 0, key]))
                    time.sleep(.09)

            def wait_for(message, count=1):
                deadline = time.monotonic() + 60
                while game.poll() is None and time.monotonic() < deadline:
                    if log.read_text(errors='replace').count(message) >= count:
                        return
                    time.sleep(.05)
                raise AssertionError(f'Waiting for {message!r} ({count} occurrences)\n{log.read_text()[-1500:]}')

            def values():
                config = configparser.ConfigParser()
                config.read(settings)
                return tuple(config.getboolean('game', 'enhanced_' + key, fallback=default)
                             for key, default in [('bonus_step', True), ('bonus_cap', True), ('bomb_stock', True),
                                                  ('saturn_music', True), ('saturn_bullets', False)])

            try:
                wait_for('resumed at VBlank')
                press(ESC, *([DOWN] * 2), ENTER, ENTER, DOWN)  # Difficulty, then Language.
                for key, expected in [(RIGHT, 'english'), (ENTER, 'raizing'), (RIGHT, 'japanese'),
                                      (LEFT, 'raizing')]:
                    press(key)
                    config = configparser.ConfigParser()
                    config.read(settings)
                    assert config.get('game', 'language', fallback='japanese') == expected
                    if expected == 'japanese':
                        press(R)  # Undoing the change also removes the restart shortcut.
                press(R)
                wait_for('Cabinet ready on refresh')
                press(ESC, *([DOWN] * 2), ENTER, ENTER, *([DOWN] * 4))  # First bomb fix.
                before = settings.stat().st_mtime_ns
                press(RIGHT)
                assert settings.stat().st_mtime_ns == before, 'Selecting the current value rewrote settings'
                backup = settings.rename(work / 'original.ini')
                settings.mkdir()  # A directory at the destination makes the save fail.
                press(ENTER)
                wait_for('settings: cannot write')
                settings.rmdir()
                backup.rename(settings)
                press(ENTER)  # The failed save must have restored the original switch.
                assert values() == (False, True, True, True, False)
                press(ENTER, DOWN, DOWN, LEFT)  # Restore bonus steps, turn off extra bomb stock.
                assert values() == (True, True, False, True, False)
                press(ESC, DOWN, DOWN, ENTER)  # Sound opens on Master volume.
                press(LEFT)
                config = configparser.ConfigParser()
                config.read(settings)
                assert config.getint('audio', 'volume') == 84
                press(UP, UP, LEFT)  # Soundtrack mix is just above Restart to apply.
                assert values() == (True, True, False, False, False)
                press(ESC, UP, UP, ENTER, *([DOWN] * 6), RIGHT)
                assert values() == (True, True, True, False, False)
                # Use the controller's top face button without leaving the setting.
                for event in [b'+', b'b']:
                    pad.write(event + bytes([0, 3]))
                    time.sleep(.12)
                wait_for('Cabinet ready on refresh', count=2)
                assert values() == (True, True, True, False, False)
                press(ESC, *([DOWN] * 2), ENTER, ENTER, *([DOWN] * 6), LEFT)
                assert values() == (True, True, False, False, False)
                press(ESC, ENTER, UP, ENTER)  # Return to Game settings and apply the change.
                wait_for('Cabinet ready on refresh', count=3)
                assert values() == (True, True, False, False, False)
            finally:
                game.terminate()
                game.wait(timeout=10)
    print('Enhanced menu passed independent saves, undo, and cross-menu restart.')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('binary', type=Path)
    parser.add_argument('cartridge', type=Path)
    args = parser.parse_args()
    check(args.binary.resolve(), args.cartridge.resolve())
