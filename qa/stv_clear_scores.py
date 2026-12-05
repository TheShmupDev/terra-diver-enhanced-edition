"""Compare recorded credits with JUET at each score award, stage exit and selected picture."""
import argparse
import csv
import gzip
import hashlib
import json
from functools import lru_cache
from pathlib import Path
from tempfile import TemporaryDirectory

from stv_award_writes import awards, compare_awards
from stv_player_score import Pilot, SESSION_PROBES, native_credit


FIXTURES = Path(__file__).resolve().parent / 'stock-score-replays'


@lru_cache(maxsize=None)
def reference_pictures(ledgers, refreshes):
    wanted = set(refreshes)
    pictures = {}
    for name in ledgers:
        with gzip.open(FIXTURES / name, 'rt', newline='') as stream:
            for row in csv.DictReader(stream):
                refresh = int(row['refresh'])
                if refresh in wanted:
                    pictures[refresh] = (int(row['width']), int(row['height']), row['sha256'])
    if pictures.keys() != wanted:
        raise ValueError(f'Missing JUET pictures at refreshes {sorted(wanted - pictures.keys())}.')
    return pictures


def compare_refreshes(trace, case, *, player_state=False):
    names = ('scene', 'score', 'stage', 'tick', 'ships')
    if player_state:
        names += (*Pilot._fields, *SESSION_PROBES)
    compared = 0
    different = 0
    first_difference = None
    refresh = 0
    for name in case['picture_ledgers']:
        with gzip.open(FIXTURES / name, 'rt', newline='') as ledger:
            for row in csv.DictReader(ledger):
                refresh += 1
                fields = trace.readline().split()
                if (len(fields) != len(names) + 1 or int(fields[0]) != refresh
                        or int(row['refresh']) != refresh):
                    raise ValueError(f'Incomplete or out-of-order comparison at refresh {refresh}.')
                if refresh < case['first_play']:
                    continue
                compared += 1
                keys = names if refresh <= case['ending_refresh'] else names[:2]
                differences = {}
                for key, field in zip(keys, fields[1:]):
                    original, desktop = int(row[key]), int(field, 16)
                    if original != desktop:
                        differences[key] = dict(original=original, desktop=desktop)
                if differences:
                    different += 1
                    if first_difference is None:
                        first_difference = dict(refresh=refresh, fields=differences)
    if refresh != case['reference_credits_exit_refresh'] or trace.readline():
        raise ValueError('Field comparison did not end on the expected credits exit.')
    return dict(compared=compared, differing_refreshes=different, first_difference=first_difference)


def picture_signature(path):
    from PIL import Image

    with Image.open(path) as image:
        return (*image.size, hashlib.sha256(image.convert('RGB').tobytes()).hexdigest())


def meets_state_baseline(timing, known_rng_sample):
    if not timing['differing_refreshes']:
        return True
    if known_rng_sample is None or timing['differing_refreshes'] != 1:
        return False
    expected_rng = dict(original=known_rng_sample['original'], desktop=known_rng_sample['desktop'])
    return timing['first_difference'] == dict(refresh=known_rng_sample['refresh'], fields=dict(rng=expected_rng))


def check_credit(binary, cartridge, case, edition):
    replay = FIXTURES / case['recording']
    tape = replay.read_bytes()
    if hashlib.sha256(tape).hexdigest() != case['recording_sha256']:
        raise ValueError(f'Controller recording checksum differs for {replay.name}.')
    ledger = FIXTURES / case['award_ledger']
    if hashlib.sha256(ledger.read_bytes()).hexdigest() != case['award_ledger_sha256']:
        raise ValueError(f'Original award ledger checksum differs for {replay.name}.')
    with gzip.open(ledger, 'rt', newline='') as f:
        original = [tuple(int(row[k]) for k in ('refresh', 'delta', 'score')) for row in csv.DictReader(f)]
    if len(original) != case['awards'] or original[-1][2] != case['ending_score']:
        raise ValueError(f'Original awards disagree with the recorded ending for {replay.name}.')

    with TemporaryDirectory() as tmp:
        folder = Path(tmp)
        log = folder / 'score.log'
        fields = int.from_bytes(tape[6:10], 'little')
        pictures = {}
        if case.get('picture_ledgers'):
            refreshes = [stage[1] for stage in case['stage_exits']]
            refreshes.extend((case['ending_refresh'], case['reference_credits_exit_refresh']))
            refreshes.extend(case.get('picture_refreshes', ()))
            pictures = reference_pictures(tuple(case['picture_ledgers']), tuple(refreshes))
        credit = native_credit(binary, cartridge, replay, fields, folder,
                               enhanced=edition == 'enhanced', award_log=log, picture_fields=pictures,
                               trace_player_state=bool(case.get('picture_ledgers')))
        different = [refresh for refresh, expected in pictures.items()
                     if picture_signature(folder / f'shot-{refresh}.png') != expected]
        timing = None
        if case.get('picture_ledgers'):
            with (folder / 'credit.trace').open() as trace:
                timing = compare_refreshes(trace, case, player_state=True)
        with log.open() as stores, (folder / 'credit.trace').open() as trace:
            comparison = compare_awards(original, list(awards(stores, trace)))

    exits = [list(stage) for stage in credit.stage_exits.values()]
    expected_exit = case.get('reference_credits_exit_refresh')
    passed = (credit.outcome == case.get('expected_outcome', 'stage 6 cleared')
              and credit.ending_refresh == case['ending_refresh']
              and (expected_exit is None or credit.credits_exit_refresh == expected_exit)
              and (timing is None or meets_state_baseline(timing, case.get('known_rng_sample')))
              and not different
              and credit.score == case['ending_score'] and exits == case['stage_exits']
              and comparison['first_difference'] is None)
    result = dict(recording=replay.name, edition=edition, passed=passed, outcome=credit.outcome,
                  ending_score=credit.score, ending_refresh=credit.ending_refresh,
                  credits_exit_refresh=credit.credits_exit_refresh, stage_exits=exits, awards=comparison)
    if timing is not None:
        result['refresh_timing'] = timing
    if pictures:
        result['pictures'] = dict(compared=len(pictures), differing_refreshes=different)
    return result


def main():
    manifest = json.loads((FIXTURES / 'gameplay-clear-results.json').read_text())
    cases = manifest['score_runs'] + manifest.get('game_over_controls', [])
    cli = argparse.ArgumentParser(description=__doc__)
    cli.add_argument('binary', type=lambda path: Path(path).resolve(strict=True))
    cli.add_argument('cartridge', type=lambda path: Path(path).resolve(strict=True))
    cli.add_argument('--recording', choices=[c['recording'] for c in cases], action='append',
                     help='run only this recording (repeatable)')
    cli.add_argument('--edition', choices=('stv', 'enhanced'), help='run only this edition')
    args = cli.parse_args()
    passed = True
    for case in cases:
        if args.recording and case['recording'] not in args.recording:
            continue
        for edition in ([args.edition] if args.edition else ['stv', 'enhanced']):
            report = check_credit(args.binary, args.cartridge, case, edition)
            print(json.dumps(report), flush=True)
            passed &= report['passed']
    return int(not passed)


if __name__ == '__main__':
    raise SystemExit(main())
