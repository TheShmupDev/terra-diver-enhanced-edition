"""Compare complete ST-V gameplay pictures on the fixed-input campaign."""
import argparse
import csv
import gzip
import hashlib
import json
import tempfile
from pathlib import Path
from typing import NamedTuple

from campaign import LAST_FRAME
from stv_accuracy import campaign_buttons, native, reference, stage_signatures


class Picture(NamedTuple):
    field: int
    digest: str


def capture(args):
    original = args.mode == 'reference'
    signatures = stage_signatures(args.cartridge)
    buttons = {int(field): 'COIN' if keys == 'X' else keys
               for field, keys in (event.split(':', 1) for event in campaign_buttons(args.ship))}
    args.out.parent.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(dir=args.out.parent) as tmp:
        folder = Path(tmp)
        if original:
            (folder / (args.rom.stem + '.stveep')).write_bytes(args.cabinet.read_bytes())
            machine = reference(args.core, args.bios, args.rom, folder, hold_lives=True)
        else:
            # Apply the switches and read the completed picture at the same end
            # of the refresh as the cartridge recorder and the score replay.
            machine = native(args.binary, args.cartridge, folder, hold_lives=True, latch_field_end_video=True)
        output = folder / 'pictures.csv.gz'
        with machine as (step, read, pad, frame), gzip.open(output, 'wt', newline='', compresslevel=1) as stream:
            writer = csv.writer(stream)
            writer.writerow(('stage', 'tick', 'field', 'sha256'))
            active_stage = previous_tick = 0
            for field in range(1, LAST_FRAME + 1):
                # The native agent starts at field one. Libretro returns its first picture after step().
                if original:
                    step()
                if field in buttons:
                    pad(buttons[field])
                if field >= 2980:
                    stage = signatures.get(read(0x060e0000, 16))
                    tick = int.from_bytes(read(0x060bd9a8, 4), 'big')
                    playing = read(0x0608da80, 1) == b'\x06'
                    # The credits and ranking reuse the final stage overlay and
                    # keep incrementing its counter after the boss is gone.
                    if active_stage == args.last_stage and (not playing or stage != active_stage):
                        break
                    if playing and tick == 1 and stage == active_stage + 1:
                        active_stage, previous_tick = stage, 0
                        if read(0x060bd9f6, 1)[0] != args.ship:
                            raise ValueError(f'Unexpected pilot in Stage {stage}.')
                    if playing and active_stage and stage == active_stage and tick > previous_tick:
                        image = frame()
                        if image.size != (352, 224):
                            raise ValueError(f'Unexpected image dimensions at field {field}.')
                        writer.writerow((stage, tick, field, hashlib.sha256(image.tobytes()).hexdigest()))
                        previous_tick = tick
                if not original:
                    step()
            else:
                raise ValueError(f'Did not finish Stage {args.last_stage}.')
        output.replace(args.out)


def read_trace(path):
    stages = {}
    previous_field = 0
    with gzip.open(path, 'rt', newline='') as stream:
        for row in csv.DictReader(stream):
            stage_number = int(row['stage'])
            stage = stages.setdefault(stage_number, {})
            tick = int(row['tick'])
            field = int(row['field'])
            if field <= previous_field or (stage and tick <= next(reversed(stage))):
                raise ValueError(f'Out-of-order field or update in Stage {stage_number} of {path}.')
            digest = row['sha256']
            if len(digest) != 64 or any(c not in '0123456789abcdef' for c in digest):
                raise ValueError(f'Invalid picture hash in Stage {stage_number}, update {tick} of {path}.')
            stage[tick] = Picture(field, digest)
            previous_field = field
    return stages


def stage_timing(updates):
    if not updates:
        return None
    first_field = next(iter(updates.values())).field
    last_field = next(reversed(updates.values())).field
    return dict(first_field=first_field, last_field=last_field,
                elapsed_fields=last_field - first_field,
                fields_without_a_new_update=last_field - first_field + 1 - len(updates))


def compare(original, native_trace, window=None):
    expected, actual = read_trace(original), read_trace(native_trace)
    if window is not None:
        stage, first, last = window
        if not (1 <= stage <= 6 and 1 <= first <= last):
            raise ValueError('Choose a stage from 1 to 6 and a positive, inclusive update interval.')

        def select(trace):
            return {tick: picture for tick, picture in trace.get(stage, {}).items()
                    if first <= tick <= last}

        reference = select(expected)
        if len(reference) != last - first + 1:
            raise ValueError(f'The reference does not cover every update from {first} to {last} in Stage {stage}.')
        expected, actual = {stage: reference}, {stage: select(actual)}
    if not expected or expected.keys() != actual.keys():
        raise ValueError('Campaigns cover different stages or contain no pictures.')
    result = {}
    for stage, reference_images in expected.items():
        native_images = actual[stage]
        paired = reference_images.keys() & native_images.keys()
        different = sorted(tick for tick in paired if reference_images[tick].digest != native_images[tick].digest)
        different_fields = [tick for tick in paired if reference_images[tick].field != native_images[tick].field]
        first_refresh_difference = None
        if different_fields:
            tick = min(different_fields)
            first_refresh_difference = dict(tick=tick, original_field=reference_images[tick].field,
                                            native_field=native_images[tick].field)
        # Picture equality alone allows the same image one or more refreshes late.
        exact_on_time = sum(reference_images[tick] == native_images[tick] for tick in paired)
        # Compare adjacent observed updates only. An absent update is already
        # reported separately and cannot establish the length of either interval.
        interval_differences = [tick for tick in paired if tick - 1 in paired and
                                native_images[tick].field - native_images[tick - 1].field !=
                                reference_images[tick].field - reference_images[tick - 1].field]
        result[stage] = dict(paired=len(paired), exact=len(paired) - len(different),
                             exact_on_original_refresh=exact_on_time,
                             updates_on_original_refresh=len(paired) - len(different_fields),
                             first_refresh_difference=first_refresh_difference,
                             different=len(different), first_different=next(iter(different), None),
                             missing_native=len(reference_images.keys() - native_images.keys()),
                             extra_native=len(native_images.keys() - reference_images.keys()),
                             different_intervals=len(interval_differences),
                             first_different_interval=min(interval_differences, default=None),
                             reference=stage_timing(reference_images), native=stage_timing(native_images))
    return result


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    modes = parser.add_subparsers(dest='mode', required=True)
    for mode, paths in [('reference', ('core', 'bios', 'rom', 'cabinet', 'cartridge', 'out')),
                        ('native', ('binary', 'cartridge', 'out')),
                        ('report', ('original', 'native_trace'))]:
        command = modes.add_parser(mode)
        for name in paths:
            command.add_argument(name, type=lambda path: Path(path).resolve())
        if mode != 'report':
            command.add_argument('--ship', type=int, choices=(1, 2, 3), default=1)
            command.add_argument('--last-stage', type=int, choices=range(1, 7), default=6)
        else:
            command.add_argument('--window', nargs=3, type=int, metavar=('STAGE', 'FIRST', 'LAST'),
                                 help='require exact pictures on their original refreshes in this inclusive interval')
    args = parser.parse_args()
    if args.mode == 'report':
        rows = compare(args.original, args.native_trace, args.window)
        print(json.dumps(rows, indent=2))
        raise SystemExit(any(row['exact_on_original_refresh'] != row['paired'] or
                             row['missing_native'] or row['extra_native'] for row in rows.values()))
    capture(args)
