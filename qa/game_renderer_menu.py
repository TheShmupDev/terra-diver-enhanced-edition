"""Test the Windows renderer save/restart workflow with the actual pause menu.

On POSIX use an isolated build exposing the Windows renderer row. Its driver
application can be logged instead of applied when the SDL dummy driver is used.
The real session restart still occurs: the game replaces itself and reads the
saved launcher preference on its next start.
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
PAD_BACK, PAD_SOUTH, PAD_DOWN = 4, 0, 12


def check(binary, media, arcade):
    with tempfile.TemporaryDirectory() as temp:
        profile = Path(temp)
        fifo = profile / 'keys'
        os.mkfifo(fifo)
        settings = profile / 'settings.ini'
        settings.write_text('[display]\nvsync = off\n')
        launcher = profile / 'launcher.ini'
        launcher.write_text('[display]\noutput_resolution = native\n[other]\nkeep = yes\n')
        shim = 'DYLD_INSERT_LIBRARIES' if sys.platform == 'darwin' else 'LD_PRELOAD'
        env = {**os.environ, 'SDL_VIDEO_DRIVER': 'dummy', 'SDL_AUDIO_DRIVER': 'dummy',
               'TERRA_QA_CONTROLLERS': str(fifo), shim: str(build_pad(profile))}
        env.pop('SDL_RENDER_DRIVER', None)
        media_args = ['--unified-arcade', '--cartridge', media] if arcade else ['--cue', media, '--fast-drive']

        def values():
            config = configparser.ConfigParser()
            config.read(launcher)
            assert config.get('display', 'output_resolution') == 'native'
            assert config.get('other', 'keep') == 'yes'
            return config.get('display', 'renderer', fallback='auto')

        for selected, next_choice in [('auto', 'direct3d11'), ('direct3d11', 'opengl'), ('opengl', 'auto')]:
            restart = next_choice == 'auto'
            run_env = env if restart else {**env, 'SDL_RENDER_DRIVER': 'software'}
            log = profile / f'{next_choice}.log'
            setting_arg = 'settings.ini' if selected == 'auto' else settings
            args = [binary, *media_args, '--settings', setting_arg, '--save', profile / 'backup',
                    '--out', profile, '--resume', '1950', '--input', '1:']
            before = launcher.read_bytes()
            with fifo.open('r+b', buffering=0) as pad, log.open('wb') as output, subprocess.Popen(
                    args, cwd=profile, env=run_env, stdout=output, stderr=output) as game:
                def press(*keys):
                    for key in keys:
                        pad.write(bytes([ord('k'), 0, key]))
                        time.sleep(.09)

                def tap(button):
                    for op in ('b', 'u'):
                        pad.write(bytes([ord(op), 0, button]))
                        time.sleep(.12)

                def logged():
                    return log.read_text(errors='replace')

                def wait_for(check_log):
                    deadline = time.monotonic() + 60
                    while not check_log(logged()):
                        if game.poll() is not None or time.monotonic() > deadline:
                            raise RuntimeError(logged()[-2500:])
                        time.sleep(.05)

                try:
                    wait_for(lambda lines: 'resumed at VBlank' in lines)
                    if restart:
                        wait_for(lambda lines: 'QA: would request renderer opengl' in lines)
                    pad.write(b'+\0\0')
                    wait_for(lambda lines: 'QA Flight Pad' in lines)
                    assert values() == selected
                    # Pause > Graphics > Renderer; window size appears before picture size.
                    press(ESC, *([DOWN] * 6), ENTER, *([DOWN] * 6), RIGHT)
                    assert launcher.read_bytes() == before
                    tap(PAD_BACK)
                    assert launcher.read_bytes() == before
                    press(RIGHT)
                    assert launcher.read_bytes() == before
                    if restart:
                        tap(PAD_DOWN)  # Save & restart, deliberately not the default.
                        tap(PAD_SOUTH)
                        wait_for(lambda lines: lines.count('SDL: drawing with software') == 2)
                        assert logged().count('QA: would request renderer opengl') == 1
                    else:
                        press(ENTER)  # Default Save for next launch.
                        press(ESC, ESC)
                        assert logged().count('SDL: drawing with software') == 1
                    assert game.poll() is None
                    assert values() == next_choice
                    assert 'renderer' not in settings.read_text()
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
    print('Renderer prompt: cancel, save later, explicit cold restart and profile re-read passed.')
