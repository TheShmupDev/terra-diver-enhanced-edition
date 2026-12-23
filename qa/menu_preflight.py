"""Run the private release checks for blank menus and damaged lettering."""
import argparse
from concurrent.futures import ThreadPoolExecutor
import os
from pathlib import Path
import subprocess
import sys
import tempfile


# Minimum size at common display scales, then irregular desktop sizes.
VIEWPORTS = ((1, 560, 470), (1.25, 700, 588), (1.5, 840, 705),
             (1.75, 980, 823), (2, 1120, 940), (2, 1916, 1378),
             (1.25, 1198, 861), (1.5, 1437, 1034), (1, 643, 511))


def verify(args, root):
    if not __debug__:
        raise RuntimeError('The game tests require Python assertions')
    env = dict(os.environ, HOME=str(root), CFFIXED_USER_HOME=str(root), XDG_CONFIG_HOME=str(root),
               SDL_VIDEO_DRIVER='dummy', SDL_AUDIO_DRIVER='dummy', SDL_RENDER_DRIVER='software')
    setup = args.setup_build
    subprocess.run([setup / 'terra_check_launcher_layout'], env=env, check=True, timeout=30)
    for scale, width, height in VIEWPORTS:
        print(f'Checking launcher at {width} × {height}, {scale}x', flush=True)
        with tempfile.TemporaryDirectory(dir=root) as scratch:
            subprocess.run([setup / 'terra_check_launcher_ui', str(scale), str(width), str(height), scratch],
                           env=dict(env, TERRA_LAUNCHER_TABS_ONLY='1'), check=True, timeout=120)
    saturn = (args.saturn, args.cue)
    checks = [
        ('game_language.py', *saturn, args.arcade, args.cartridge),
        ('saturn_title_attract.py', args.reference, *saturn, root / 'titles',
         '--reference-release', '--timeout', '400'),
        ('saturn_boss_text.py', *saturn),
        ('saturn_stage6_text.py', *saturn),
    ]

    def run(check):
        script, *params = check
        subprocess.run([sys.executable, '-u', Path(__file__).with_name(script), *params],
                       env=env, check=True, timeout=1800)

    with ThreadPoolExecutor(max_workers=2) as pool:
        for _ in pool.map(run, checks):
            pass
    print('Launcher, title, language, slot and Continue checks passed.')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ('setup_build', 'reference', 'saturn', 'cue', 'arcade', 'cartridge'):
        parser.add_argument(name, type=lambda p: Path(p).resolve(strict=True))
    with tempfile.TemporaryDirectory() as work:
        verify(parser.parse_args(), Path(work))
