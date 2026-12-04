"""Replay one arcade credit on the Japanese ST-V cartridge and compare the native build."""
import argparse
from contextlib import contextmanager
import ctypes
import gzip
import hashlib
import json
from pathlib import Path
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT))
sys.path.insert(0, str(ROOT / 'vendor/saturn-recomp/src'))
from tools.stv_overlays import stage_images
from saturnrecomp import agent
from saturnrecomp.reference import Core, OPTIONS, PIXEL_XRGB8888, RETROPAD

CLOCK = '1997-01-28T12:00:00'
ORIGINAL_VIDEO = ROOT / 'qa/original-video.ini'
MENU_SHOTS = (800, 1500, 1800, 2000, 2150, 2200, 2250, 2400, 2700)
# Apply the input after sampling each update. Stage entry timing is measured independently.
COMBAT_INPUT = {196: 'RIGHT+A', 256: 'A', 446: 'LEFT+A', 486: '', 996: 'A',
                1096: 'C', 1106: '', 1196: 'B', 1206: ''}
LAST_TICK = 1800


def menu(ship, *, skip_launch=True):
    events = {1950: 'COIN', 1960: '', 2050: 'START', 2060: '', 2300: 'A', 2310: ''}
    if skip_launch:
        events.update({2700: 'A', 2800: ''})
    for field in (2180, 2210)[:ship - 1]:
        events.update({field: 'RIGHT', field + 10: ''})
    return events


@contextmanager
def original_cabinet(core_path, bios, rom, folder):
    # A fresh cabinet, powered on with the same weekday and clock as the native replay.
    (folder / (rom.stem + '.smpc')).write_bytes(bytes.fromhex('01 19 97 21 28 12 00 00 00 00 00 00'))
    options = dict(OPTIONS, beetle_saturn_autortc='disabled', beetle_saturn_save_method='libretro')
    core = Core(str(core_path), str(bios), str(rom), options=options, save_dir=str(folder), ports=2)
    RETROPAD['COIN'] = 2  # ST-V coin is RetroPad Select.
    try:
        yield core
    finally:
        core.close()


def cartridge_frame(core):
    from PIL import Image
    raw, w, h, pitch, fmt = core._raw
    if fmt == PIXEL_XRGB8888:
        image = Image.frombytes('RGB', (w, h), raw, 'raw', 'BGRX', pitch)
    else:
        image = Image.frombytes('RGB', (w, h), core.frame.rgb)
    if w != 352 or h < 224:
        raise ValueError(f'Unexpected arcade reference viewport {w} x {h}')
    y = (h - 224) // 2
    return image.crop((0, y, w, y + 224))


@contextmanager
def reference(core_path, bios, rom, folder, *, hold_lives=False):
    with original_cabinet(core_path, bios, rom, folder) as core:
        field = 0

        def step():
            nonlocal field
            core.run()
            core.audio.clear()
            field += 1
            if hold_lives and field > 2100:
                core.write(0x060bda28, b'\x03')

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

        yield step, read, pad, lambda: cartridge_frame(core)


@contextmanager
def native(binary, cart, folder, *, hold_lives=False, field_end_from=None, enhanced=False,
           latch_field_end_video=False):
    args = ['--headless', '--settings', str(ORIGINAL_VIDEO), '--save', '-', '--clock', CLOCK, '--cartridge', str(cart)]
    if enhanced:
        args.append('--enhanced')
    if hold_lives:
        args.extend(['--cheat', 'STV:060BDA28=03'])
    with agent.start(str(binary), args, str(folder)) as game:
        phase = 'sample-phase field-end-video' if latch_field_end_video else 'sample-phase field-end'
        if latch_field_end_video and field_end_from is None:
            field_end_from = game.vblank
        if field_end_from == game.vblank:
            game._ask(phase)

        def frame():
            from PIL import Image
            f = game.frame()
            return Image.frombytes('RGB', (f.width, f.height), f.rgb)

        def step():
            if field_end_from is not None and game.vblank + 1 == field_end_from:
                # Compare at the reference core’s NTSC top-blanking boundary.
                game._ask(phase)
            game.step(1)

        yield step, game.read, lambda b: game.pad('X' if b == 'COIN' else b), frame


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


def pixel_difference(path, image):
    from PIL import Image, ImageChops
    with Image.open(path) as expected:
        if image.size != expected.size:
            raise ValueError(f'{path}: stored image {expected.size}, compared image {image.size}')
        red, green, blue = ImageChops.difference(image, expected.convert('RGB')).split()
        return ImageChops.lighter(red, ImageChops.lighter(green, blue))


def count_pixels(path, image):
    difference = pixel_difference(path, image)
    return image.width * image.height - difference.histogram()[0]


def launch_digest(io, initial_field, ship, first, stage_load, *, skip):
    step, read, pad, frame = io
    inputs = menu(ship, skip_launch=skip)
    sequence = hashlib.sha256()
    for field in range(initial_field, stage_load + 1):
        if first - 1 <= field <= stage_load:
            scene = read(0x0608DA80, 2)
            if (scene[0] == 4) != (first <= field < stage_load):
                raise ValueError(f'Unexpected launch scene {scene.hex()} on refresh {field}')
            if field == stage_load and scene != b'\x06\x00':
                raise ValueError(f'Stage 1 did not start loading on refresh {field}')
        if first <= field < stage_load:
            image = frame()
            if image.size != (352, 224):
                raise ValueError(f'Unexpected launch picture size at refresh {field}: {image.size}')
            sequence.update(hashlib.sha256(image.tobytes()).digest())
        if field in inputs:
            pad(inputs[field])
        if field < stage_load:
            step()
    return sequence.hexdigest()


def launch(args):
    expected = json.loads(Path(__file__).with_name('stv-short-replay.json').read_text())['launch']
    route = expected['skipped' if args.skip else 'uninterrupted']
    first, stage_load = expected['first_refresh'], route['stage_load_refresh']
    with tempfile.TemporaryDirectory() as tmp, native(args.binary, args.cartridge, Path(tmp),
                                                     enhanced=args.enhanced) as io:
        digest = launch_digest(io, 1, args.ship, first, stage_load, skip=args.skip)
    if digest != route['rgb_sequence_sha256'][str(args.ship)]:
        raise ValueError(f'Ship {args.ship} launch differs from JUET on refreshes {first}–{stage_load - 1}: {digest}')
    print(f'Ship {args.ship} matched all {stage_load - first} JUET pictures and began loading Stage 1 on refresh {stage_load}.')


def compare(args):
    with gzip.open(args.directory / 'reference.json.gz', 'rt') as f:
        ref = json.load(f)
    pixels = {}

    def check_image(name, image):
        pixels[name] = count_pixels(args.directory / f'{name}.png', image)

    frames = args.directory / 'frames'
    hashes = {row[0]: row[-1] for row in ref['updates']}
    changed = {}

    def check_frame(tick, image, digest):
        if digest != hashes.get(tick):
            changed[tick] = count_pixels(frames / f'{tick}.png', image)

    with tempfile.TemporaryDirectory() as tmp, native(args.binary, args.cartridge, Path(tmp),
                                                     enhanced=args.enhanced) as io:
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
    if frames.is_dir() or diffs['picture'] == 0:
        result['all_stage_pixels'] = dict(compared=352 * 224 * len(paired), differing=sum(changed.values()),
                                          worst_update=max(changed, key=changed.get, default=None),
                                          worst_differing=max(changed.values(), default=0))
    print(json.dumps(result, indent=2))
    if args.check_baseline:
        limits = json.loads(args.check_baseline.read_text())
        limit = limits['ships'][str(ref['ship'])]
        pixel_limit = limit['all_stage_pixels']
        if 'all_stage_pixels' not in result:
            raise ValueError('The RGB hashes differ. Record the reference with --all-frames to check the pixel limits.')
        full = result['all_stage_pixels']
        return (out['entry'] != ref['entry'] or ref['entry'] != limit['entry_field']
                or paired != list(range(1, limits['updates_per_ship'] + 1)) or bool(result['unpaired_updates'])
                or any(count > limit['differing_updates'][key] for key, count in diffs.items())
                or any(count > limit['differing_pixels'][key] for key, count in pixels.items())
                or full['differing'] > pixel_limit['differing']
                or full['worst_differing'] > pixel_limit['worst_differing'])
    return (out['entry'] != ref['entry'] or bool(result['unpaired_updates'])
            or any(diffs.values()) or any(pixels.values()))


def campaign_buttons(ship=1, *, steady_fire=False):
    from campaign import campaign_input
    buttons = ['1950:X', '1960:', '2050:START', '2060:', '2300:A', '2310:']
    for field in (2180, 2210)[:ship - 1]:
        buttons.extend((f'{field}:RIGHT', f'{field + 10}:'))
    combat = campaign_input(not steady_fire, steady_fire=steady_fire)
    buttons.extend(e for e in combat.split(',') if int(e.split(':')[0]) >= 2980)
    return sorted(buttons, key=lambda event: int(event.partition(':')[0]))


# After the last boss, JUET enters the ending, ranking and title before the
# attract loop. The seventh overlay also runs in that loop after a credit.
POSTGAME_SCENES = (5, 11, 7, 2)


def stage_signatures(cartridge):
    # The importer mirrors the contiguous 1 MiB program at cartridge offset 0x200000.
    with cartridge.open('rb') as image:
        image.seek(0x200000)
        program = image.read(0x100000)
    return {data[:16]: index for index, (_, data) in enumerate(stage_images(program), 1)}


# The original loads the next overlay on field 15482.
BRIEFING_ENTRY = 3085
STAGE_ONE_LAST = 15481
STAGE_TWO_ENTRY = 15553
# The next busy sequence first differs on refresh 21315.
STAGE_TWO_CHECK_END = 21314


class BriefingTrace:
    """Digest consecutive fields so a one-field seed or input error fails the replay."""
    def __init__(self):
        self.counter = hashlib.sha256()
        self.stage_one = hashlib.sha256()
        self.stage_two = hashlib.sha256()
        self.first_tick = None
        self.seed = None

    def sample(self, field, read):
        if 100 <= field <= 1100 or 1400 <= field <= 3084:
            # The BIOS advances this battery-backed counter in its VBlank-IN handler.
            self.counter.update(read(0x00180000, 8)[1::2])
        if BRIEFING_ENTRY <= field <= STAGE_ONE_LAST:
            digest = self.stage_one
        elif STAGE_TWO_ENTRY <= field <= STAGE_TWO_CHECK_END:
            digest = self.stage_two
        else:
            return

        stats = read(0x060bd9a8, 0x8c)
        rng = read(0x06078834, 4)
        if self.first_tick is None:
            self.first_tick = int.from_bytes(stats[:4], 'big')
            self.seed = int.from_bytes(rng, 'big')
        for value in (stats[:4], stats[0x24:0x2c], stats[0x88:0x8c],
                      read(0x0608dba4, 4), rng):
            digest.update(value)

    def result(self):
        return dict(first_tick=self.first_tick, first_rng=self.seed,
                    bios_counter_sha256=self.counter.hexdigest(),
                    stage_1_sha256=self.stage_one.hexdigest(),
                    stage_2_opening_sha256=self.stage_two.hexdigest())


def briefing(args):
    expected = json.loads(args.reference.read_text())['briefing']
    buttons = dict((int(f), 'COIN' if keys == 'X' else keys)
                   for f, keys in (entry.split(':', 1) for entry in campaign_buttons()))
    trace = BriefingTrace()
    with tempfile.TemporaryDirectory() as tmp:
        with native(args.binary, args.cartridge, Path(tmp), hold_lives=True,
                    field_end_from=BRIEFING_ENTRY) as (step, read, pad, _):
            for field in range(1, STAGE_TWO_CHECK_END + 1):
                if field in buttons:
                    pad(buttons[field])
                trace.sample(field, read)
                step()
    result = trace.result()
    if result != expected:
        raise ValueError(f'Longer briefing trace differs. Expected {expected}, got {result}')
    stage_one_fields = STAGE_ONE_LAST - BRIEFING_ENTRY + 1
    stage_two_fields = STAGE_TWO_CHECK_END - STAGE_TWO_ENTRY + 1
    print(f"BIOS counter, {stage_one_fields:,} Stage 1 fields and {stage_two_fields:,} Stage 2 fields matched.")


def record_campaign(args):
    from campaign import LAST_FRAME
    signatures = stage_signatures(args.cartridge)
    buttons = {int(field): ('COIN' if keys == 'X' else keys) for field, keys
               in (entry.split(':', 1) for entry in campaign_buttons(args.ship))}
    entries, scenes, stage_scores = [], [], []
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
                    if len(entries) == 1 and read(0x060bd9f6, 1)[0] != args.ship:
                        raise ValueError(f'The cartridge did not select pilot {args.ship}.')
                    if 1 <= len(entries) <= 5:
                        stage_scores.append(int.from_bytes(read(0x060bda30, 4), 'big'))
                    entries.append(field)
                    if len(entries) == 7:
                        break
                if len(entries) == 6 and len(scenes) < len(POSTGAME_SCENES):
                    if read(0x0608da80, 1)[0] == POSTGAME_SCENES[len(scenes)]:
                        if not scenes:
                            stage_scores.append(int.from_bytes(read(0x060bda30, 4), 'big'))
                        scenes.append(field)
    if len(entries) != 7 or len(scenes) != len(POSTGAME_SCENES):
        raise ValueError(f'Incomplete original route. Overlays {entries}, post-game scenes {scenes}')
    if len(stage_scores) != 6:
        raise ValueError(f'Missing original stage scores: {stage_scores}')
    args.output.write_text(json.dumps({'ship': args.ship, 'overlay_fields': entries, 'postgame_fields': scenes,
                                      'stage_end_scores': stage_scores, 'briefing': trace.result()}, indent=2) + '\n')


def campaign(args):
    from campaign import LAST_FRAME
    if args.require_match and not args.reference:
        raise ValueError('--require-match needs a campaign reference with stage-end scores.')
    reference_data = json.loads(args.reference.read_text()) if args.reference else None
    if reference_data and reference_data.get('ship', 1) != args.ship:
        raise ValueError('Choose the ship used in the campaign reference.')
    if args.require_match and 'stage_end_scores' not in reference_data:
        raise ValueError('Record a new campaign reference to compare cumulative stage scores.')
    signatures = stage_signatures(args.cartridge)
    with tempfile.TemporaryDirectory() as tmp:
        folder = Path(tmp)
        (folder / 'inputs').write_text(','.join(campaign_buttons(args.ship)))
        command = [args.binary, '--cartridge', args.cartridge, '--settings', str(ORIGINAL_VIDEO), '--save', '-',
                   '--clock', CLOCK, '--headless', '--input', '@inputs', '--cheat', 'STV:060BDA28=03',
                   '--out', '.']

        def changes(name, ranges, last):
            # --progress records all ranges whenever its first range changes.
            with (folder / 'log').open('wb') as log:
                run = subprocess.run([*command, '--progress', name, '--progress-keep', ranges,
                                      '--vblanks', str(last)], cwd=folder, stdout=log, stderr=log)
            if run.returncode:
                raise RuntimeError((folder / 'log').read_text(errors='replace')[-1800:])
            return (row.split() for row in (folder / name).read_text().splitlines())

        seen, stage_scores = [], []
        for field, signature, score, pilot in changes('overlays', '060e0000:16,060bda30:4,060bd9f6:1', LAST_FRAME):
            stage = signatures.get(bytes.fromhex(signature))
            if stage == len(seen) + 1:
                if stage == 2 and int(pilot, 16) != args.ship:
                    raise ValueError(f'The native game did not select pilot {args.ship}.')
                if 2 <= stage <= 6:
                    stage_scores.append(int(score, 16))
                seen.append((stage, int(field)))
        if len(seen) != 7:
            raise RuntimeError(f'Incomplete cartridge route. Stage overlays reached: {seen}')

        # The ending runs under the last boss overlay. Replay the same physical
        # inputs with scene changes as the trigger to read the final score at
        # exactly the same point as the original, before ranking or attract mode.
        scenes = []
        for field, scene, score in changes('scenes', '0608da80:1,060bda30:4', seen[6][1]):
            if int(field) >= seen[5][1] and int(scene, 16) == POSTGAME_SCENES[len(scenes)]:
                if not scenes:
                    stage_scores.append(int(score, 16))
                scenes.append(int(field))
                if len(scenes) == len(POSTGAME_SCENES):
                    break
        if len(scenes) != len(POSTGAME_SCENES):
            raise RuntimeError(f'Incomplete post-game scene sequence. Reached {scenes}')
    print(f'Completed {LAST_FRAME} fields. Overlay entry fields: {seen}. Ending to title: {scenes}')
    if len(stage_scores) != 6:
        raise ValueError(f'Missing arcade stage scores: {stage_scores}')
    print('Cumulative stage scores:', stage_scores)
    if reference_data:
        if 'stage_end_scores' in reference_data:
            print('Native minus reference in points:',
                  [score - ref for score, ref in zip(stage_scores, reference_data['stage_end_scores'], strict=True)])
        expected = reference_data['overlay_fields']
        if len(expected) != len(seen):
            raise ValueError('The reference must contain all seven overlays.')
        print('Native minus reference in refreshes (stages 1–6, post-credit demo):',
              [field - ref for (_, field), ref in zip(seen, expected)])
        print('Ending, ranking and return-to-title differences:',
              [field - ref for field, ref in zip(scenes, reference_data['postgame_fields'], strict=True)])
        if args.require_match and (stage_scores != reference_data['stage_end_scores']
                                   or [field for _, field in seen] != expected
                                   or scenes != reference_data['postgame_fields']):
            raise ValueError('Arcade stage scores or refresh timing differ from the original.')


if __name__ == '__main__':
    cli = argparse.ArgumentParser(description=__doc__)
    cmd = cli.add_subparsers(dest='mode', required=True)
    for mode, paths in [('record', ('core', 'bios', 'rom', 'directory')),
                        ('compare', ('binary', 'cartridge', 'directory')),
                        ('record-campaign', ('core', 'bios', 'rom', 'output')),
                        ('campaign', ('binary', 'cartridge')),
                        ('briefing', ('binary', 'cartridge')),
                        ('launch', ('binary', 'cartridge'))]:
        p = cmd.add_parser(mode)
        if mode in ('record-campaign', 'campaign', 'launch'):
            p.add_argument('--ship', type=int, choices=(1, 2, 3), default=1)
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
        elif mode == 'launch':
            p.add_argument('--enhanced', action='store_true', help='check Enhanced Edition with arcade sprite timing')
            p.add_argument('--skip', action='store_true', help='press the shot button during the launch animation')
        elif mode == 'briefing':
            p.add_argument('--reference', type=Path, default=Path(__file__).with_name('stv_accuracy_results.json'))
        elif mode == 'campaign':
            p.add_argument('--reference', type=Path)
            p.add_argument('--require-match', action='store_true',
                           help='fail if a stage score, overlay entry or post-game scene differs')
        elif mode == 'compare':
            p.add_argument('--enhanced', action='store_true', help='run the Enhanced Edition with original sprite timing')
            result_mode = p.add_mutually_exclusive_group()
            result_mode.add_argument('--report-only', action='store_true')
            result_mode.add_argument('--check-baseline', action='store_const',
                                     const=Path(__file__).with_name('stv-short-replay.json'),
                                     help='check the current short-replay limits')
            result_mode.add_argument('--check-against', dest='check_baseline', type=Path, metavar='FILE',
                                     help='check limits from another short-replay baseline')
    args = cli.parse_args()
    if args.mode == 'record':
        record(args)
    elif args.mode == 'record-campaign':
        record_campaign(args)
    elif args.mode == 'briefing':
        briefing(args)
    elif args.mode == 'launch':
        launch(args)
    elif args.mode == 'campaign':
        campaign(args)
    elif compare(args) and not args.report_only:
        sys.exit(1)
