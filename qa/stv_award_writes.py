"""Extract individual P1 score awards from a normal JUET desktop replay's read-only diagnostics."""
import argparse
import csv
import gzip
from itertools import zip_longest
import json
from pathlib import Path
import re

from stv_player_score import Credit, Sample


SCORE_ADDRESS = 0x060BDA30
STORE = re.compile(r'\bstore(8|16|32) ([0-9A-Fa-f]{8}) = ([0-9A-Fa-f]+) in ')
FIELD = re.compile(r'\bprogress at VBlank (\d+)$')


def awards(log, trace):
    """Use the field-end progress markers to place all stores, including two on one refresh."""
    credit = Credit()
    score = 0
    pending = []
    last_field = 0
    for line in log:
        store = STORE.search(line)
        if store:
            bits, address, word = store.groups()
            offset = (int(address, 16) & 0xDFFFFFFF) - SCORE_ADDRESS
            if not 0 <= offset < 4:
                continue
            width = int(bits)
            shift = 32 - 8 * offset - width
            if shift < 0:
                raise ValueError('Score watch contains a store that crosses the score word.')
            mask = (1 << width) - 1
            value = (score & ~(mask << shift)) | ((int(word, 16) & mask) << shift)
            if value != score:
                pending.append((value - score, value))
                score = value
            continue

        marker = FIELD.search(line)
        if not marker:
            continue
        field = int(marker[1])
        row = next(trace, '').split()
        if field != last_field + 1 or len(row) < 6 or int(row[0]) != field:
            raise ValueError(f'Incomplete or out-of-order field-end trace at refresh {field}.')
        sample = Sample(field, *(int(word, 16) for word in row[1:6]))
        credit.observe(sample)
        if credit.ship and (credit.ending_refresh is None or field <= credit.ending_refresh):
            if score != sample.score:
                raise ValueError(f'Watched stores total {score} at refresh {field}, expected {sample.score}.')
            for delta, value in pending:
                yield field, delta, value
        else:
            score = sample.score
        pending.clear()
        last_field = field

    if next(trace, None) is not None:
        raise ValueError('Replay log ended before the field-end trace.')
    if credit.ending_refresh is None:
        raise ValueError('Trace did not reach the end of a normal solo credit.')


def compare_awards(original, native):
    """Compare by award ordinal so that two changes on one refresh stay distinct."""
    exact_prefix = 0
    first = None
    exact = 0
    for index, (a, b) in enumerate(zip_longest(original, native), 1):
        if a == b:
            exact += 1
            if first is None:
                exact_prefix += 1
        elif first is None:
            first = dict(award=index, original=a, native=b)
    return dict(original=len(original), native=len(native), exact_at_same_ordinal=exact,
                consecutive_exact=exact_prefix, first_difference=first)


def main(argv=None):
    cli = argparse.ArgumentParser(description=__doc__)
    cli.add_argument('log', type=Path, help='combined desktop output with --watch 060bda30:060bda33')
    cli.add_argument('trace', type=Path, help='field-end progress file with scene, score, stage, update and ships')
    cli.add_argument('output', type=Path)
    cli.add_argument('--reference', type=Path, help='compare to an original award CSV or CSV.GZ from the same tape')
    cli.add_argument('--require-exact-prefix', type=int, metavar='N',
                     help='pass if the first N awards match the reference in timing, amount and total')
    args = cli.parse_args(argv)
    if args.require_exact_prefix is not None and (not args.reference or args.require_exact_prefix < 1):
        cli.error('--require-exact-prefix requires --reference and a positive award count')
    if any(path and args.output.resolve() == path.resolve() for path in (args.log, args.trace, args.reference)):
        cli.error('Choose an output separate from the input files.')
    with args.log.open() as log, args.trace.open() as trace:
        # Validate against every field-end balance before writing the result.
        rows = list(awards(log, trace))
    with args.output.open('w', newline='') as f:
        writer = csv.writer(f)
        writer.writerow(('refresh', 'delta', 'score'))
        writer.writerows(rows)
    if args.reference:
        opener = gzip.open if args.reference.suffix == '.gz' else open
        with opener(args.reference, 'rt', newline='') as f:
            original = [tuple(int(row[key]) for key in ('refresh', 'delta', 'score')) for row in csv.DictReader(f)]
        report = compare_awards(original, rows)
        passed = report['first_difference'] is None
        if args.require_exact_prefix is not None:
            report['required_exact_prefix'] = args.require_exact_prefix
            passed = report['consecutive_exact'] >= args.require_exact_prefix
            report['prefix_passed'] = passed
        print(json.dumps(report, indent=2))
        return int(not passed)
    return 0


if __name__ == '__main__':
    raise SystemExit(main())
