"""Run every stock-ship campaign on the original button schedule and check its scores."""
import argparse
from concurrent.futures import ProcessPoolExecutor
import hashlib
import json
from pathlib import Path
from tempfile import TemporaryDirectory

import saturn_refresh_replay
import stv_score_replay
from behavior import STAGES


def sha256(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def stage_scores(original, native, original_updates, native_updates, matched, first_difference):
    return dict(original=original, native=native, original_updates=original_updates,
                native_updates=native_updates, matched_updates=matched,
                first_score_difference=first_difference,
                exact=native == original and matched == original_updates == native_updates)


def run_route(task):
    edition, ship, alternate, binary, media, recording = task
    if edition == 'Saturn':
        replay = saturn_refresh_replay.compare(binary, media, recording, ship, alternate)
        stages = [stage_scores(row['reference_stage_end_score'], row['stage_end_score'],
                               row['reference_last_update'], row['last_update'], row['score_updates_matched'],
                               row['first_score_difference']) for row in (replay['stages'][name] for name in STAGES)]
    else:
        with TemporaryDirectory() as temp:
            output = Path(temp) / 'replay.json'
            stv_score_replay.compare(argparse.Namespace(binary=binary, cartridge=media, reference=recording,
                                                       ship=ship, fixed_refresh=True, out=output, video_out=None))
            replay = json.loads(output.read_text())
        stages = [stage_scores(row['reference_clear_score'], row['clear_score'], row['reference_updates'],
                               row['paired'] + row['extra'], row['paired'] - row['differences'].get('score', 0),
                               row['first_differences'].get('score')) for row in replay['stages']]
    return dict(edition=edition, ship=ship, weapons='alternate' if alternate else 'primary',
                recording_sha256=sha256(recording), stages=stages,
                final_score_matched=stages[-1]['native'] == stages[-1]['original'],
                all_scores_matched=len(stages) == 6 and all(row['exact'] for row in stages))


def main():
    cli = argparse.ArgumentParser(description=__doc__)
    for name in ('saturn_binary', 'cue', 'saturn_recordings', 'stv_binary', 'cartridge', 'stv_recordings'):
        cli.add_argument(name, type=lambda path: Path(path).resolve(strict=True))
    cli.add_argument('output', type=Path)
    cli.add_argument('--jobs', type=int, default=3)
    args = cli.parse_args()
    if args.jobs < 1:
        cli.error('--jobs must be positive')
    tasks = []
    for alternate in (False, True):
        for ship in (1, 2, 3):
            name = f'{"alt-disc" if alternate else "with-rank"}-{ship}.csv.gz'
            tasks.append(('Saturn', ship, alternate, args.saturn_binary, args.cue, args.saturn_recordings / name))
    for ship in (1, 2, 3):
        name = 'arcade-campaign-ref.csv.gz' if ship == 1 else f'cabinet-original-{ship}.csv.gz'
        tasks.append(('ST-V', ship, False, args.stv_binary, args.cartridge, args.stv_recordings / name))
    for *_, recording in tasks:
        if not recording.is_file():
            cli.error(f'Missing reference recording {recording}')
    binaries = {'Saturn': args.saturn_binary, 'ST-V': args.stv_binary}
    hashes = {edition: sha256(path) for edition, path in binaries.items()}
    with ProcessPoolExecutor(max_workers=args.jobs) as pool:
        routes = list(pool.map(run_route, tasks))
    if any(sha256(path) != hashes[edition] for edition, path in binaries.items()):
        raise RuntimeError('A game binary changed during the campaign runs.')
    exact = all(route['all_scores_matched'] for route in routes)
    report = dict(controller_schedule='original_refresh', stage_seeds='natural', spare_lives_held=3,
                  saturn_clock=saturn_refresh_replay.POWER_ON_CLOCK,
                  binary_sha256=hashes,
                  all_scores_matched=exact, routes=routes)
    args.output.write_text(json.dumps(report, indent=2) + '\n')
    for route in routes:
        last = route['stages'][-1]
        print(f"{route['edition']} ship {route['ship']} {route['weapons']} finished at "
              f"{last['native']:,} (original {last['original']:,}).")
    return 0 if exact else 1


if __name__ == '__main__':
    raise SystemExit(main())
