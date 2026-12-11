"""Check rank modes, placement and restoration on a paused field using SDL's dummy driver."""
import argparse
import os
from pathlib import Path
import subprocess
import sys
import tempfile
import time

from PIL import Image, ImageChops
from pad_fixture import build_pad

ESC, ENTER, F12, RIGHT, LEFT, DOWN, UP = 41, 40, 69, 79, 80, 81, 82
LOCATIONS = ('bottom-left', 'bottom-right', 'top-center')


def check(binary, media, work, fixture, arcade=False, enhanced=False):
    settings = work / 'settings.ini'
    settings.write_text('[display]\nvsync = off\n')
    if arcade:
        args = ['--cartridge', media.resolve(), '--cheat', 'STV:060BDA28=03', '--input',
                '1950:X,1960:,2050:START,2060:,2300:A,2310:,2700:A,2800:,3000:RIGHT+A,3060:A,3250:LEFT+A,3290:']
        if enhanced:
            args.append('--enhanced')
    else:
        replay = Path(__file__).with_name('stage1.input').resolve()
        args = ['--cue', media.resolve(), '--fast-drive', '--cheat', 'SOQ:060C55AC=03', '--input', '@' + str(replay)]
    args = [binary.resolve(), *args, '--settings', settings, '--save', work / 'backup', '--scale', '3',
            '--clock', '1997-01-28T12:00:00', '--resume', '6800', '--out', work]
    fifo = fixture / 'rank-keys'
    os.mkfifo(fifo)
    env = {**os.environ, 'SDL_VIDEO_DRIVER': 'dummy', 'SDL_AUDIO_DRIVER': 'dummy',
           'SDL_RENDER_DRIVER': 'software', 'TERRA_QA_CONTROLLERS': str(fifo),
           'DYLD_INSERT_LIBRARIES' if sys.platform == 'darwin' else 'LD_PRELOAD': str(build_pad(fixture))}

    def key(*keys):
        for scancode in keys:
            pad.write(bytes([ord('k'), 0, scancode]))
            time.sleep(.09)

    def capture(label):
        key(F12)
        shot = next(work.glob('shot-*.png'))
        path = work / (label + '.png')
        shot.replace(path)
        with Image.open(path) as image:
            return image.convert('RGB')

    def check_region(baseline, image, bounds):
        delta = ImageChops.difference(baseline, image).getbbox()
        x0, y0, x1, y1 = bounds
        assert delta and x0 <= delta[0] < delta[2] <= x1 and y0 <= delta[1] < delta[3] <= y1, (delta, bounds)

    with fifo.open('r+b', buffering=0) as pad:
        for launch in range(2):
            log = work / 'game.log'
            with log.open('wb') as stream, subprocess.Popen(args, cwd=work, stdout=stream, stderr=stream, env=env) as game:
                try:
                    end = time.monotonic() + 90
                    while 'resumed at VBlank' not in log.read_text(errors='replace'):
                        if game.poll() is not None or time.monotonic() > end:
                            raise RuntimeError(log.read_text(errors='replace')[-1600:])
                        time.sleep(0.04)
                    key(ESC, *([DOWN] * 2), ENTER, DOWN, DOWN, DOWN, ENTER)  # Options > HUD.
                    if launch:
                        combined = capture('relaunch-top')
                        key(DOWN, DOWN, RIGHT)  # Top center wraps to bottom left.
                        left = capture('relaunch-left')
                        key(UP, UP, RIGHT)  # Both wraps to Off.
                        original = capture('relaunch-off')
                        check_region(original, combined, (124, 0, 228, 8))
                        delta = ImageChops.difference(left, original)
                        graph = delta.crop((89, 208, 128, 216)).getbbox()
                        assert graph and graph[2] - graph[0] >= 35, graph
                        continue
                    fresh = capture('fresh-default-both')
                    key(RIGHT)  # New profile starts on Both; it wraps to Off.
                    assert 'rank_hud = off' in settings.read_text()
                    baseline = capture('off')
                    check_region(baseline, fresh, (24, 208, 128, 216))
                    graph = ImageChops.difference(fresh, baseline).crop((89, 208, 128, 216)).getbbox()
                    assert graph, 'Fresh profile did not show a rank graph at the bottom left'
                    images = {}
                    for mode in ('number', 'graph', 'both'):
                        key(RIGHT, DOWN, DOWN)
                        assert 'rank_hud = ' + mode in settings.read_text()
                        for location, bounds in zip(LOCATIONS, ((24, 208, 128, 216), (224, 208, 328, 216),
                                                               (124, 0, 228, 8)), strict=True):
                            image = capture(f'{mode}-{location}')
                            images[mode, location] = image
                            check_region(baseline, image, bounds)
                            key(RIGHT)
                        # Every visible rank pixel must move with the HUD, including the graph's newest dot.
                        left = images[mode, 'bottom-left']
                        mask = ImageChops.difference(left, baseline)
                        end_x = mask.getbbox()[2]
                        width = 8 * ((end_x - 24 + 7) // 8) if mode == 'number' else 39 if mode == 'graph' else 104
                        for location, x0, y0 in [('bottom-right', 328 - width, 208),
                                                 ('top-center', (352 - width) // 2, 0)]:
                            moved = images[mode, location]
                            for x in range(width):
                                for y in range(8):
                                    if mask.getpixel((24 + x, 208 + y)) != (0, 0, 0):
                                        assert left.getpixel((24 + x, 208 + y)) == moved.getpixel((x0 + x, y0 + y))
                        key(UP, UP)
                    # Remove and restore the original heading without advancing the game.
                    key(DOWN, DOWN, LEFT)
                    assert 'rank_hud_location = top-center' in settings.read_text()
                    assert capture('back-at-top') == images['both', 'top-center']
                    key(UP, UP, RIGHT)
                    assert capture('restored') == baseline
                    assert 'rank_hud = off' in settings.read_text()
                    # A newly enabled graph has only its newest sample. With the heading gone,
                    # its old letters changed across the entire HI-SCORE tile row.
                    graph_top = ImageChops.difference(images['graph', 'top-center'], baseline)
                    changed = graph_top.crop((144, 0, 208, 8)).convert('L')
                    assert changed.width * changed.height - changed.histogram()[0] > 150
                    assert images['both', 'bottom-left'].crop((24, 208, 88, 216)) == (
                        images['number', 'bottom-left'].crop((24, 208, 88, 216)))
                    key(LEFT)  # Persist Both at top center.
                finally:
                    game.terminate()
                    game.wait(timeout=8)


if __name__ == '__main__':
    cli = argparse.ArgumentParser(description=__doc__)
    cli.add_argument('binary', type=Path)
    cli.add_argument('media', type=Path)
    cli.add_argument('--arcade', action='store_true')
    cli.add_argument('--enhanced', action='store_true')
    cli.add_argument('--out', type=Path)
    args = cli.parse_args()
    with tempfile.TemporaryDirectory() as temp:
        work = args.out.resolve() if args.out else Path(temp)
        work.mkdir(parents=True, exist_ok=True)
        check(args.binary, args.media, work, Path(temp), args.arcade or args.enhanced, args.enhanced)
    print('Rank HUD modes, locations, restored pixels, graph history and saved choices passed.')
