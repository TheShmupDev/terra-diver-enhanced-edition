"""Check cabinet bindings with two virtual SDL gamepads and the game's input recorder."""
import argparse
import os
from pathlib import Path
import re
import subprocess
import sys
import tempfile
import time

from enhanced_bombs import MENU
from pad_fixture import build_pad


def check(binary, cartridge, enhanced, profile, expected, thumb_clicks):
    with tempfile.TemporaryDirectory() as temp:
        work = Path(temp)
        fifo, tape, log = (work / name for name in ('pad', 'inputs', 'game.log'))
        os.mkfifo(fifo)
        cfg = work / 'settings.ini'
        cfg.write_text(profile)
        env = {**os.environ, 'SDL_VIDEO_DRIVER': 'dummy', 'SDL_AUDIO_DRIVER': 'dummy',
               'SDL_RENDER_DRIVER': 'software', 'TERRA_QA_CONTROLLERS': str(fifo),
               'DYLD_INSERT_LIBRARIES' if sys.platform == 'darwin' else 'LD_PRELOAD': str(build_pad(work))}
        args = [binary, '--cartridge', cartridge, '--resume', '3050', '--input', MENU,
                '--settings', cfg, '--record-input', tape, '--save', '-', '--out', work]
        if enhanced:
            args.append('--enhanced')
        with fifo.open('r+b', buffering=0) as pad, log.open('wb') as writer, subprocess.Popen(
                args, env=env, cwd=work, stdout=writer, stderr=writer) as game:
            def wait_log(marker):
                until = time.monotonic() + 60
                while game.poll() is None and time.monotonic() < until:
                    if marker in log.read_text(errors='replace'):
                        return
                    time.sleep(.05)
                raise AssertionError(f'Missing {marker}: {log.read_text()[-1000:]}')

            def tap(slot, button):
                for op in ('b', 'u'):
                    pad.write(bytes([ord(op), slot, button]))
                    time.sleep(.15)

            try:
                wait_log('resumed at VBlank')
                no_thumbs = int(not thumb_clicks)
                pad.write(bytes([ord('+'), 0, no_thumbs, ord('+'), 1, no_thumbs]))
                wait_log('QA Arcade Pad')
                offset = tape.stat().st_size
                tap(0, 4)  # Back pauses; a separate Back resumes, neither emits coin.
                tap(0, 4)
                for button in (3, 9, 10, 7, 6, 2, 0, 1):  # Top, shoulders, L3, Start, combat buttons.
                    tap(0, button)
                for button in (9, 7, 6):
                    tap(1, button)
                actions = re.findall(r'\d+:((?:2\.)?[A-Z+]+),', tape.read_text()[offset:])
                assert actions == expected, (enhanced, profile, tape.read_text()[offset:], expected, log.read_text()[-900:])
            finally:
                game.terminate()
                game.wait(timeout=10)


if __name__ == '__main__':
    cli = argparse.ArgumentParser(description=__doc__)
    cli.add_argument('binary', type=Path)
    cli.add_argument('cartridge', type=Path)
    args = cli.parse_args()
    default = ['X', 'START', 'A', 'B', 'C', '2.X', '2.START']
    custom_l3 = ['X', 'START', 'A', 'B', 'C', '2.X', '2.START']
    custom_coin = ['X', 'B', 'START', 'A', 'C', '2.B', '2.START']
    cases = [('', default, False),
             ('[gamepad]\nx = y\nl = leftshoulder\nr = rightshoulder\n', default, False),
             ('[gamepad]\narcade_coin = leftstick\n', custom_l3, True),
             ('[gamepad]\nb = leftstick\narcade_coin = rightshoulder\n', custom_coin, True)]
    for enhanced in (False, True):
        for profile, expected, thumbs in cases:
            check(args.binary.resolve(), args.cartridge.resolve(), enhanced, profile, expected, thumbs)
    print('ST-V and Enhanced passed LB on pads without clicks, legacy and custom bindings on both ports.')
