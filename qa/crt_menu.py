"""Exercise CRT selection on an isolated Xvfb display with the original game."""
import argparse
import os
from pathlib import Path
import subprocess
import tempfile
import time

from Xlib import X, XK, display
from Xlib.ext import xtest

from input_latency import wait_for


def check(binary, cue):
    screen = display.Display()

    def key(name):
        code = screen.keysym_to_keycode(XK.string_to_keysym(name))
        for event in (X.KeyPress, X.KeyRelease):
            xtest.fake_input(screen, event, code)
            screen.sync()
        time.sleep(0.06)

    with tempfile.TemporaryDirectory() as temp:
        work = Path(temp)
        settings = work / 'settings.ini'
        settings.write_text('[display]\nvsync = off\n')  # Existing installations omit crt_filter.
        args = [str(binary.resolve()), '--cue', str(cue.resolve()), '--settings', str(settings),
                '--save', work / 'backup', '--fast-drive', '--input', '@' + str(Path(__file__).with_name('stage1.input').resolve()),
                '--resume', '3260', '--clock', '1997-01-28T12:00:00', '--out', temp, '--scale', '3']
        for launch in range(2):
            log = work / 'test.log'
            with log.open('wb') as stream, subprocess.Popen(args, stdout=stream, stderr=stream,
                    env={**os.environ, 'SDL_RENDER_DRIVER': 'software', 'SDL_AUDIODRIVER': 'dummy'}) as game:
                try:
                    deadline = time.monotonic() + 60
                    while 'resumed at VBlank' not in log.read_text(errors='replace'):
                        if game.poll() is not None or time.monotonic() > deadline:
                            raise RuntimeError(log.read_text(errors='replace')[-1800:])
                        time.sleep(0.05)
                    window = next(w for w in screen.screen().root.query_tree().children
                                  if (w.get_wm_name() or '').startswith('Terra Diver'))
                    window.set_input_focus(X.RevertToParent, X.CurrentTime)
                    screen.sync()
                    key('Escape')
                    for _ in range(2):  # Options follows Controls.
                        key('Down')
                    key('Return')
                    key('Down')  # Graphics
                    key('Return')
                    key('Down')  # Window size or fullscreen resolution
                    key('Down')  # Picture scale
                    key('Down')  # CRT filter

                    def picture():
                        # Sample inside the 4:3 integer picture and outside the menu.
                        # The outermost columns are black in both integer modes.
                        return window.get_image(64, 60, 8, 530, X.ZPixmap, 0xffffffff).data

                    def wait_picture(matches, message='Paused CRT picture did not follow the display size'):
                        deadline = time.monotonic() + 5
                        while True:
                            pixels = picture()
                            if matches(pixels):
                                return pixels
                            if time.monotonic() > deadline:
                                raise AssertionError(message)
                            time.sleep(0.02)

                    before = picture()
                    modes = ('lottes-lite', 'lottes-fast', 'pvm', 'royale', 'off', 'lottes-lite') if launch == 0 else ('lottes-fast', 'pvm')
                    off = before
                    for mode in modes:
                        key('Right')
                        wait_for(lambda: 'crt_filter = ' + mode in settings.read_text().splitlines(), game, 5)
                        after = wait_picture(lambda pixels: pixels != before,
                                             f'{mode} did not redraw the paused game')
                        if mode == 'off':
                            assert after == off, 'Off did not restore the original paused game pixels'
                        before = after
                    # Each launch ends on a different filter. Exercise the cached
                    # paused frame when only the destination rectangle changes.
                    size = window.get_geometry()
                    window.configure(width=1001, height=751)
                    screen.sync()
                    wait_picture(lambda pixels: pixels != before)
                    window.configure(width=size.width, height=size.height)
                    screen.sync()
                    wait_picture(lambda pixels: pixels == before)
                    key('Up')  # Picture scale
                    # The first launch leaves 4:3 Integer selected. The second
                    # must load it, so one step right selects Square Pixels.
                    cycle = ('integer-4x3', 'integer', 'square-fit', 'tv') if launch == 0 else ('integer', 'square-fit', 'tv', 'integer-4x3')
                    previous = before
                    for scale in cycle:
                        key('Right')
                        wait_for(lambda: 'picture_scale = ' + scale in settings.read_text().splitlines(), game, 5)
                        previous = wait_picture(lambda pixels: pixels != previous)
                    wait_picture(lambda pixels: pixels == before)
                    if launch == 0:
                        key('Right')
                        wait_picture(lambda pixels: pixels != before)
                finally:
                    game.terminate()
                    game.wait(timeout=5)
        screen.close()


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('binary', type=Path)
    parser.add_argument('cue', type=Path)
    args = parser.parse_args()
    check(args.binary, args.cue)
    print('Passed filter selection, paused resize, picture scale, bypass restoration and restart persistence.')
