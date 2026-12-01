"""Check each rank HUD mode on a paused gameplay frame using a private Xvfb display."""
import argparse
import os
from pathlib import Path
import subprocess
import tempfile
import time

from PIL import Image, ImageChops
from Xlib import X, XK, display
from Xlib.ext import xtest


def check(binary, cue, work):
    screen = display.Display()
    settings = work / 'settings.ini'
    settings.write_text('[display]\nvsync = off\n')
    replay = Path(__file__).with_name('stage1.input').resolve()
    args = [str(binary.resolve()), '--cue', str(cue.resolve()), '--settings', str(settings), '--save', '-',
            '--scale', '3', '--fast-drive', '--clock', '1997-01-28T12:00:00', '--input', '@' + str(replay),
            '--resume', '6800', '--cheat', 'SOQ:060C55AC=03', '--out', str(work)]

    def key(name):
        code = screen.keysym_to_keycode(XK.string_to_keysym(name))
        for event in (X.KeyPress, X.KeyRelease):
            xtest.fake_input(screen, event, code)
            screen.sync()
        time.sleep(0.07)

    def capture(label):
        key('F12')
        shot = next(work.glob('shot-*.png'))
        shot.rename(work / (label + '.png'))
        return Image.open(work / (label + '.png')).convert('RGB')

    try:
        for launch in range(2):
            log = work / 'game.log'
            with log.open('wb') as stream, subprocess.Popen(args, stdout=stream, stderr=stream, env={
                    **os.environ, 'SDL_RENDER_DRIVER': 'software', 'SDL_AUDIODRIVER': 'dummy'}) as game:
                try:
                    end = time.monotonic() + 90
                    while 'resumed at VBlank' not in log.read_text(errors='replace'):
                        if game.poll() is not None or time.monotonic() > end:
                            raise RuntimeError(log.read_text(errors='replace')[-1600:])
                        time.sleep(0.04)
                    window = next(w for w in screen.screen().root.query_tree().children
                                  if w.get_wm_name() == 'Terra Diver')
                    window.set_input_focus(X.RevertToParent, X.CurrentTime)
                    screen.sync()
                    key('Escape')
                    for _ in range(4):  # Slot, Save, Load, Picture.
                        key('Down')
                    key('Return')
                    for _ in range(4):  # Window mode, Picture scale, CRT filter, VSync, Rank HUD.
                        key('Down')
                    if launch == 0:
                        images = {'off': capture('off')}
                        for mode in ('number', 'graph', 'both', 'off'):
                            key('Right')
                            assert 'rank_hud = ' + mode in settings.read_text()
                            if mode == 'off':
                                assert not ImageChops.difference(images['off'], capture('restored')).getbbox()
                            else:
                                images[mode] = capture(mode)
                        for mode in ('number', 'graph', 'both'):
                            delta = ImageChops.difference(images['off'], images[mode]).getbbox()
                            assert delta and 24 <= delta[0] < delta[2] <= 128 and 208 <= delta[1] < delta[3] <= 216, (mode, delta)
                        assert images['both'].crop((24, 208, 88, 216)) == images['number'].crop((24, 208, 88, 216))
                        # Left wraps from Off back to Both for the next launch.
                        key('Left')
                    else:
                        combined = capture('gameplay')
                        key('Right')
                        original = capture('gameplay-off')
                        delta = ImageChops.difference(combined, original)
                        graph = delta.crop((89, 208, 128, 216)).getbbox()
                        assert graph and graph[2] - graph[0] >= 35, graph
                        assert 'rank_hud = off' in settings.read_text()
                finally:
                    game.terminate()
                    game.wait(timeout=8)
    finally:
        screen.close()


if __name__ == '__main__':
    cli = argparse.ArgumentParser(description=__doc__)
    cli.add_argument('binary', type=Path)
    cli.add_argument('cue', type=Path)
    cli.add_argument('--out', type=Path)
    args = cli.parse_args()
    if args.out:
        args.out.mkdir(parents=True, exist_ok=True)
        check(args.binary, args.cue, args.out.resolve())
    else:
        with tempfile.TemporaryDirectory() as temp:
            check(args.binary, args.cue, Path(temp))
    print('Rank HUD modes, restored pixels, graph history and saved choice passed.')
