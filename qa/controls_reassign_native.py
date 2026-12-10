"""Drive the actual pause Controls editor with dummy SDL and two virtual gamepads."""
import argparse
import configparser
import os
from pathlib import Path
import subprocess
import sys
import tempfile
import time

from pad_fixture import build_pad

ESC, ENTER, DOWN, UP, RIGHT, LEFT, V, X = 41, 40, 81, 82, 79, 80, 25, 27
SOUTH, EAST, BACK = 0, 1, 4


def check(binary, media, arcade):
    with tempfile.TemporaryDirectory() as temp:
        work = Path(temp)
        fifo = work / 'keys'
        os.mkfifo(fifo)
        settings = work / 'settings.ini'
        settings.write_text('[display]\nvsync = off\n[keyboard]\na = Z, V\nb = X\nc = X, C\n'
                            '[gamepad]\na = x\nb = a\nc = b\n')
        base = {**os.environ, 'SDL_VIDEO_DRIVER': 'dummy', 'SDL_AUDIO_DRIVER': 'dummy',
                'SDL_RENDER_DRIVER': 'software', 'TERRA_QA_CONTROLLERS': str(fifo),
                'CFFIXED_USER_HOME': str(work), 'HOME': str(work),
                'DYLD_INSERT_LIBRARIES' if sys.platform == 'darwin' else 'LD_PRELOAD': str(build_pad(work))}
        log = work / 'game.log'
        media_arg = ['--unified-arcade', '--cartridge', media] if arcade else ['--cue', media, '--fast-drive']
        args = [binary, *media_arg, '--settings', settings, '--save', work / 'backup', '--out', work,
                '--resume', '1950', '--input', '1:']
        with fifo.open('r+b', buffering=0) as pad, log.open('wb') as output, subprocess.Popen(
                args, cwd=work, env=base, stdout=output, stderr=output) as game:
            def wait_for(marker):
                stop = time.monotonic() + 60
                while marker not in log.read_text(errors='replace'):
                    if game.poll() is not None or time.monotonic() > stop:
                        raise RuntimeError(log.read_text(errors='replace')[-1800:])
                    time.sleep(.05)

            def keys(*codes):
                for code in codes:
                    pad.write(bytes([ord('k'), 0, code]))
                    time.sleep(.10)

            def button(code, slot=0):
                for op in ('b','u'):
                    pad.write(bytes([ord(op),slot,code]))
                    time.sleep(.12)

            def read():
                ans = configparser.ConfigParser()
                ans.read(settings)
                return ans

            try:
                wait_for('resumed at VBlank')
                pad.write(b'+\0\0+\x01\0')
                wait_for('player 2')
                before = settings.read_bytes()
                keys(ESC, DOWN, DOWN, DOWN, DOWN, ENTER)  # Pause > Controls.
                keys(DOWN, DOWN, ENTER, V)  # Shot, existing alternate: no reorder/write.
                assert settings.read_bytes()==before
                keys(ENTER, ESC)  # Cancels capture, stays in Controls.
                assert settings.read_bytes()==before
                blocker = work / 'settings.ini.new'
                blocker.mkdir()
                keys(ENTER, X)
                assert settings.read_bytes()==before
                blocker.rmdir()
                keys(X)  # Failed save didn't leave capture; retry once.
                kb = read()['keyboard']
                assert (kb['a'],kb['b'],kb['c']) == ('X, V','','C'), dict(kb)
                before = settings.read_bytes()
                keys(RIGHT, ENTER)
                button(BACK)  # Back / Select cancels capture without writing.
                button(EAST)  # B when browsing goes one layer up, not into the live game.
                assert settings.read_bytes()==before
                keys(ENTER, DOWN, DOWN, RIGHT, ENTER)
                button(SOUTH, 1)  # Wrong physical device is ignored.
                assert settings.read_bytes()==before
                button(EAST)  # Physical B is still bindable during capture.
                profile, = [name for name in read() if name.startswith('gamepad ')]
                cfg = read()
                assert (cfg[profile]['a'],cfg[profile]['c'],cfg['gamepad']['c']) == ('b','','b'), dict(cfg[profile])
                keys(UP, UP, UP, ENTER)  # Visible Back action -> Pause.
                keys(ENTER, DOWN, DOWN, RIGHT, ENTER)
                before = settings.read_bytes()
                button(EAST)  # Same-action assignment is another no-op.
                assert settings.read_bytes()==before
                keys(ESC)  # Controls -> Pause.
                keys(ENTER, ENTER, ESC)  # Re-enter, open Quick Setup, cancel.
                assert settings.read_bytes()==before
                assert game.poll() is None
            finally:
                game.terminate()
                game.wait(timeout=10)


if __name__ == '__main__':
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('binary',type=Path)
    parser.add_argument('media',type=Path)
    parser.add_argument('--arcade',action='store_true')
    args=parser.parse_args()
    check(args.binary.resolve(),args.media.resolve(),args.arcade)
    print('PASS immediate controls reassignment, no-op/cancel/save rollback, device isolation and one-level Back.')
