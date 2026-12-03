"""Extract individual P1 score awards from a normal JUET desktop replay's read-only diagnostics."""
import argparse
import csv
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


def main():
    cli = argparse.ArgumentParser(description=__doc__)
    cli.add_argument('log', type=Path, help='combined desktop output with --watch 060bda30:060bda33')
    cli.add_argument('trace', type=Path, help='field-end progress file with scene, score, stage, update and ships')
    cli.add_argument('output', type=Path)
    args = cli.parse_args()
    if args.output.resolve() in (args.log.resolve(), args.trace.resolve()):
        cli.error('Choose an output separate from the replay log and field-end trace.')
    with args.log.open() as log, args.trace.open() as trace:
        # Validate against every field-end balance before writing the result.
        rows = list(awards(log, trace))
    with args.output.open('w', newline='') as f:
        writer = csv.writer(f)
        writer.writerow(('refresh', 'delta', 'score'))
        writer.writerows(rows)


if __name__ == '__main__':
    main()
