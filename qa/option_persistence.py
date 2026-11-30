"""Change options through the original menus, interrupt the games, and verify two cold reloads."""
import argparse
from hashlib import sha256
import os
from pathlib import Path
import subprocess
import sys
import tempfile
import time

from PIL import Image


class Inputs:
    def __init__(self):
        self.events = []

    def tap(self, field, button):
        self.events.extend([f'{field}:{button}', f'{field + 4}:'])

    def repeat(self, field, count, spacing, button):
        for i in range(count):
            self.tap(field + i * spacing, button)


def saturn(change):
    route = Inputs()
    route.tap(1450, 'START')
    route.tap(1669, 'START')
    route.repeat(1795, 2, 29, 'DOWN')
    route.tap(1853, 'A')  # Options, initially focused on difficulty.
    if change:
        route.tap(2077, change)
        route.tap(2111, 'START')
    return route.events, 2076, 2400


def system(change):
    route = Inputs()
    route.tap(2100, 'L')
    route.repeat(2234, 5, 22, 'R')
    route.tap(2344, 'L')  # System Assignments.
    if change:
        route.repeat(2458, 2, 22, 'R')
        route.tap(2502, 'L')  # Toggle Advertise Sound.
        route.repeat(2546, 3, 22, 'R')
        route.tap(2612, 'L')  # Exit the submenu.
        route.repeat(2796, 5, 22, 'R')
        route.tap(2906, 'L')  # Exit the BIOS test menu and commit EEPROM.
    return route.events, 2457, 3230


def game(change):
    route = Inputs()
    route.tap(2100, 'L')
    route.repeat(2264, 9, 24, 'R')
    route.tap(2480, 'L')  # Cartridge test menu.
    route.repeat(2734, 3, 24, 'R')
    route.tap(2806, 'L')  # Game Assignments.
    if change:
        route.tap(2960, 'R')
        route.tap(2984, 'L')  # Advance the difficulty.
        route.repeat(3024, 10, 24, 'R')
        route.tap(3264, 'L')
        route.repeat(3418, 3, 24, 'R')
        route.tap(3490, 'L')
        route.tap(3714, 'R')
        route.tap(3738, 'L')
    return route.events, 2959, 4062


def clock(change):
    route = Inputs()
    route.tap(2100, 'L')
    route.repeat(2264, 4, 26, 'R')
    route.tap(2368, 'L')  # Clock Adjustments.
    if change:
        route.tap(2512, 'R')
        route.tap(2538, 'L')  # The day advances from 28 to 31.
        route.repeat(2564, 11, 26, 'R')
        route.tap(2850, 'L')  # SET updates the cabinet clock.
    return route.events, 2511, 3070


def replay(command, save, settings, folder, route, env):
    events, sample, end = route
    folder.mkdir()
    save_args = ['--save', save] if save is not None else []
    with (folder / 'game.log').open('wb') as log:
        proc = subprocess.Popen([*command, *save_args, '--settings', settings, '--headless',
                                 '--clock', '1997-01-28T11:59:48', '--input', ','.join(events),
                                 '--shot', f'{sample},{end}', '--out', folder],
                                env=env, stdout=log, stderr=subprocess.STDOUT)
        try:
            deadline = time.monotonic() + 180
            while not (folder / f'shot-{end}.png').exists():
                if proc.poll() is not None or time.monotonic() >= deadline:
                    raise RuntimeError((folder / 'game.log').read_text(errors='replace')[-1200:])
                time.sleep(0.03)
        finally:
            proc.kill()
            proc.wait()
    return folder / f'shot-{sample}.png'


def verify(binary, cue, arcade, cartridge):
    with tempfile.TemporaryDirectory() as tmp:
        root = Path(tmp)
        env = os.environ.copy()
        use_defaults = os.name == 'nt' or sys.platform.startswith('linux')
        if use_defaults:
            env['APPDATA' if os.name == 'nt' else 'XDG_DATA_HOME'] = str(root / 'profile')
        settings = Path(__file__).with_name('original-video.ini').resolve()
        tests = [
            ('Saturn difficulty', [binary, '--cue', cue], saturn, root / 'saturn.bup',
             (164, 83, 342, 155), ['RIGHT', 'LEFT', None],
             ['2a92795a25ada509', '19dc5d754cdd8b08', '2a92795a25ada509']),
            ('ST-V advertise sound', [arcade, '--cartridge', cartridge], system, root / 'cab.eep',
             (260, 116, 294, 132), [True, True, False],
             ['b7047cd901bbbd83', 'f7aa1c95c2beea76', 'b7047cd901bbbd83']),
            ('ST-V game difficulty', [arcade, '--cartridge', cartridge], game, root / 'cab.eep',
             (164, 28, 318, 43), [True, True, False],
             ['e79c97224cbae66d', '581d3e1c3ce3a443', 'e991e20d1848b18b']),
            ('ST-V cabinet date', [arcade, '--cartridge', cartridge], clock, root / 'cab.eep',
             (86, 62, 111, 72), [True, False, False],
             ['9e527158b1697da8', 'b8487bb02d3f26ed', 'b8487bb02d3f26ed']),
        ]
        for name, command, enter, save, region, changes, expected in tests:
            for n, (change, fingerprint) in enumerate(zip(changes, expected)):
                png = replay(command, None if use_defaults else save, settings, root / f'{name}-{n}',
                             enter(change), env)
                with Image.open(png) as image:
                    actual = sha256(image.convert('RGB').crop(region).tobytes()).hexdigest()
                if not actual.startswith(fingerprint):
                    raise AssertionError(f'{name} on boot {n + 1}: expected {fingerprint}, got {actual}')
            print(f'{name} survived both cold reloads.', flush=True)


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ('binary', 'cue', 'arcade', 'cartridge'):
        parser.add_argument(name, type=lambda p: Path(p).resolve(strict=True))
    verify(**vars(parser.parse_args()))
