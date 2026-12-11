"""Verify actual paused native pixels, slot conflicts and migration in both games."""
import argparse
import configparser
import os
from pathlib import Path
import subprocess
import sys
import tempfile
import time

from PIL import Image, ImageChops
from pad_fixture import build_pad

ESC, ENTER, F12, RIGHT, LEFT, DOWN, UP = 41, 40, 69, 79, 80, 81, 82


def check(binary, media, work, arcade):
    settings = work / 'settings.ini'
    ini = '[display]\nvsync = off\nrank_hud = off\nrank_hud_location = bottom-left\nnext_extend = true\n'
    settings.write_text(ini)
    if arcade:
        args = ['--cartridge', media, '--cheat', 'STV:060BDA28=03', '--input',
                '1950:X,1960:,2050:START,2060:,2300:A,2310:,2700:A,2800:,3000:RIGHT+A,3060:A,3250:LEFT+A,3290:']
    else:
        args = ['--cue', media, '--fast-drive', '--cheat', 'SOQ:060C55AC=03',
                '--input', '@' + str(Path(__file__).with_name('stage1.input').resolve())]
    args = [binary, *args, '--settings', settings, '--save', work / 'backup', '--scale', '3',
            '--clock', '1997-01-28T12:00:00', '--resume', '6800', '--out', work]
    fifo = work / 'keys'
    os.mkfifo(fifo)
    env = {**os.environ, 'SDL_VIDEO_DRIVER': 'dummy', 'SDL_AUDIO_DRIVER': 'dummy',
           'SDL_RENDER_DRIVER': 'software', 'TERRA_QA_CONTROLLERS': str(fifo),
           'DYLD_INSERT_LIBRARIES' if sys.platform == 'darwin' else 'LD_PRELOAD': str(build_pad(work)),
           'HOME': str(work), 'CFFIXED_USER_HOME': str(work)}

    def key(*keys):
        for scancode in keys:
            pad.write(bytes([ord('k'), 0, scancode]))
            time.sleep(.09)

    def capture(label):
        key(F12)
        stop = time.monotonic() + 5
        while not list(work.glob('shot-*.png')):
            if time.monotonic() >= stop:
                raise AssertionError(f'Screenshot missing: {label}\n' + log.read_text())
            time.sleep(.04)
        shot = next(work.glob('shot-*.png'))
        path = work / (label + '.png')
        shot.replace(path)
        with Image.open(path) as image:
            return image.convert('RGB')

    def read(key):
        pref = configparser.ConfigParser()
        pref.read(settings)
        return pref['display'].get(key)

    def diff(a, b):
        return ImageChops.difference(a, b).getbbox()

    def only(a, b, rect):
        box = diff(a, b)
        assert box and rect[0] <= box[0] < box[2] <= rect[2] and rect[1] <= box[1] < box[3] <= rect[3], (box, rect)

    log = work / 'game.log'
    with fifo.open('r+b', buffering=0) as pad, log.open('wb') as stream, subprocess.Popen(
            args, cwd=work, stdout=stream, stderr=stream, env=env) as game:
        try:
            stop = time.monotonic() + 90
            while 'resumed at VBlank' not in log.read_text(errors='replace'):
                if game.poll() is not None or time.monotonic() > stop:
                    raise AssertionError(log.read_text(errors='replace')[-2000:])
                time.sleep(.04)
            key(ESC, *([DOWN] * 2), ENTER, DOWN, DOWN, DOWN, ENTER, DOWN, DOWN, DOWN) # HUD → Next Extend
            legacy = capture('legacy')
            assert read('next_extend') == 'true' and read('next_extend_location') is None
            key(RIGHT)
            assert read('next_extend_location') == 'off' and read('next_extend') == 'false'
            base = capture('base')
            w, h = base.size
            only(base, legacy, (w // 2 + 40, h - 16, w, h - 8))
            key(RIGHT)
            assert read('next_extend_location') == 'top-center' and read('next_extend') == 'true'
            top = capture('top')
            only(base, top, (w // 4, 24, w * 3 // 4, 32))
            key(RIGHT)
            assert read('next_extend_location') == 'bottom-left'
            left = capture('left')
            only(base, left, (0, h - 16, w // 2 - 40, h - 8))
            key(UP, UP, UP, RIGHT) # Rank cannot turn on with an occupied Bottom left.
            assert read('rank_hud') == 'off' and read('next_extend_location') == 'bottom-left'
            assert not diff(left, capture('rejected-rank'))
            key(DOWN, DOWN, RIGHT, UP, UP, RIGHT) # Put Rank at Bottom right, then Number.
            assert read('rank_hud') == 'number' and read('rank_hud_location') == 'bottom-right'
            both = capture('both')
            only(left, both, (w // 2, h - 16, w, h - 8))
            key(DOWN, DOWN, DOWN, RIGHT) # Skip occupied Bottom right, into Off.
            assert read('next_extend_location') == 'off' and read('rank_hud_location') == 'bottom-right'
            rank_only = capture('rank-only')
            only(rank_only, both, (0, h - 16, w // 2 - 40, h - 8))
            key(UP, RIGHT) # Rank goes Top center after Extend has vacated it.
            hud_top = capture('rank-top')
            assert read('rank_hud_location') == 'top-center'
            only(base, hud_top, (w // 4, 24, w * 3 // 4, 32))
            key(UP, UP, LEFT)
            assert not diff(base, capture('fully-restored'))
            key(DOWN, DOWN, RIGHT, UP, UP, RIGHT) # Rank alone at Bottom left.
            left_rank = capture('left-rank-only')
            only(base, left_rank, (0, h - 16, w // 2 - 40, h - 8))
            key(DOWN, DOWN, DOWN, RIGHT, RIGHT) # Top, then skip Rank's Bottom left to Bottom right.
            assert read('next_extend_location') == 'bottom-right'
            paired = capture('left-rank-right-extend')
            only(left_rank, paired, (w // 2 + 40, h - 16, w, h - 8))
            credits = (w // 2 - 40, h - 16, w // 2 + 40, h)
            assert not diff(base.crop(credits), paired.crop(credits))
            key(RIGHT)
            assert not diff(left_rank, capture('left-rank-restored'))
        finally:
            game.terminate()
            game.wait(timeout=8)


if __name__ == '__main__':
    cli = argparse.ArgumentParser(description=__doc__)
    cli.add_argument('binary', type=Path)
    cli.add_argument('media', type=Path)
    cli.add_argument('--arcade', action='store_true')
    cli.add_argument('--out', type=Path)
    args = cli.parse_args()
    with tempfile.TemporaryDirectory() as temp:
        work = args.out.resolve() if args.out else Path(temp)
        work.mkdir(parents=True, exist_ok=True)
        check(args.binary.resolve(), args.media.resolve(), work, args.arcade)
    print('Native HUD positions, legacy migration, stock readouts, conflict guard and complete pixel restoration passed.')
