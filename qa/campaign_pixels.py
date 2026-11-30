"""Compare the Saturn viewport at matched game updates during a full campaign replay."""
import argparse
import json
from pathlib import Path

from PIL import Image, ImageChops
from behavior import STAGES, compare
from campaign_video_trace import reference


def selected(tick):
    return tick == 1 or tick % 120 == 0 or tick in (1918, 1919, 3436, 3437, 12749, 12750, 12839, 15711, 15712)


def record(args):
    def save(stage, tick, field, width, height, rgb):
        Image.frombytes('RGB', (width, height), rgb).save(args.out / f'{stage}-{tick}.png', compress_level=1)

    if any(args.out.glob('STG_*.png')):
        raise ValueError('Choose an empty capture directory for this replay.')
    reference(args, save, lambda stage, tick: selected(tick))


def inspect(args):
    results = {}
    used = set()

    def sample(stage, tick, run):
        if not selected(tick):
            return
        path = args.out / f'{stage}-{tick}.png'
        if not path.is_file():
            raise ValueError(f'Missing reference frame at {stage} update {tick}')
        with Image.open(path) as image:
            frame = run.frame()
            if (frame.width, frame.height) != image.size:
                raise ValueError(f'Different screen dimensions at {stage} {tick}')
            native = Image.frombytes('RGB', image.size, frame.rgb)
            delta = ImageChops.difference(native, image)
        r, g, b = delta.split()
        n = frame.width * frame.height - ImageChops.lighter(ImageChops.lighter(r, g), b).histogram()[0]
        results.setdefault(stage, {})[tick] = n
        used.add(path.name)
        if n and not (args.out / f'example-{stage}.png').exists():
            native.save(args.out / f'example-{stage}.png')

    compare(args.binary, args.cue, args.trace, args.ship, args.out / 'behavior.json', sample=sample)
    remaining = {p.name for p in args.out.glob('STG_*.png')} - used
    if set(results) != set(STAGES):
        raise RuntimeError('Native capture did not reach every combat stage')
    (args.out / 'pixels.json').write_text(json.dumps(dict(differing_pixels=results, missing_native=sorted(remaining))) + '\n')
    return bool(remaining) or any(any(stage.values()) for stage in results.values())


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    sub = parser.add_subparsers(dest='mode', required=True)
    for mode in ('record', 'compare'):
        p = sub.add_parser(mode)
        for name in (('core', 'bios') if mode == 'record' else ('binary',)) + ('cue', 'trace', 'out'):
            p.add_argument(name, type=lambda s: Path(s).resolve())
        p.add_argument('ship', type=int, choices=(1, 2, 3))
        if mode == 'record':
            p.add_argument('--alternate-weapons', action='store_true')
        else:
            p.add_argument('--report-only', action='store_true', help='write pixel differences without a failing exit status')
    args = parser.parse_args()
    args.out.mkdir(parents=True, exist_ok=True)
    if args.mode == 'record':
        record(args)
    else:
        different = inspect(args)
        raise SystemExit(int(different and not args.report_only))
