"""Run every stock-ship campaign on the original button schedule and check its scores."""
import argparse
from concurrent.futures import ProcessPoolExecutor
import csv
import gzip
import hashlib
import json
from functools import partial
from pathlib import Path
from tempfile import TemporaryDirectory

import saturn_refresh_replay
import stv_score_replay
from behavior import STAGES


def sha256(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def stage_scores(number, original, native, original_updates, native_updates, matched,
                 score_difference, refresh_difference, original_seed, native_seed):
    return dict(stage=number, original=original, native=native, original_updates=original_updates,
                native_updates=native_updates, matched_updates=matched,
                first_score_difference=score_difference, first_refresh_difference=refresh_difference,
                original_seed_at_first_update=original_seed, native_seed_at_first_update=native_seed,
                exact=native == original and matched == original_updates == native_updates)


def difference(sample, native, original):
    if sample is None:
        return None
    return dict(tick=sample['tick'], native=sample[native], original=sample[original])


def saturn_scores(replay):
    stages = []
    for number, name in enumerate(STAGES, 1):
        row = replay['stages'][name]
        stages.append(stage_scores(number, row['reference_stage_end_score'], row['stage_end_score'],
                                   row['reference_last_update'], row['last_update'], row['score_updates_matched'],
                                   difference(row['first_score_difference'], 'native', 'reference'),
                                   difference(row['first_refresh_difference'], 'native', 'reference'),
                                   row['reference_seed_at_first_update'], row['native_seed_at_first_update']))
    return stages


def stv_scores(replay):
    return [stage_scores(row['stage'], row['reference_clear_score'], row['clear_score'], row['reference_updates'],
                         row['paired'] + row['extra'], row['paired'] - row['differences'].get('score', 0),
                         row['first_differences'].get('score'),
                         difference(row['first_refresh_difference'], 'native_field', 'original_field'),
                         row['reference_seed'], row['native_first_update_seed']) for row in replay['stages']]


def saturn_ending(recording, replay):
    # record() stops before writing the first field of the ending overlay.
    # The final recorded field can be several refreshes after the last gameplay update.
    with gzip.open(recording, 'rt', newline='') as source:
        reader = csv.reader(source)
        columns = next(reader)
        last = None
        for last in reader:
            pass
    if not last or last[columns.index('stage')] != STAGES[-1]:
        raise ValueError('Missing final Saturn stage in the original recording.')
    return dict(original_refresh=int(last[columns.index('field')]) + 1, native_refresh=replay['ending_refresh'],
                original_score=int(last[columns.index('score')]), native_score=replay['score_before_ending'])


def refreshes_matched(stages, ending):
    return (len(stages) == 6 and ending['original_refresh'] == ending['native_refresh'] and
            all(stage['first_refresh_difference'] is None and
                stage['original_updates'] == stage['native_updates'] for stage in stages))


def run_route(task, *, steady_fire=False):
    edition, ship, alternate, binary, media, recording = task
    if edition == 'Saturn':
        replay = saturn_refresh_replay.compare(binary, media, recording, ship, alternate, steady_fire=steady_fire)
        stages = saturn_scores(replay)
        ending = saturn_ending(recording, replay)
    else:
        with TemporaryDirectory() as temp:
            output = Path(temp) / 'replay.json'
            stv_score_replay.compare(argparse.Namespace(binary=binary, cartridge=media, reference=recording,
                                                       ship=ship, fixed_refresh=True, steady_fire=steady_fire,
                                                       out=output, video_out=None))
            replay = json.loads(output.read_text())
        stages = stv_scores(replay)
        clear = replay['stages'][-1]
        ending = dict(original_refresh=clear['reference_clear_field'], native_refresh=clear['clear_field'],
                      original_score=clear['reference_clear_score'], native_score=clear['clear_score'])
    final_matched = ending['native_score'] == ending['original_score']
    weapons = 'alternate' if alternate else 'primary'
    return dict(edition=edition, ship=ship, weapons='steady fire' if steady_fire else weapons,
                recording_sha256=sha256(recording), stages=stages,
                ending=ending, final_score_matched=final_matched,
                all_refreshes_matched=refreshes_matched(stages, ending),
                all_scores_matched=final_matched and len(stages) == 6 and all(row['exact'] for row in stages))


def main():
    cli = argparse.ArgumentParser(description=__doc__)
    for name in ('saturn_binary', 'cue', 'saturn_recordings', 'stv_binary', 'cartridge', 'stv_recordings'):
        cli.add_argument(name, type=lambda path: Path(path).resolve(strict=True))
    cli.add_argument('output', type=Path)
    cli.add_argument('--jobs', type=int, default=3)
    cli.add_argument('--steady-fire', action='store_true',
                     help='check the two stationary S.O.Q.-004 recordings with A held throughout combat')
    cli.add_argument('--require-matching-refreshes', action='store_true',
                     help='also fail if a gameplay update or the ending occurs on a different refresh')
    args = cli.parse_args()
    if args.jobs < 1:
        cli.error('--jobs must be positive')
    if args.steady_fire:
        tasks = [('Saturn', 1, False, args.saturn_binary, args.cue, args.saturn_recordings / 'steady-saturn-original.csv.gz'),
                 ('ST-V', 1, False, args.stv_binary, args.cartridge, args.stv_recordings / 'steady-stv-original.csv.gz')]
    else:
        tasks = []
        for alternate in (False, True):
            for ship in (1, 2, 3):
                name = f'{"alt-disc" if alternate else "with-rank"}-{ship}.csv.gz'
                tasks.append(('Saturn', ship, alternate, args.saturn_binary, args.cue, args.saturn_recordings / name))
        for ship in (1, 2, 3):
            name = 'arcade-campaign-ref.csv.gz' if ship == 1 else f'cabinet-original-{ship}.csv.gz'
            tasks.append(('ST-V', ship, True, args.stv_binary, args.cartridge, args.stv_recordings / name))
    for *_, recording in tasks:
        if not recording.is_file():
            cli.error(f'Missing reference recording {recording}')
    binaries = {'Saturn': args.saturn_binary, 'ST-V': args.stv_binary}
    hashes = {edition: sha256(path) for edition, path in binaries.items()}
    with ProcessPoolExecutor(max_workers=args.jobs) as pool:
        routes = list(pool.map(partial(run_route, steady_fire=args.steady_fire), tasks))
    if any(sha256(path) != hashes[edition] for edition, path in binaries.items()):
        raise RuntimeError('A game binary changed during the campaign runs.')
    exact = all(route['all_scores_matched'] for route in routes)
    on_time = all(route['all_refreshes_matched'] for route in routes)
    report = dict(controller_schedule='original_refresh', stage_seeds='natural', spare_lives_held=3,
                  saturn_clock=saturn_refresh_replay.POWER_ON_CLOCK,
                  binary_sha256=hashes,
                  all_scores_matched=exact, all_refreshes_matched=on_time, routes=routes)
    args.output.write_text(json.dumps(report, indent=2) + '\n')
    for route in routes:
        ending = route['ending']
        drift = ending['native_refresh'] - ending['original_refresh']
        print(f"{route['edition']} ship {route['ship']} {route['weapons']} finished at "
              f"{ending['native_score']:,} (original {ending['original_score']:,}), "
              f"ending refresh difference {drift:+,}.")
    return 0 if exact and (on_time or not args.require_matching_refreshes) else 1


if __name__ == '__main__':
    raise SystemExit(main())
