"""Check real Sound menu changes and SDL priming with isolated macOS dummy devices."""
import argparse
import configparser
import os
from pathlib import Path
import re
import shlex
import subprocess
import tempfile
import time

from pad_fixture import build_pad

ESC, ENTER, RIGHT, DOWN = 41, 40, 79, 81


def check(binary, media, arcade, work, stall):
    fifo, settings, log = work / 'keys', work / 'settings.ini', work / 'game.log'
    os.mkfifo(fifo)
    settings.write_text('[display]\nvsync = off\n[audio]\nmenu_music = false\nvolume = 85\n')
    flags = shlex.split(subprocess.check_output(['pkg-config', '--cflags', 'sdl3'], text=True))
    probe = work / 'sound.dylib'
    subprocess.run(['cc', '-dynamiclib', '-undefined', 'dynamic_lookup', *flags,
                    Path(__file__).with_name('sound_buffer_probe.c'), '-o', probe], check=True)
    env = {**os.environ, 'SDL_VIDEO_DRIVER': 'dummy', 'SDL_AUDIO_DRIVER': 'dummy',
           'SDL_RENDER_DRIVER': 'software', 'TERRA_QA_CONTROLLERS': str(fifo),
           'DYLD_INSERT_LIBRARIES': f'{build_pad(work)}:{probe}',
           'HOME': str(work), 'CFFIXED_USER_HOME': str(work)}
    if stall:
        env['TERRA_QA_STALL_AUDIO'] = '1'
    media_args = ['--unified-arcade', '--cartridge', media] if arcade else ['--cue', media, '--fast-drive']
    args = [binary, *media_args, '--settings', settings, '--save', work / 'backup',
            '--out', work, '--resume', '1950', '--input', '1:']
    with fifo.open('r+b', buffering=0) as pad, log.open('wb') as out, subprocess.Popen(
            args, env=env, cwd=work, stdout=out, stderr=out) as game:
        def wait_for(predicate):
            deadline = time.monotonic() + 60
            while game.poll() is None and time.monotonic() < deadline:
                if predicate(log.read_text(errors='replace')):
                    return
                time.sleep(.04)
            raise AssertionError(log.read_text(errors='replace')[-1800:])

        def press(*keys):
            for key in keys:
                pad.write(bytes([ord('k'), 0, key]))
                time.sleep(.10)

        def measurements(text):
            return re.findall(r'QA audio frames: (\d+) -> (\d+)', text)

        def primed(index, expected):
            wait_for(lambda text: len(measurements(text)) > index)
            before, after = map(int, measurements(log.read_text(errors='replace'))[index])
            # The final submission can cross the threshold by up to one field.
            assert expected <= before < expected + 750, (expected, before)
            print(f'{binary.name}: target {expected} frames, queued {before}, remaining {after}')
            if stall and expected == 4410:
                assert after > 0, 'High ran dry during the simulated 65 ms stall'

        try:
            wait_for(lambda text: 'resumed at VBlank' in text)
            primed(0, 2205)
            for index, (value, frames) in enumerate([('high', 4410), ('normal', 2205)], 1):
                press(ESC, *([DOWN] * 2), ENTER, DOWN, DOWN, ENTER, DOWN, DOWN, DOWN)
                if index == 1:
                    backup = settings.rename(work / 'original.ini')
                    settings.mkdir()
                    press(RIGHT)
                    wait_for(lambda text: 'settings: cannot write' in text)
                    settings.rmdir()
                    backup.rename(settings)
                press(ENTER if index == 2 else RIGHT)
                config = configparser.ConfigParser()
                config.read(settings)
                assert config.get('audio', 'buffering') == value, config.items('audio')
                assert config.getint('audio', 'volume') == 85
                press(ESC, ESC, ESC)
                primed(index, frames)
            assert log.read_text(errors='replace').count('resumed at VBlank') == 1
        finally:
            if game.poll() is None:
                game.terminate()
                game.wait(timeout=10)


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('binary', type=Path)
    parser.add_argument('media', type=Path)
    parser.add_argument('--arcade', action='store_true')
    parser.add_argument('--stall', action='store_true', help='Simulate a 65 ms stall immediately after priming')
    args = parser.parse_args()
    with tempfile.TemporaryDirectory(prefix='terra-sound-') as temp:
        check(args.binary.resolve(), args.media.resolve(), args.arcade, Path(temp), args.stall)
