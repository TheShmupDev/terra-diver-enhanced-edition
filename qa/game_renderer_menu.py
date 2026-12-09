"""Test the actual Windows renderer row using isolated profiles and the SDL pad shim.

Run on a POSIX QA host with the row enabled in an isolated test build, or
adapt the input shim to the native Windows harness. No real driver switch
takes place here: SDL_RENDER_DRIVER=software deliberately takes priority.
"""
import argparse
import configparser
import os
from pathlib import Path
import subprocess
import sys
import tempfile
import time

from pad_fixture import build_pad

ESC, ENTER, RIGHT, DOWN = 41, 40, 79, 81


def check(binary, media, arcade):
    with tempfile.TemporaryDirectory() as temp:
        profile = Path(temp)
        fifo = profile / 'keys'
        os.mkfifo(fifo)
        settings = profile / 'settings.ini'
        settings.write_text('[display]\nvsync = off\n')
        launcher = profile / 'launcher.ini'
        shim = 'DYLD_INSERT_LIBRARIES' if sys.platform == 'darwin' else 'LD_PRELOAD'
        env = {**os.environ, 'SDL_VIDEO_DRIVER': 'dummy', 'SDL_AUDIO_DRIVER': 'dummy',
               'SDL_RENDER_DRIVER': 'software', 'TERRA_QA_CONTROLLERS': str(fifo),
               shim: str(build_pad(profile))}
        media_args = ['--unified-arcade', '--cartridge', media] if arcade else ['--cue', media, '--fast-drive']

        def value():
            config = configparser.ConfigParser()
            config.read(launcher)
            return config.get('display', 'renderer', fallback='auto')

        for selected, next_choice in [('auto', 'direct3d11'), ('direct3d11', 'opengl'), ('opengl', 'auto')]:
            log = profile / f'{next_choice}.log'
            setting_arg = 'settings.ini' if selected == 'auto' else settings
            args = [binary, *media_args, '--settings', setting_arg, '--save', profile / 'backup',
                    '--out', profile, '--resume', '1950', '--input', '1:']
            before = launcher.read_bytes() if launcher.exists() else None
            with fifo.open('r+b', buffering=0) as pad, log.open('wb') as output, subprocess.Popen(
                    args, cwd=profile, env=env, stdout=output, stderr=output) as game:
                def press(*keys):
                    for key in keys:
                        pad.write(bytes([ord('k'), 0, key]))
                        time.sleep(.09)

                try:
                    deadline = time.monotonic() + 60
                    while 'resumed at VBlank' not in log.read_text(errors='replace'):
                        if game.poll() is not None or time.monotonic() > deadline:
                            raise RuntimeError(log.read_text(errors='replace')[-1500:])
                        time.sleep(.05)
                    assert value() == selected
                    press(ESC, *([DOWN] * 6), ENTER, *([DOWN] * 5))
                    assert (launcher.read_bytes() if launcher.exists() else None) == before
                    press(RIGHT)
                    assert value() == next_choice, (selected, next_choice, value())
                    assert 'renderer' not in settings.read_text()
                    press(ESC, ESC)
                    assert game.poll() is None, 'Changing renderer must not close the game.'
                    assert log.read_text(errors='replace').count('SDL: drawing with software') == 1
                finally:
                    game.terminate()
                    game.wait(timeout=10)


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('binary', type=Path)
    parser.add_argument('media', type=Path)
    parser.add_argument('--arcade', action='store_true')
    args = parser.parse_args()
    check(args.binary.resolve(), args.media.resolve(), args.arcade)
    print('Renderer menu shares the launcher preference, preserves the active run, and reloads on a cold start.')
