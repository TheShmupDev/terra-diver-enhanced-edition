"""Replay one arcade credit on the Japanese ST-V cartridge and compare the native build."""
import argparse
from contextlib import contextmanager
import ctypes
import gzip
import hashlib
import json
from pathlib import Path
import re
import subprocess
import sys
import tempfile

from PIL import Image, ImageChops

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'vendor/saturn-recomp/src'))
from saturnrecomp import agent
from saturnrecomp.reference import Core, OPTIONS, PIXEL_XRGB8888, RETROPAD

CLOCK = '1997-01-28T12:00:00'
MENU_SHOTS = (800, 1500, 1800, 2000, 2150, 2200, 2250, 2400, 2700)
# Apply the input after sampling each update. Stage entry timing is measured independently.
COMBAT_INPUT = {196: 'RIGHT+A', 256: 'A', 446: 'LEFT+A', 486: '', 996: 'A',
                1096: 'C', 1106: '', 1196: 'B', 1206: ''}
LAST_TICK = 1800


def menu(ship):
    events = {1950: 'COIN', 1960: '', 2050: 'START', 2060: '', 2300: 'A', 2310: '',
              2700: 'A', 2800: ''}
    for field in (2180, 2210)[:ship - 1]:
        events.update({field: 'RIGHT', field + 10: ''})
    return events


@contextmanager
def reference(core_path, bios, rom, folder, *, hold_lives=False):
    # A fresh cabinet, powered on with the same weekday and clock as the native replay.
    (folder / (rom.stem + '.smpc')).write_bytes(bytes.fromhex('01 19 97 21 28 12 00 00 00 00 00 00'))
    options = dict(OPTIONS, beetle_saturn_autortc='disabled', beetle_saturn_save_method='libretro')
    core = Core(str(core_path), str(bios), str(rom), options=options, save_dir=str(folder), ports=2)
    RETROPAD['COIN'] = 2  # ST-V coin is RetroPad Select.
    try:
        field = 0

        def step():
            nonlocal field
            core.run()
            core.audio.clear()
            field += 1
            if hold_lives and field > 2100:
                core.write(0x060bda28, b'\x03')

        def frame():
            raw, w, h, pitch, fmt = core._raw
            if fmt == PIXEL_XRGB8888:
                image = Image.frombytes('RGB', (w, h), raw, 'raw', 'BGRX', pitch)
            else:
                image = Image.frombytes('RGB', (w, h), core.frame.rgb)
            if w != 352 or h < 224:
                raise ValueError(f'Unexpected arcade reference viewport {w} x {h}')
            y = (h - 224) // 2
            return image.crop((0, y, w, y + 224))

        def pad(buttons):
            core.pads[0] = set(filter(None, buttons.split('+')))

        def read(address, size):
            if address == 0x00180000 and size == 8:
                # Libretro SAVE_RAM exposes the 32 KiB chip without the unused even bus lane.
                backup = core.lib.retro_get_memory_data(0)
                if not backup:
                    raise RuntimeError('Reference core did not expose cabinet backup RAM.')
                bus = bytearray(b'\xff' * 8)
                bus[1::2] = ctypes.string_at(backup, 4)
                return bytes(bus)
            return core.read(address, size)

        yield step, read, pad, frame
    finally:
        core.close()


@contextmanager
def native(binary, cart, folder, *, hold_lives=False):
    args = ['--headless', '--settings', '-', '--save', '-', '--clock', CLOCK, '--cartridge', str(cart)]
    if hold_lives:
        args.extend(['--cheat', 'STV:060BDA28=03'])
    with agent.start(str(binary), args, str(folder)) as game:
        def frame():
            f = game.frame()
            return Image.frombytes('RGB', (f.width, f.height), f.rgb)

        yield lambda: game.step(1), game.read, lambda b: game.pad('X' if b == 'COIN' else b), frame


def replay(io, field, ship, save_image, visit_frame=None):
    step, read, pad, frame = io
    inputs = menu(ship)
    updates = []
    entry = None
    while field < 6000:
        if field in MENU_SHOTS:
            save_image(f'field-{field}', frame())
        if field >= 2600:
            stats = read(0x060bd99c, 0x98)
            tick = int.from_bytes(stats[0x0c:0x10], 'big')
            if entry is None and tick == 1 and read(0x0608da80, 1) == b'\x06':
                entry = field
            if entry is not None and (not updates or tick != updates[-1][0]):
                # JUET player record, then the cabinet's current difficulty rank.
                updates.append([tick, field - entry, stats[0x30:0x38].hex(), stats[0x5a],
                                stats[0x8c], stats[0x8e], int.from_bytes(stats[0x94:0x98], 'big'),
                                int.from_bytes(read(0x0608dba4, 4), 'big')])
                image = frame()
                updates[-1].extend([int.from_bytes(read(0x06078834, 4), 'big'),
                                    hashlib.sha256(image.tobytes()).hexdigest()])
                if visit_frame:
                    visit_frame(tick, image, updates[-1][-1])
                if tick == 1 or tick % 120 == 0:
                    save_image(f'update-{tick}', image)
                if tick == LAST_TICK:
                    if updates[0][3] != ship:
                        raise ValueError(f'Expected pilot {ship}, got {updates[0][3]}')
                    return dict(ship=ship, entry=entry, updates=updates)
                if tick in COMBAT_INPUT:
                    pad(COMBAT_INPUT[tick])
        if field in inputs:
            pad(inputs[field])
        step()
        field += 1
    raise ValueError(f'Stage 1 update {LAST_TICK} was never reached')


def record(args):
    out = args.directory
    out.mkdir(parents=True, exist_ok=True)
    if any(out.iterdir()):
        raise ValueError('Choose an empty reference directory.')
    frames = out / 'frames'
    if args.all_frames:
        frames.mkdir()

    def save_frame(tick, image, digest):
        image.save(frames / f'{tick}.png', compress_level=1)

    with tempfile.TemporaryDirectory() as tmp:
        profile = Path(tmp)
        (profile / (args.rom.stem + '.stveep')).write_bytes(args.cabinet.read_bytes())
        with reference(args.core, args.bios, args.rom, profile) as io:
            data = replay(io, 0, args.ship, lambda name, im: im.save(out / f'{name}.png'),
                          save_frame if args.all_frames else None)
    with gzip.open(out / 'reference.json.gz', 'wt') as f:
        json.dump(data, f)
    print(f'Recorded ship {args.ship}, Stage 1 entry at field {data["entry"]}.')


def compare(args):
    with gzip.open(args.directory / 'reference.json.gz', 'rt') as f:
        ref = json.load(f)
    pixels = {}

    def count_pixels(path, image):
        with Image.open(path) as expected:
            if image.size != expected.size:
                raise ValueError(f'{path}: reference {expected.size}, native {image.size}')
            red, green, blue = ImageChops.difference(image, expected).split()
            return image.width * image.height - ImageChops.lighter(
                red, ImageChops.lighter(green, blue)).histogram()[0]

    def check_image(name, image):
        pixels[name] = count_pixels(args.directory / f'{name}.png', image)

    frames = args.directory / 'frames'
    hashes = {row[0]: row[-1] for row in ref['updates']}
    changed = {}

    def check_frame(tick, image, digest):
        if digest != hashes.get(tick):
            changed[tick] = count_pixels(frames / f'{tick}.png', image)

    with tempfile.TemporaryDirectory() as tmp, native(args.binary, args.cartridge, Path(tmp)) as io:
        out = replay(io, 1, ref['ship'], check_image, check_frame if frames.is_dir() else None)
    rows = {s[0]: s[1:] for s in out['updates']}
    original = {s[0]: s[1:] for s in ref['updates']}
    paired = sorted(rows.keys() & original.keys())
    diffs = {name: sum(rows[t][i] != original[t][i] for t in paired)
             for i, name in enumerate(('timing', 'position', 'ship', 'lives', 'bombs', 'score',
                                       'rank', 'rng', 'picture'))}
    result = dict(ship=ref['ship'], native_entry=out['entry'], reference_entry=ref['entry'],
                  paired_updates=len(paired), unpaired_updates=sorted(rows.keys() ^ original.keys()),
                  differing_updates=diffs, differing_pixels=pixels)
    if frames.is_dir():
        result['all_stage_pixels'] = dict(compared=352 * 224 * len(paired), differing=sum(changed.values()),
                                          worst_update=max(changed, key=changed.get, default=None),
                                          worst_differing=max(changed.values(), default=0))
    print(json.dumps(result, indent=2))
    if args.check_baseline:
        limits = json.loads(Path(__file__).with_name('stv_accuracy_results.json').read_text())
        limit = limits['ships'][str(ref['ship'])]
        pixel_limit = limit['all_stage_pixels']
        full = result.get('all_stage_pixels')
        return (out['entry'] != ref['entry'] or ref['entry'] != limit['entry_field']
                or paired != list(range(1, limits['updates_per_ship'] + 1)) or bool(result['unpaired_updates'])
                or any(count > limit['differing_updates'][key] for key, count in diffs.items())
                or any(count > limit['differing_pixels'][key] for key, count in pixels.items())
                or bool(full and (full['differing'] > pixel_limit['differing']
                                  or full['worst_differing'] > pixel_limit['worst_differing'])))
    return (out['entry'] != ref['entry'] or bool(result['unpaired_updates'])
            or any(diffs.values()) or any(pixels.values()))


def campaign_buttons():
    from campaign import campaign_input
    buttons = ['1950:X', '1960:', '2050:START', '2060:', '2300:A', '2310:']
    buttons.extend(e for e in campaign_input(True).split(',') if int(e.split(':')[0]) >= 2980)
    return buttons


# After the last boss, JUET enters the ending, ranking and title before the
# attract loop. The seventh overlay also runs in that loop after a credit.
POSTGAME_SCENES = (5, 11, 7, 2)


def stage_signatures(cartridge):
    return {(cartridge.parent / 'modules' / f'ARCADE_{i}.bin').read_bytes()[:16]: i
            for i in range(1, 8)}


# The first repeated update in the original longer-briefing route is on field 6212.
BRIEFING_ENTRY = 3085
BRIEFING_LAST = 6211


class BriefingTrace:
    """Digest consecutive fields so a one-field seed or input error fails the replay."""
    def __init__(self):
        self.counter = hashlib.sha256()
        self.game = hashlib.sha256()
        self.first_tick = None
        self.seed = None

    def sample(self, field, read):
        if 100 <= field <= 1100 or 1400 <= field <= 3084:
            # The BIOS advances this battery-backed counter in its VBlank-IN handler.
            self.counter.update(read(0x00180000, 8)[1::2])
        if BRIEFING_ENTRY <= field <= BRIEFING_LAST:
            stats = read(0x060bd9a8, 0x8c)
            rng = read(0x06078834, 4)
            if self.first_tick is None:
                self.first_tick = int.from_bytes(stats[:4], 'big')
                self.seed = int.from_bytes(rng, 'big')
            for value in (stats[:4], stats[0x24:0x2c], stats[0x88:0x8c],
                          read(0x0608dba4, 4), rng):
                self.game.update(value)

    def result(self):
        return dict(first_tick=self.first_tick, first_rng=self.seed,
                    bios_counter_sha256=self.counter.hexdigest(),
                    stage_1_sha256=self.game.hexdigest())


def briefing(args):
    expected = json.loads(args.reference.read_text())['briefing']
    buttons = dict((int(f), 'COIN' if keys == 'X' else keys)
                   for f, keys in (entry.split(':', 1) for entry in campaign_buttons()))
    trace = BriefingTrace()
    with tempfile.TemporaryDirectory() as tmp:
        with native(args.binary, args.cartridge, Path(tmp), hold_lives=True) as (step, read, pad, _):
            for field in range(1, BRIEFING_LAST + 1):
                if field in buttons:
                    pad(buttons[field])
                trace.sample(field, read)
                step()
    result = trace.result()
    if result != expected:
        raise ValueError(f'Longer briefing trace differs. Expected {expected}, got {result}')
    fields = BRIEFING_LAST - BRIEFING_ENTRY + 1
    print(f"BIOS counter and {fields:,} gameplay fields matched. First seed {result['first_rng']}.")


def record_campaign(args):
    from campaign import LAST_FRAME
    signatures = stage_signatures(args.cartridge)
    buttons = {int(field): ('COIN' if keys == 'X' else keys) for field, keys
               in (entry.split(':', 1) for entry in campaign_buttons())}
    entries, scenes = [], []
    trace = BriefingTrace()
    with tempfile.TemporaryDirectory() as tmp:
        folder = Path(tmp)
        (folder / (args.rom.stem + '.stveep')).write_bytes(args.cabinet.read_bytes())
        with reference(args.core, args.bios, args.rom, folder, hold_lives=True) as (step, read, pad, _):
            for field in range(1, LAST_FRAME + 1):
                step()
                if field in buttons:
                    pad(buttons[field])
                trace.sample(field, read)
                if field >= 2100 and signatures.get(read(0x060e0000, 16)) == len(entries) + 1:
                    entries.append(field)
                    if len(entries) == 7:
                        break
                if len(entries) == 6 and len(scenes) < len(POSTGAME_SCENES):
                    if read(0x0608da80, 1)[0] == POSTGAME_SCENES[len(scenes)]:
                        scenes.append(field)
    if len(entries) != 7 or len(scenes) != len(POSTGAME_SCENES):
        raise ValueError(f'Incomplete original route. Overlays {entries}, post-game scenes {scenes}')
    args.output.write_text(json.dumps({'overlay_fields': entries, 'postgame_fields': scenes,
                                      'briefing': trace.result()}, indent=2) + '\n')


def campaign(args):
    from campaign import LAST_FRAME
    signatures = stage_signatures(args.cartridge)
    with tempfile.TemporaryDirectory() as tmp:
        folder = Path(tmp)
        (folder / 'inputs').write_text(','.join(campaign_buttons()))
        command = [args.binary, '--cartridge', args.cartridge, '--settings', '-', '--save', '-',
                   '--clock', CLOCK, '--headless', '--input', '@inputs', '--cheat', 'STV:060BDA28=03',
                   '--progress', 'stages', '--progress-keep', '060e0000:16,0608da80:1',
                   '--watch', '0608da80:0608da80',
                   '--vblanks', str(LAST_FRAME), '--out', '.']
        with (folder / 'log').open('wb') as log:
            run = subprocess.run(command, cwd=folder, stdout=log, stderr=log)
        if run.returncode:
            raise RuntimeError((folder / 'log').read_text(errors='replace')[-1800:])
        seen = []
        for row in (folder / 'stages').read_text().splitlines():
            field, signature, scene = row.split()
            stage = signatures.get(bytes.fromhex(signature))
            if stage and stage == len(seen) + 1:
                seen.append((stage, int(field)))
        if len(seen) != 7:
            raise RuntimeError(f'Incomplete cartridge route. Stage overlays reached: {seen}')
        scenes = []
        stores = re.compile(r'store(?:8|16|32) 0608DA80 = ([0-9A-F]{2})[0-9A-F]* .*?VBlank (\d+)')
        with (folder / 'log').open(errors='replace') as log:
            for row in log:
                match = stores.search(row)
                if match and int(match[2]) >= seen[5][1] and int(match[1], 16) == POSTGAME_SCENES[len(scenes)]:
                    # A CPU write during this field is visible at the next VBlank sample.
                    scenes.append(int(match[2]) + 1)
                    if len(scenes) == len(POSTGAME_SCENES):
                        break
        if len(scenes) != len(POSTGAME_SCENES):
            raise RuntimeError(f'Incomplete post-game scene sequence. Reached {scenes}')
    print(f'Completed {LAST_FRAME} fields. Overlay entry fields: {seen}. Ending to title: {scenes}')
    if args.reference:
        reference_data = json.loads(args.reference.read_text())
        expected = reference_data['overlay_fields']
        if len(expected) != len(seen):
            raise ValueError('The reference must contain all seven overlays.')
        print('Native minus reference in refreshes (stages 1–6, post-credit demo):',
              [field - ref for (_, field), ref in zip(seen, expected)])
        print('Ending, ranking and return-to-title differences:',
              [field - ref for field, ref in zip(scenes, reference_data['postgame_fields'], strict=True)])


if __name__ == '__main__':
    cli = argparse.ArgumentParser(description=__doc__)
    cmd = cli.add_subparsers(dest='mode', required=True)
    for mode, paths in [('record', ('core', 'bios', 'rom', 'directory')),
                        ('compare', ('binary', 'cartridge', 'directory')),
                        ('record-campaign', ('core', 'bios', 'rom', 'output')),
                        ('campaign', ('binary', 'cartridge')),
                        ('briefing', ('binary', 'cartridge'))]:
        p = cmd.add_parser(mode)
        for name in paths:
            p.add_argument(name, type=lambda s: Path(s).resolve())
        if mode in ('record', 'record-campaign'):
            p.add_argument('--cabinet', type=Path, default=ROOT / 'private/variants/stv/cabinet.bin')
            if mode == 'record':
                p.add_argument('--ship', type=int, choices=(1, 2, 3), default=1)
                p.add_argument('--all-frames', action='store_true',
                               help='Save every gameplay image for exact per-pixel totals.')
            else:
                p.add_argument('--cartridge', type=Path, default=ROOT / 'private/variants/stv/cartridge.bin')
        elif mode == 'briefing':
            p.add_argument('--reference', type=Path, default=Path(__file__).with_name('stv_accuracy_results.json'))
        elif mode == 'campaign':
            p.add_argument('--reference', type=Path)
        elif mode == 'compare':
            result_mode = p.add_mutually_exclusive_group()
            result_mode.add_argument('--report-only', action='store_true')
            result_mode.add_argument('--check-baseline', action='store_true')
    args = cli.parse_args()
    if args.mode == 'record':
        record(args)
    elif args.mode == 'record-campaign':
        record_campaign(args)
    elif args.mode == 'briefing':
        briefing(args)
    elif args.mode == 'campaign':
        campaign(args)
    elif compare(args) and not args.report_only:
        sys.exit(1)
