"""Replay the recorded credits and compare their stage exits, endings and individual awards with JUET."""
import argparse
import csv
import gzip
import hashlib
import json
from pathlib import Path
from tempfile import TemporaryDirectory

from stv_award_writes import awards, compare_awards
from stv_player_score import native_credit


FIXTURES = Path(__file__).resolve().parent / 'stock-score-replays'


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
        credit = native_credit(binary, cartridge, replay, fields, folder,
                               enhanced=edition == 'enhanced', award_log=log)
        with log.open() as stores, (folder / 'credit.trace').open() as trace:
            comparison = compare_awards(original, list(awards(stores, trace)))

    exits = [list(stage) for stage in credit.stage_exits.values()]
    expected_exit = case.get('reference_credits_exit_refresh')
    passed = (credit.outcome == case.get('expected_outcome', 'stage 6 cleared')
              and credit.ending_refresh == case['ending_refresh']
              and (expected_exit is None or credit.credits_exit_refresh == expected_exit)
              and credit.score == case['ending_score'] and exits == case['stage_exits']
              and comparison['first_difference'] is None)
    return dict(recording=replay.name, edition=edition, passed=passed, outcome=credit.outcome, ending_score=credit.score,
                ending_refresh=credit.ending_refresh, credits_exit_refresh=credit.credits_exit_refresh,
                stage_exits=exits, awards=comparison)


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
