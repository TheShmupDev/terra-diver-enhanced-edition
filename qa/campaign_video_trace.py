"""Hash each original and native combat frame at the first refresh showing a game update."""
import argparse
import csv
import gzip
import hashlib
import json
import os
import tempfile
from pathlib import Path

from behavior import (Core, INTRO, MENU, OPTIONS, STAGES, campaign_input, compare,
                      presses, reference_stages, signatures)
from PIL import Image
from saturnrecomp.reference import PIXEL_XRGB8888


def picture(core):
    raw, width, rows, pitch, fmt = core._raw
    height = 448 if rows > 288 else 224
    if fmt == PIXEL_XRGB8888:
        full = Image.frombytes('RGB', (width, rows), raw, 'raw', 'BGRX', pitch)
    else:
        full = Image.frombytes('RGB', (width, rows), core.frame.rgb)
    if width < 352 or rows < height:
        raise ValueError(f'Unexpected Saturn frame dimensions {full.size}')
    left, top = (width - 352) // 2, (rows - height) // 2
    return full.crop((left, top, left + 352, top + height))


def expected_updates(trace):
    for stage, _, samples, _, _ in reference_stages(trace):
        for tick, row in samples.items():
            yield row[0], stage, tick, row[8]


def reference(args, frame, select=lambda stage, tick: True):
    expected = iter(expected_updates(args.trace))
    sample = next(expected)
    stages = signatures()
    intro = presses(INTRO + (',' + MENU[args.ship] if MENU[args.ship] else ''))
    route = presses(campaign_input(args.alternate_weapons))
    with tempfile.TemporaryDirectory() as saves:
        (Path(saves) / (args.cue.stem + '.smpc')).write_bytes(bytes.fromhex('01 19 97 21 28 11 59 33 00 00 00 00'))
        core = Core(str(args.core), str(args.bios), str(args.cue),
                    options=dict(OPTIONS, beetle_saturn_autortc='disabled'), save_dir=saves)
        try:
            active = None
            for field in range(1, 160001):
                for port, buttons in (intro.get(field, ()) if field < 4871 else route.get(field - 1891, ())):
                    core.pads[port] = buttons
                if field >= 4870:
                    core.write(0x060C55AC, b'\x03')
                core.run()
                core.audio.clear()
                if field < sample[0]:
                    continue
                _, stage, tick, score = sample
                if active != stage:
                    if stages.get(core.read(0x060E0000, 32)) != stage:
                        raise ValueError(f'Wrong overlay at reference field {field}')
                    active = stage
                    print(stage, field, flush=True)
                if (field != sample[0] or core.read32(0x060C552C) != tick
                        or core.read32(0x060C55B4) != score):
                    raise ValueError(f'Original playback diverged at {stage} update {tick}')
                if select(stage, tick):
                    im = picture(core)
                    frame(stage, tick, field, im.width, im.height, im.tobytes())
                sample = next(expected, None)
                if sample is None:
                    return
        finally:
            core.close()
    raise RuntimeError('Original replay did not finish')


def capture(args):
    args.out.parent.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(dir=args.out.parent) as tmp:
        path = Path(tmp) / 'frames.csv.gz'
        with gzip.open(path, 'wt', newline='', compresslevel=1) as stream:
            writer = csv.writer(stream)
            writer.writerow(('stage', 'update', 'field', 'width', 'height', 'sha256_rgb'))

            def frame(stage, tick, field, width, height, rgb):
                writer.writerow((stage, tick, field, width, height, hashlib.sha256(rgb).hexdigest()))

            if args.mode == 'reference':
                reference(args, frame)
            else:
                def sample(stage, tick, run):
                    im = run.frame()
                    frame(stage, tick, run.vblank, im.width, im.height, im.rgb)

                compare(args.binary, args.cue, args.trace, args.ship, args.behavior, sample=sample)
        os.replace(path, args.out)


def read_trace(path):
    stages = {s: {} for s in STAGES}
    stage_fields = {s: {} for s in STAGES}
    with gzip.open(path, 'rt', newline='') as file:
        for row in csv.DictReader(file):
            group = stages[row['stage']]
            tick = int(row['update'])
            width, height = int(row['width']), int(row['height'])
            digest = row['sha256_rgb']
            if width != 352 or height not in (224, 448):
                raise ValueError(f'{path} has unexpected picture dimensions at update {tick}')
            if len(digest) != 64 or any(c not in '0123456789abcdef' for c in digest):
                raise ValueError(f'{path} has an invalid RGB digest at update {tick}')
            if tick in group:
                raise ValueError(f'{path} has a duplicate update {tick}')
            group[tick] = (width, height, digest)
            stage_fields[row['stage']][tick] = int(row['field'])
    return stages, stage_fields


def elapsed_fields(field, origin):
    if field is not None and origin is not None:
        return field - origin
    return None


def report(args):
    ref, reference_fields = read_trace(args.original)
    game, native_fields = read_trace(args.native)
    results = {}
    previous_stage_end = None
    for stage in STAGES:
        a, b = ref[stage], game[stage]
        if not a or set(a) != set(range(1, max(a) + 1)):
            raise ValueError(f'Incomplete original trace for {stage}')
        shared = a.keys() & b.keys()
        different = [t for t in shared if a[t] != b[t]]
        results[stage] = dict(paired=len(shared), exact=len(shared) - len(different),
                              different=len(different), first_difference=min(different, default=None),
                              matches_neighboring_update=sum(b[t] in (a.get(t - 1), a.get(t + 1)) for t in different),
                              missing_native=sorted(a.keys() - b.keys()), extra_native=sorted(b.keys() - a.keys()))
        # Boot and ship selection take different amounts of time. Align once at
        # the first playable update and retain all subsequent loads and pauses.
        timing = {}
        for name, fields in (('native', native_fields), ('reference', reference_fields)):
            stage_start = fields[stage].get(1)
            stage_end = fields[stage].get(max(a))
            origin = fields[STAGES[0]].get(1)
            timing[name] = dict(first_update_field=elapsed_fields(stage_start, origin),
                                last_update_field=elapsed_fields(stage_end, origin))
            if previous_stage_end:
                previous_stage, last_tick = previous_stage_end
                timing[name]['transition_fields'] = elapsed_fields(stage_start, fields[previous_stage].get(last_tick))
        results[stage]['pace_since_first_gameplay_update'] = timing
        previous_stage_end = stage, max(a)
    args.out.parent.mkdir(parents=True, exist_ok=True)
    args.out.write_text(json.dumps(results, indent=2) + '\n')
    return any(v['different'] or v['missing_native'] or v['extra_native'] for v in results.values())


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    sub = parser.add_subparsers(dest='mode', required=True)
    for mode, files in [('reference', ('core', 'bios', 'cue', 'trace', 'out')),
                        ('native', ('binary', 'cue', 'trace', 'behavior', 'out')),
                        ('report', ('original', 'native', 'out'))]:
        p = sub.add_parser(mode)
        for name in files:
            p.add_argument(name, type=lambda s: Path(s).resolve())
        if mode != 'report':
            p.add_argument('ship', type=int, choices=(1, 2, 3))
        if mode == 'report':
            p.add_argument('--report-only', action='store_true', help='write differences without a failing exit status')
        if mode == 'reference':
            p.add_argument('--alternate-weapons', action='store_true')
    args = parser.parse_args()
    if args.mode == 'report':
        different = report(args)
        raise SystemExit(int(different and not args.report_only))
    capture(args)
