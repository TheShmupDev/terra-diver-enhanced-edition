"""Measure the first visible Stage 1 movement and shot against an idle replay."""
import argparse
from pathlib import Path
import re
import subprocess
import tempfile

from PIL import Image

HERE = Path(__file__).resolve().parent


def capture(binary, media, out, action, mode, ship, arcade, enhanced=False):
    out.mkdir()
    if arcade:
        from stv_accuracy import menu
        steps = [f"{f}:{'X' if key == 'COIN' else key}" for f, key in menu(ship).items()]
        press, pilot_word = 3050, '060BD9F4'
    else:
        steps = [s for s in (HERE / 'stage1.input').read_text().strip().split(',')
                 if int(s.partition(':')[0]) < 2980]
        steps += {1: [], 2: ['2010:RIGHT', '2018:'],
                  3: ['2008:RIGHT', '2015:', '2032:RIGHT', '2040:']}[ship]
        steps += ['2980:A', '2982:']
        press, pilot_word = 3964, '060C5574'

    fields = range(press - 1, press + 7)
    steps += [f'{press}:{action}', f'{press + 3}:']
    steps.sort(key=lambda s: int(s.partition(':')[0]))
    settings = '-'
    if mode == 'original':
        settings = HERE / 'original-video.ini'
    if mode == 'reduced':
        settings = out / 'settings.ini'
        settings.write_text('[display]\npreview_sprites = false\n')
    command = [binary, '--cartridge' if arcade else '--cue', media, '--headless', '--save', '-',
               '--clock', '1997-01-28T12:00:00', '--input', ','.join(steps), '--settings', settings,
               '--peek', pilot_word, '--shot', ','.join(map(str, fields)),
               '--vblanks', str(max(fields)), '--out', out]
    if enhanced:
        command.append('--enhanced')
    pad_word, caller = ('060BDA1C', '06005FE8') if arcade else ('060C55A0', '06007F48')
    command += ['--watch', f'{pad_word}:{int(pad_word, 16) + 1:08X}',
                '--watch-vblanks', f'{press - 1}:{press + 5}']
    log = subprocess.run(command, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, timeout=90)
    text = log.stdout.decode(errors='replace')
    if log.returncode:
        raise RuntimeError(text[-1200:])
    selected = re.search(rf'^\s*{pilot_word}: ([0-9A-F]{{8}})', text, re.M)
    if not selected or int(selected[1], 16) >> 8 & 255 != ship:
        raise RuntimeError(f'The input replay did not select ship {ship}.')
    if action:
        marker = rf'store16 {pad_word} = ([0-9A-F]{{4}}) in \S+ \(pr {caller}, VBlank (\d+)'
        buttons = {'RIGHT': 0x0040, 'A': 0x0001} if arcade else {'RIGHT': 0x8000, 'A': 0x0400}
        bit = buttons[action]
        held = [int(field) for value, field in re.findall(marker, text) if int(value, 16) & bit]
        start = press + int(arcade or mode == 'original')
        if held != list(range(start, start + 3)):
            raise RuntimeError(f'Ship {ship}, {action}: unexpected press or release fields {held}')
    frames = []
    for field in fields:
        with Image.open(out / f'shot-{field}.png') as shot:
            frames.append((shot.size, shot.convert('RGB').tobytes()))
    return frames


def verify(binary, media, ships=(1,), arcade=False, enhanced=False):
    arcade = arcade or enhanced
    with tempfile.TemporaryDirectory() as directory:
        work = Path(directory)
        for ship in ships:
            for mode, expected in [('default', 1), ('reduced', 2), ('original', 3 if arcade else 4)]:
                idle = capture(binary, media, work / f'{ship}-{mode}-idle', '', mode, ship, arcade, enhanced)
                for action in ('RIGHT', 'A'):
                    frames = capture(binary, media, work / f'{ship}-{mode}-{action}', action, mode, ship, arcade, enhanced)
                    first = next((i - 1 for i, (a, b) in enumerate(zip(idle, frames)) if a != b), None)
                    if first != expected:
                        raise RuntimeError(f'Ship {ship}, {mode}, {action}: expected {expected} fields, got {first}')
                    print(f'Ship {ship}, {mode}, {action}: first visible change at input + {first}')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('binary', type=Path)
    parser.add_argument('media', type=Path)
    parser.add_argument('--all-ships', action='store_true')
    edition = parser.add_mutually_exclusive_group()
    edition.add_argument('--arcade', action='store_true')
    edition.add_argument('--enhanced', action='store_true')
    args = parser.parse_args()
    verify(args.binary.resolve(), args.media.resolve(), (1, 2, 3) if args.all_ships else (1,), args.arcade, args.enhanced)
