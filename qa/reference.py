"""Compare cold boots of the Rev A disc and the native port, field by field at selected checkpoints."""
import argparse
import json
from pathlib import Path
import sys
import tempfile

from PIL import Image, ImageChops, ImageStat
from check import NATIVE_STAGE_ENTRY, PILOT_FIELDS, RECORDED_STAGE_ENTRY, STAGE_FIELDS, replay_field

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'vendor' / 'saturn-recomp' / 'src'))
from saturnrecomp.reference import Core, OPTIONS, presses

# The full BIOS and drive add different delays to the title, menu and stage loads.
SATURN_STAGE_ENTRY = 4412
CAPTURES = {952: 300, 2816: 1700,
            **{n + 1349: n for n in PILOT_FIELDS},
            **{replay_field(n, NATIVE_STAGE_ENTRY, SATURN_STAGE_ENTRY): n for n in STAGE_FIELDS}}
INTRO = '2100:START,2110:,2800:START,2810:,3120:START,3130:,3430:A,3440:,3660:A,3670:,3900:A,3910:'


def compare(core_file, bios, cue, shots, all_fields=False):
    captures = dict(CAPTURES)
    if all_fields:
        captures.update({replay_field(n, NATIVE_STAGE_ENTRY, SATURN_STAGE_ENTRY): n
                         for n in range(STAGE_FIELDS[0], STAGE_FIELDS[-1] + 1)})
    inputs = presses(INTRO)
    route = presses(Path(__file__).with_name('stage1.input').read_text().strip())
    # libretro receives pad changes before running a field. The native script
    # applies them at the VBlank boundary within its iteration.
    inputs.update({replay_field(n, RECORDED_STAGE_ENTRY, SATURN_STAGE_ENTRY) + 1: buttons
                   for n, buttons in route.items() if n >= RECORDED_STAGE_ENTRY})
    differences = {}
    changed = pixels = 0
    worst = (0, None)
    with tempfile.TemporaryDirectory() as temp:
        # At stage entry the game reads 12:00:38 on both machines. Account for
        # the reference BIOS, drive and menu time in its battery clock at boot.
        (Path(temp) / (cue.stem + '.smpc')).write_bytes(bytes.fromhex('01 19 97 21 28 11 59 33 00 00 00 00'))
        options = dict(OPTIONS, beetle_saturn_autortc='disabled')
        core = Core(str(core_file), str(bios), str(cue), options=options, save_dir=temp)
        try:
            for field in range(1, max(captures) + 1):
                for port, buttons in inputs.get(field, []):
                    core.pads[port] = buttons
                core.run()
                if field == 4410 and core.read32(0x0607AD6C) != 0x28120038:
                    raise RuntimeError('Stage 1 did not use the expected Saturn clock seed.')
                if field in (SATURN_STAGE_ENTRY - 1, SATURN_STAGE_ENTRY):
                    if core.read32(0x060C552C) != field - SATURN_STAGE_ENTRY + 1:
                        raise RuntimeError('The first Saturn combat update moved relative to the recording.')
                if field not in captures:
                    continue
                native_field = captures[field]
                with Image.open(shots / f'shot-{native_field}.png') as png:
                    expected_size = (352, 448 if native_field == 1700 else 224)
                    if png.size != expected_size:
                        raise RuntimeError(f'Native field {native_field} is {png.size}, expected {expected_size}.')
                    native = png.convert('RGB')
                frame = core.frame
                image = Image.frombytes('RGB', (frame.width, frame.height), frame.rgb)
                x, y = (image.width - native.width) // 2, (image.height - native.height) // 2
                if x < 0 or y < 0:
                    raise RuntimeError(f'Native field {native_field} exceeds the reference picture.')
                delta = ImageChops.difference(image.crop((x, y, x + native.width, y + native.height)), native)
                red, green, blue = delta.split()
                matched = ImageChops.lighter(ImageChops.lighter(red, green), blue).histogram()[0]
                total = native.width * native.height
                different = total - matched
                if different:
                    differences[native_field] = different
                pixels += total
                changed += different
                if different > worst[0]:
                    worst = different, native_field
                if field not in CAPTURES:
                    continue
                mean = sum(ImageStat.Stat(delta).mean) / 3
                print(f'Native {native_field:4} / Saturn {field:4}   {total - matched:5}/{total} pixels differ   '
                      f'mean RGB error {mean:.4f}/255', flush=True)
        finally:
            core.close()
    print(f'{len(captures) - len(differences)}/{len(captures)} fields match every visible pixel. '
          f'{pixels - changed:,}/{pixels:,} visible pixels match ({1 - changed / pixels:.6%}).')
    if worst[0]:
        print(f'Largest difference: {worst[0]} pixels on native field {worst[1]}.')
    return differences


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    for field in ('core', 'bios_directory', 'cue', 'native_captures'):
        parser.add_argument(field, type=Path)
    parser.add_argument('--all-fields', action='store_true', help='compare all Stage 1 captures made by qa/check.py --all-fields')
    mode = parser.add_mutually_exclusive_group()
    mode.add_argument('--check-baseline', action='store_true', help='fail if any field gains differing pixels')
    mode.add_argument('--report-only', action='store_true', help='print differences without failing the pixel comparison')
    args = parser.parse_args()
    differences = compare(*(p.resolve() for p in (args.core, args.bios_directory, args.cue, args.native_captures)), all_fields=args.all_fields)
    if args.check_baseline:
        limits = json.loads(Path(__file__).with_name('reference-differences.json').read_text())
        for field, count in differences.items():
            recorded = replay_field(field, NATIVE_STAGE_ENTRY, RECORDED_STAGE_ENTRY)
            limit = limits.get(str(recorded), 0)
            if count > limit:
                sys.exit(f'Native field {field} exceeds its pixel difference limit ({count} > {limit}).')
        print('All compared fields meet or improve their original-disc baseline.')
    elif differences and not args.report_only:
        sys.exit(1)
