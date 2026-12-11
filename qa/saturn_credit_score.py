"""Replay a normal-lives Saturn controller trace and audit the score at each original refresh."""
import argparse
import csv
import gzip
import json
from pathlib import Path
from tempfile import TemporaryDirectory

from behavior import BUTTONS, STAGES, credit_reset, native_replay_args, signatures
from saturn_refresh_replay import POWER_ON_CLOCK
from saturnrecomp import agent


def compare(binary, cue, reference, ship):
    overlays = signatures()
    with gzip.open(reference, 'rt', newline='') as trace, TemporaryDirectory() as work:
        rows = csv.DictReader(trace)
        if 'controller' not in (rows.fieldnames or ()):
            raise ValueError('Record the original credit with behavior.py record --unassisted.')
        first = next((row for row in rows if row['stage'] == STAGES[0] and int(row['tick']) == 1), None)
        if first is None or int(first['ship']) != ship:
            raise ValueError('The recording must include the selected pilot’s first Stage 1 update.')
        args = native_replay_args(cue, ship, clock=POWER_ON_CLOCK)
        with agent.start(str(binary), args, work) as game:
            game._ask('sample-phase field-end')
            game.step(3200 - game.vblank)
            while game.vblank < 10000:
                if overlays.get(game.read(0x060E0000, 32)) == STAGES[0] and game.read32(0x060C552C) == 1:
                    break
                game.step()
            else:
                raise ValueError('The native game did not start Stage 1.')
            offset = int(first['field']) - game.vblank
            if game.read(0x060C5576, 1)[0] != ship:
                raise ValueError('The native game selected a different pilot.')
            first_differences = {}
            mismatch_counts = {}
            awards = fields = 0
            previous_score = 0
            applied_pad = None
            row = first
            while True:
                original_field = int(row['field'])
                if original_field != game.vblank + offset:
                    raise ValueError(f'Missing or repeated original refresh near {original_field}.')
                stats = game.read(0x060C5520, 0xA0)
                tick = int.from_bytes(stats[0x0C:0x10], 'big')
                score = int.from_bytes(stats[0x94:0x98], 'big')
                values = dict(tick=tick, score=score, pad=int.from_bytes(stats[0x80:0x82], 'big'),
                              lives=stats[0x8C], bombs=stats[0x8E], rng=game.read32(0x0607AD6C))
                for key, native in values.items():
                    original = int(row[key])
                    if original != native:
                        mismatch_counts[key] = mismatch_counts.get(key, 0) + 1
                        first_differences.setdefault(key, dict(refresh=original_field, original=original, native=native))
                fields += 1
                original_score = int(row['score'])
                awards += original_score != previous_score
                previous_score = original_score
                row = next(rows, None)
                if row is None:
                    break
                pad = int(row['controller'])
                if pad != applied_pad:
                    game.pad('+'.join(name for bit, name in BUTTONS if pad & bit))
                    applied_pad = pad
                game.step()
            # The original recorder stops before the first ending or new-credit sample.
            game.step()
            overlay = overlays.get(game.read(0x060E0000, 32))
            ended = overlay == 'STG_E' or credit_reset(tick, stats[0x8C], game.read(0x060C5520, 0xA0))
            return dict(ship=ship, stage_one_refresh_offset=offset, compared_refreshes=fields,
                        original_last_refresh=original_field, original_score_changes=awards,
                        original_score=original_score, native_score=score, native_credit_ended=bool(ended),
                        first_differences=first_differences, differing_refreshes=mismatch_counts)


if __name__ == '__main__':
    cli = argparse.ArgumentParser(description=__doc__)
    for name in ('binary', 'cue', 'reference', 'output'):
        cli.add_argument(name, type=Path)
    cli.add_argument('--ship', required=True, type=int, choices=(1, 2, 3))
    cli.add_argument('--require-score-match', action='store_true',
                     help='require the credit endpoint, scores, controls, stock and gameplay ticks to match')
    cli.add_argument('--require-match', action='store_true',
                     help='also require the random state to match on every refresh')
    args = cli.parse_args()
    report = compare(args.binary.resolve(), args.cue.resolve(), args.reference, args.ship)
    result = json.dumps(report, indent=2)
    print(result)
    args.output.write_text(result + '\n')
    if (args.require_match or args.require_score_match) and (
            not report['native_credit_ended'] or
            any(args.require_match or key != 'rng' for key in report['first_differences'])):
        raise SystemExit('The Saturn credit differs on its original refresh schedule.')
