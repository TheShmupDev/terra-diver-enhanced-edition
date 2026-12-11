"""Replay a Saturn campaign on the original refresh schedule, with one alignment at Stage 1."""
import argparse
import csv
import gzip
import json
import tempfile
from hashlib import blake2b
from pathlib import Path

from behavior import (COLUMNS, STAGES, campaign_input, combat_start_field, native_replay_args,
                      reference_stages, signatures, values)
from saturnrecomp import agent

# The original BIOS takes longer to boot. With the first playable fields
# aligned, this power-on clock reproduces the second boundaries observed in
# the original Stage 1 capture. Later stages read the same free-running RTC.
POWER_ON_CLOCK = '1997-01-28T11:59:48.329069778'


def ending_comparison(recording, replay):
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


def compare(binary, cue, trace, ship, alternate_weapons, *, steady_fire=False, combat_delay_fields=0,
            through_stage=None, check_credits=False, check_state=False, check_stage_frames=False):
    if (check_credits or check_stage_frames) and (
            ship != 1 or alternate_weapons or steady_fire or through_stage or combat_delay_fields):
        raise ValueError('The picture references require the complete S.O.Q.-004 primary route.')
    if check_stage_frames:
        from credits_timing import STAGE_FRAMES
        pictures = {}
    combat_start = combat_start_field(combat_delay_fields)
    changes = {int(field) - 2980 + combat_start: keys for field, keys in
               (s.split(':', 1) for s in campaign_input(alternate_weapons, steady_fire=steady_fire).split(','))
               if int(field) >= 2980}
    original = iter(reference_stages(trace))
    overlays = signatures()
    stages = {}
    origin = stage = None
    with tempfile.TemporaryDirectory() as work, agent.start(
            str(binary), native_replay_args(cue, ship, clock=POWER_ON_CLOCK), work) as run:
        # The reference reads RAM and changes the next field's input after retro_run returns.
        run._ask('sample-phase field-end')
        run.step(3200 - run.vblank)
        for field in range(3200, 160001):
            if run.vblank < field:
                run.step()
            overlay = overlays.get(run.read(0x060E0000, 32))
            if stage is None and overlay == 'STG_E':
                continue
            if overlay != stage and overlay in (*STAGES, 'STG_E'):
                if stage is not None:
                    if not started:
                        raise ValueError(f'Missing first native update at {stage}.')
                    report.update(last_update=previous, stage_end_score=score,
                                  reference_last_update=max(expected),
                                  reference_last_refresh=expected[max(expected)][0],
                                  reference_stage_end_score=expected[max(expected)][8])
                if through_stage and len(stages) == through_stage and overlay == STAGES[through_stage]:
                    return dict(ship=ship, alternate_weapons=alternate_weapons, power_on_clock=POWER_ON_CLOCK,
                                stage_one_refresh_offset=origin, through_stage=through_stage, stages=stages)
                if overlay == 'STG_E':
                    if list(stages) != list(STAGES):
                        raise ValueError('Ending reached before completing all six stages.')
                    result = dict(ship=ship, alternate_weapons=alternate_weapons, power_on_clock=POWER_ON_CLOCK,
                                  stage_one_refresh_offset=origin, ending_refresh=field + origin,
                                  score_before_ending=last_field_score, stages=stages)
                    if check_stage_frames:
                        result['stage_pictures'] = [
                            dict(stage=s, update=t, original=digest, native=pictures.get((s, t)))
                            for (s, t), digest in STAGE_FRAMES.items()]
                    if check_credits:
                        from credits_timing import check_ending
                        # The original ending hashes are sampled at scanout.
                        run._ask('sample-phase vblank')
                        result['ending_pictures_matched'] = check_ending(run, full=True)
                        result['post_credits_ranking_matched'] = True
                    return result
                label, seed, expected, pads, _ = next(original)
                if label != overlay or expected[1][5] != ship:
                    raise ValueError(f'Unexpected stage or pilot at {overlay}.')
                if overlay == STAGES[0] and any(pad & 0x0200 for pad in pads.values()) != alternate_weapons:
                    raise ValueError('Weapon-switch inputs in the reference differ from the selected route.')
                stage = overlay
                report = stages[stage] = dict(reference_seed=seed, score_updates_compared=0,
                                              score_updates_matched=0, first_score_difference=None,
                                              first_controller_difference=None, first_refresh_difference=None)
                if check_state:
                    report.update(state_updates_matched=0, first_state_differences={})
                previous = score = 0
                started = False
            if stage is None:
                continue
            stats = run.read(0x060C5520, 0xa0)
            last_field_score = int.from_bytes(stats[0x94:0x98], 'big')
            tick = int.from_bytes(stats[0xc:0x10], 'big')
            if not started and tick == 1:
                if stats[0x56] != ship:
                    raise ValueError(f'Wrong native pilot at {stage}.')
                started = True
                report['native_seed_at_first_update'] = run.read32(0x0607AD6C)
                report['reference_seed_at_first_update'] = expected[1][11]
                report['native_first_refresh'] = field
                report['reference_first_refresh'] = expected[1][0]
                if origin is None:
                    origin = expected[1][0] - field
            if started and tick and tick != previous:
                if tick != previous + 1:
                    raise ValueError(f'Discontinuous native updates at {stage} {tick}.')
                previous = tick
                score = last_field_score
                if check_stage_frames:
                    # Latch video before the next update. A live RAM render at
                    # field end can already include the following VBlank's writes.
                    if (stage, tick) in STAGE_FRAMES:
                        pictures[stage, tick] = blake2b(run.frame().rgb, digest_size=16).hexdigest()
                        run._ask('sample-phase field-end')
                    if (stage, tick + 1) in STAGE_FRAMES:
                        run._ask('sample-phase field-end-video')
                if tick in expected:
                    row = expected[tick]
                    if check_state:
                        # Compare the same player, rank and enemy data as the
                        # disc recorder. The free-running BIOS clock is not
                        # gameplay state. Older recordings omit the rank.
                        observed = values(run.read, stats, field + origin, stage)
                        matched = True
                        for column, native, original_value in zip(COLUMNS[5:], observed[5:], row[5:]):
                            if native != original_value:
                                matched = False
                                report['first_state_differences'].setdefault(
                                    column, dict(tick=tick, native=native, original=original_value))
                        report['state_updates_matched'] += int(matched)
                    pad = int.from_bytes(stats[0x80:0x82], 'big')
                    report['score_updates_compared'] += 1
                    report['score_updates_matched'] += int(score == row[8])
                    for name, actual, ref in [('score', score, row[8]), ('controller', pad, row[4]),
                                              ('refresh', field + origin, row[0])]:
                        key = 'first_' + name + '_difference'
                        if actual != ref and report[key] is None:
                            report[key] = dict(tick=tick, native=actual, reference=ref)
                report['last_refresh'] = field
            if origin is not None:
                # Libretro samples buttons before running the next field.
                next_field = field + origin + 1
                if next_field in changes:
                    run.pad(changes[next_field])
                if next_field >= combat_start - 1:
                    run.write(0x060C55AC, b'\x03')
    raise ValueError('Native run did not reach the ending.')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ('binary', 'cue', 'reference', 'output'):
        parser.add_argument(name, type=Path)
    parser.add_argument('--ship', required=True, type=int, choices=(1, 2, 3))
    controls = parser.add_mutually_exclusive_group()
    controls.add_argument('--alternate-weapons', action='store_true')
    controls.add_argument('--steady-fire', action='store_true', help='hold A throughout combat')
    parser.add_argument('--combat-delay-fields', type=int, default=0,
                        help='combat input delay used when recording the reference')
    parser.add_argument('--through-stage', type=int, choices=range(1, len(STAGES)),
                        help='stop at the next stage loader for a shorter regression check')
    parser.add_argument('--check-credits', action='store_true',
                        help='compare every picture through the credits and ranking on the ship-one primary route')
    parser.add_argument('--check-state', action='store_true',
                        help='also compare player and enemy state, draw counts, random state and recorded rank')
    parser.add_argument('--check-stage-frames', action='store_true',
                        help='compare six gameplay pictures on the ship-one primary route')
    parser.add_argument('--require-match', action='store_true',
                        help='fail if any score, controller input, update count or refresh differs')
    args = parser.parse_args()
    result = compare(args.binary.resolve(), args.cue.resolve(), args.reference, args.ship, args.alternate_weapons,
                     steady_fire=args.steady_fire, combat_delay_fields=args.combat_delay_fields,
                     through_stage=args.through_stage, check_credits=args.check_credits, check_state=args.check_state,
                     check_stage_frames=args.check_stage_frames)
    if args.through_stage is None:
        result['ending'] = ending_comparison(args.reference, result)
    args.output.write_text(json.dumps(result, indent=2) + '\n')
    for stage, item in result['stages'].items():
        print(f"{stage} ended at {item['stage_end_score']:,} (original {item['reference_stage_end_score']:,}).")
    different = [p for p in result.get('stage_pictures', []) if p['native'] != p['original']]
    for picture in different:
        print(f"{picture['stage']} picture differs at update {picture['update']:,}.")
    if args.require_match and different:
        raise SystemExit('The fixed-refresh gameplay pictures differ from the reference.')
    if args.require_match and any(
            item['last_update'] != item['reference_last_update'] or
            item['stage_end_score'] != item['reference_stage_end_score'] or
            item.get('first_state_differences') or
            item['native_seed_at_first_update'] != item['reference_seed_at_first_update'] or
            any(item['first_' + field + '_difference'] for field in ('score', 'controller', 'refresh'))
            for item in result['stages'].values()):
        raise SystemExit('The fixed-refresh replay differs from the reference.')
    if args.require_match and 'ending' in result:
        ending = result['ending']
        if ending['original_refresh'] != ending['native_refresh'] or ending['original_score'] != ending['native_score']:
            raise SystemExit('The ending score or refresh differs from the reference.')
