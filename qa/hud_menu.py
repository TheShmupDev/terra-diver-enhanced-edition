"""Exercise the HUD page and neighboring settings in the real desktop pause menu."""
import argparse
import configparser
import os
from pathlib import Path
import subprocess
import sys
import tempfile
import time

from pad_fixture import build_pad

ESC, ENTER, RIGHT, LEFT, DOWN, F10 = 41, 40, 79, 80, 81, 67


def check(binary, media, arcade):
    with tempfile.TemporaryDirectory() as temp:
        work = Path(temp)
        fifo = work / 'keys'
        os.mkfifo(fifo)
        settings = work / 'settings.ini'
        # Start from a non-default existing profile rather than writing a new game's defaults.
        settings.write_text('[display]\nvsync = off\nrank_hud = number\nrank_units = percentage\nrank_hud_location = bottom-right\n'
                            '[audio]\nvolume = 85\n')
        log = work / 'game.log'
        env = {**os.environ, 'SDL_VIDEO_DRIVER': 'dummy', 'SDL_AUDIO_DRIVER': 'dummy',
               'SDL_RENDER_DRIVER': 'software', 'TERRA_QA_CONTROLLERS': str(fifo),
               'DYLD_INSERT_LIBRARIES' if sys.platform == 'darwin' else 'LD_PRELOAD': str(build_pad(work))}
        media_args = ['--unified-arcade', '--cartridge', media] if arcade else ['--cue', media, '--fast-drive']
        args = [binary, *media_args, '--settings', settings, '--save', work / 'backup', '--out', work,
                '--resume', '1950', '--input', '1:']
        with fifo.open('r+b', buffering=0) as pad, log.open('wb') as out, subprocess.Popen(
                args, env=env, cwd=work, stdout=out, stderr=out) as game:
            def press(*keys):
                for key in keys:
                    pad.write(bytes([ord('k'), 0, key]))
                    time.sleep(.09)

            def values():
                config = configparser.ConfigParser()
                config.read(settings)
                return config

            def display():
                config = values()
                return tuple(config.get('display', key, fallback='off')
                             for key in ('rank_hud', 'rank_hud_location', 'crt_filter'))

            try:
                deadline = time.monotonic() + 60
                while 'resumed at VBlank' not in log.read_text(errors='replace'):
                    if game.poll() is not None or time.monotonic() > deadline:
                        raise RuntimeError(log.read_text(errors='replace')[-1500:])
                    time.sleep(.05)
                press(ESC, *([DOWN] * 4), ENTER, DOWN, ENTER, DOWN, DOWN, DOWN, RIGHT)
                assert display() == ('number', 'bottom-right', 'lottes-lite'), display()
                press(RIGHT)
                assert display()[2] == 'lottes-fast', display()
                press(RIGHT)
                assert display()[2] == 'pvm', display()
                press(RIGHT)
                assert display()[2] == 'royale', display()
                press(RIGHT)
                assert display()[2] == 'off', display()
                press(RIGHT, RIGHT)
                assert display()[2] == 'lottes-fast', display()
                press(ESC, DOWN, ENTER, LEFT)
                assert values().getint('audio', 'volume') == 84
                press(ESC, DOWN, ENTER, RIGHT)
                assert display() == ('graph', 'bottom-right', 'lottes-fast'), display()
                press(DOWN, LEFT)
                assert values().get('display', 'rank_units') == 'absolute'
                press(DOWN, RIGHT)
                assert display() == ('graph', 'top-center', 'lottes-fast'), display()
                press(DOWN, RIGHT)
                assert values().getboolean('display', 'next_extend')
                press(DOWN, RIGHT)
                assert values().get('display', 'fps_position') == 'bottom-right'
                press(DOWN, RIGHT)
                assert values().getboolean('display', 'hitboxes')
                press(F10)
                assert not values().getboolean('display', 'hitboxes')
                press(F10)
                assert values().getboolean('display', 'hitboxes')
                press(LEFT)
                assert not values().getboolean('display', 'hitboxes')
                press(DOWN, RIGHT)
                assert values().get('display', 'hitboxes_style') == 'thick-outline'
                press(RIGHT)
                assert values().get('display', 'hitboxes_style') == 'filled'
                press(RIGHT)
                assert values().get('display', 'hitboxes_style') == 'wireframe'
                press(ESC, ENTER, LEFT)
                press(DOWN, DOWN, DOWN, LEFT)
                assert not values().getboolean('display', 'next_extend')
                assert display() == ('number', 'top-center', 'lottes-fast'), display()
                assert values().getint('audio', 'volume') == 84
            finally:
                game.terminate()
                game.wait(timeout=10)


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('binary', type=Path)
    parser.add_argument('media', type=Path, help='cartridge.bin for Arcade, or a valid Saturn cue')
    parser.add_argument('--arcade', action='store_true')
    args = parser.parse_args()
    check(args.binary.resolve(), args.media.resolve(), args.arcade)
    print('HUD navigation, rank units, Next Extend, hitbox enable/style/F10, CRT order and sound passed.')
