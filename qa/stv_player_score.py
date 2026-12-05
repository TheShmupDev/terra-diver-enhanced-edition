"""Check a desktop ST-V player's score changes against a fresh boot of the JUET cartridge."""
import argparse
from dataclasses import dataclass, field as member
from hashlib import sha256
from itertools import zip_longest
import json
from pathlib import Path
import struct
import subprocess
from tempfile import TemporaryDirectory
from typing import NamedTuple

from behavior import BUTTONS
from stv_accuracy import ORIGINAL_VIDEO, cartridge_frame, original_cabinet, pixel_difference

CABINET_BUTTONS = tuple((bit, 'COIN' if name == 'X' else name) for bit, name in BUTTONS
                        if name in ('A', 'B', 'C', 'START', 'X', 'RIGHT', 'LEFT', 'DOWN', 'UP'))


class Pilot(NamedTuple):
    pad: int
    x: int
    y: int
    lives: int
    bombs: int
    rank: int
    rng: int


# JUET player 1. The two coordinates are raw 16.16 fixed-point words.
PILOT_PROBES = ((0x060BDA1C, 2), (0x060BD9CC, 4), (0x060BD9D0, 4),
                (0x060BDA28, 1), (0x060BDA2A, 1), (0x0608DBA4, 4), (0x06078834, 4))
SESSION_PROBES = {'player_flags': (0x060BD9A1, 1), 'live_players': (0x060BD9C0, 2),
                  'difficulty': (0x0608DBB8, 4)}


class Sample(NamedTuple):
    field: int
    scene: int
    score: int
    stage: int
    tick: int
    ships: int
    pilot: Pilot | None = None


class Update(NamedTuple):
    refresh: int
    score: int
    pilot: Pilot


class Award(NamedTuple):
    refresh: int
    stage: int
    update: int
    score: int


class StageClear(NamedTuple):
    stage: int
    refresh: int
    score: int


@dataclass
class Credit:
    ship: int = 0
    selected: bool = False
    stages: list[int] = member(default_factory=list)
    clears: list[StageClear] = member(default_factory=list)
    awards: list[Award] = member(default_factory=list)
    score: int = 0
    outcome: str = 'recording ended'
    ending_refresh: int | None = None
    inspect_stage: int | None = member(default=None, compare=False)
    updates: dict[int, Update] = member(default_factory=dict, compare=False)
    picture_differences: dict[int, int] = member(default_factory=dict, compare=False)
    picture_samples: dict[int, Sample] = member(default_factory=dict, compare=False)
    first_picture_difference: tuple[Sample, tuple[int, int, int, int]] | None = member(default=None, compare=False)
    stage_exits: dict[int, StageClear] = member(default_factory=dict)
    credits_exit_refresh: int | None = member(default=None, compare=False)

    def observe(self, sample):
        f, scene, score, index, tick, ships, pilot = sample
        if self.ending_refresh is not None:
            if self.outcome == 'stage 6 cleared' and self.credits_exit_refresh is None and scene >> 8 != 5:
                self.credits_exit_refresh = f
            return
        if not self.ship:
            if scene >> 8 == 10:
                self.selected = True
            elif scene >> 8 in (2, 7, 12, 14, 15):
                self.selected = False
            if not self.selected or scene != 0x0602 or index != 0 or ships >> 8 not in (1, 2, 3):
                return
            self.ship = ships >> 8
        # The stage number advances when the previous stage hands off to the
        # loader. The next playable scene or ending can start many fields later.
        if index == len(self.stages) and index > 0 and index not in self.stage_exits:
            if scene == (0x0604 if index == 6 else 0x0601):
                self.stage_exits[index] = StageClear(index, f, score)
        if scene == 0x0602:
            if ships & 255:
                raise ValueError('A second pilot joined. Choose a solo P1 recording.')
            if index == len(self.stages) and index < 6:
                if self.stages:
                    self.clears.append(StageClear(index, f, score))
                self.stages.append(index + 1)
            if index + 1 == self.inspect_stage and tick > 0 and pilot is not None:
                self.updates.setdefault(tick, Update(f, score, pilot))
        if scene >> 8 in (2, 5, 7, 10, 11, 14, 15):
            # JUET advances its stage index as it enters the ending. Use the
            # six playable stages already observed on this credit.
            cleared = scene >> 8 == 5 and len(self.stages) == 6
            if cleared:
                self.clears.append(StageClear(6, f, score))
            self.outcome = 'stage 6 cleared' if cleared else 'credit ended'
            self.ending_refresh = f
        if score != self.score:
            stage = 6 if len(self.stages) == 6 else index + 1
            self.awards.append(Award(f, stage, tick, score))
            self.score = score


def native_credit(binary, cartridge, replay, fields, folder, *, enhanced=False, inspect_stage=None,
                  picture_fields=(), award_log=None, trace_player_state=False):
    ranges = ['0608DA80:2', '060BDA30:4', '0608DB98:4', '060BD9A8:4', '060BD9F6:2']
    if inspect_stage or trace_player_state:
        ranges.extend(f'{address:08X}:{width}' for address, width in PILOT_PROBES)
    if trace_player_state:
        ranges.extend(f'{address:08X}:{width}' for address, width in SESSION_PROBES.values())
    marker = folder / f'shot-{fields}.png'
    requested = {fields, *picture_fields}
    shots = 'all' if len(requested) == fields and min(requested) == 1 else ','.join(map(str, sorted(requested)))
    settings = '-'
    if picture_fields or award_log is not None:
        settings = folder / 'original-video.ini'
        settings.write_bytes(ORIGINAL_VIDEO.read_bytes())

    path = folder / 'credit.trace'
    path.write_text('')
    marker.unlink(missing_ok=True)
    edition = ['--enhanced'] if enhanced else []
    watch = ['--save', '-', '--log', award_log, '--watch', '060bda30:060bda33'] if award_log is not None else []
    proc = subprocess.run([binary, *edition, *watch, '--headless', '--cartridge', cartridge, '--settings', settings,
                           '--play-replay', replay, '--out', folder, '--shot', shots,
                           '--progress', path, '--progress-keep', ','.join(['field-end', *ranges])],
                          cwd=folder, capture_output=True, text=True)
    if proc.returncode or not marker.is_file():
        raise ValueError(f'Desktop playback did not reach field {fields}.\n{proc.stderr[-1500:]}')
    credit = Credit(inspect_stage=inspect_stage)
    sampled = 0
    with path.open() as trace:
        for line in trace:
            f, *state = line.split()
            if int(f) != sampled + 1 or len(state) != len(ranges):
                raise ValueError(f'Invalid desktop field-end trace at refresh {sampled + 1}.')
            sampled += 1
            scene, score, stage, tick, ships, *pilot = (int(x, 16) for x in state)
            sample = Sample(sampled, scene, score, stage, tick, ships,
                            Pilot(*pilot[:len(PILOT_PROBES)]) if pilot else None)
            credit.observe(sample)
            if sampled in picture_fields:
                credit.picture_samples[sampled] = sample
    if sampled != fields:
        raise ValueError(f'Desktop field-end trace ended at refresh {sampled}, expected {fields}.')
    return credit


def cartridge_credit(core, bios, rom, data, fields, folder, *, inspect_stage=None, picture_fields=(),
                     through_credits=False):
    header = 11 if data[4] == 2 else 10
    changes = iter(struct.iter_unpack('<IHHB', memoryview(data)[header:-4]))
    change = next(changes, None)
    buttons = (0, 0)
    rapid_start = [None, None]
    credit = Credit(inspect_stage=inspect_stage)
    last_picture = max(picture_fields, default=0)
    with original_cabinet(core, bios, rom, folder) as game:
        for f in range(fields):
            # A change at native VBlank f drives cabinet input until f+1.
            if change and change[0] == f:
                _, p1, p2, connected = change
                if p1 & 0x0088:
                    raise ValueError('The recording uses the cabinet operator panel.')
                buttons = p1, p2 if connected else 0
                change = next(changes, None)
            for port, mask in enumerate(buttons):
                keys = {name for bit, name in CABINET_BUTTONS if mask & bit}
                if mask & 0x10:  # Desktop Z pulses the cabinet shot switch for two fields on, two off.
                    if rapid_start[port] is None:
                        rapid_start[port] = f
                    if (f - rapid_start[port]) % 4 < 2:
                        keys.add('A')
                else:
                    rapid_start[port] = None
                game.pads[port] = keys
            game.run()
            game.audio.clear()
            stage = game.read32(0x0608db98)
            pilot = None
            if stage + 1 == inspect_stage:
                pilot = Pilot(*(int.from_bytes(game.read(address, width), 'big') for address, width in PILOT_PROBES))
            sample = Sample(f + 1, int.from_bytes(game.read(0x0608da80, 2), 'big'), game.read32(0x060bda30),
                            stage, game.read32(0x060bd9a8), int.from_bytes(game.read(0x060bd9f6, 2), 'big'), pilot)
            credit.observe(sample)
            if sample.field in picture_fields:
                diff = pixel_difference(folder / f'shot-{sample.field}.png', cartridge_frame(game))
                count = diff.width * diff.height - diff.histogram()[0]
                credit.picture_differences[sample.field] = count
                if count and credit.first_picture_difference is None:
                    credit.first_picture_difference = sample, diff.getbbox()
            waiting_for_exit = through_credits and credit.outcome == 'stage 6 cleared' and credit.credits_exit_refresh is None
            if credit.ending_refresh is not None and sample.field >= last_picture and not waiting_for_exit:
                break
    return credit


def credit_report(data, original, native):
    if not (original.ship and native.ship):
        raise ValueError('Normal Stage 1 P1 gameplay was missing in one or both playbacks.')
    matched_awards = 0
    first = None
    first_different_refresh = None
    matched_score_refreshes = 0
    first_different_score_refresh = None
    matched_totals = 0
    first_different_total = None
    for a, b in zip_longest(original.awards, native.awards):
        if first is None and a != b:
            first = dict(original=a and a._asdict(), native=b and b._asdict())
            first_different_refresh = min(award.refresh for award in (a, b) if award is not None)
        if first is None:
            matched_awards += 1
        # An award can have the original value on the original video refresh
        # while the gameplay counter sampled on that refresh is one update off.
        if first_different_score_refresh is None:
            if a is not None and b is not None and (a.refresh, a.score) == (b.refresh, b.score):
                matched_score_refreshes += 1
            else:
                first_different_score_refresh = dict(original=a and a._asdict(), native=b and b._asdict())
        if a is None or b is None or a.score != b.score:
            first_different_total = dict(original=a and a._asdict(), native=b and b._asdict())
            break
        matched_totals += 1

    exact_through_stage = 0
    matched_exits = 0
    if original.ship == native.ship:
        for a, b in zip(original.clears, native.clears):
            if (a != b or original.stage_exits.get(a.stage) != native.stage_exits.get(a.stage)
                    or (first_different_refresh is not None and first_different_refresh <= a.refresh)):
                break
            exact_through_stage = a.stage
        for stage in range(1, 7):
            original_exit = original.stage_exits.get(stage)
            native_exit = native.stage_exits.get(stage)
            if original_exit is None or native_exit is None or original_exit.score != native_exit.score:
                break
            matched_exits = stage

    def summary(credit):
        return dict(ship=credit.ship, stages=credit.stages, stage_clears=[s._asdict() for s in credit.clears],
                    stage_exits=[s._asdict() for s in credit.stage_exits.values()],
                    score=credit.score, awards=len(credit.awards), outcome=credit.outcome,
                    ending_refresh=credit.ending_refresh, credits_exit_refresh=credit.credits_exit_refresh)

    six_stage_scores_match = (matched_exits == 6 and original.outcome == native.outcome == 'stage 6 cleared'
                              and original.score == native.score)

    return dict(replay_sha256=sha256(data).hexdigest(), recorded_refreshes=int.from_bytes(data[6:10], 'little'),
                scripted_input=bool(data[5] & 128), original=summary(original), native=summary(native),
                matching_awards_before_first_difference=matched_awards, first_different_award=first,
                matching_awards_on_original_refresh=matched_score_refreshes,
                first_different_score_refresh=first_different_score_refresh,
                matching_award_totals_before_first_difference=matched_totals,
                first_different_award_total=first_different_total,
                score_exact_through_stage=exact_through_stage,
                stage_exit_scores_matched_through=matched_exits, six_stage_scores_matched=six_stage_scores_match,
                final_score_matched=original.score == native.score, exact=original == native)


def update_report(stage, original, native):
    """Compare the first refresh exposing each nonzero gameplay update in this stage."""
    first = {}
    for tick in sorted(original.updates.keys() | native.updates.keys()):
        a, b = original.updates.get(tick), native.updates.get(tick)
        if a is None or b is None:
            first.setdefault('missing_update', dict(update=tick, original=a and a.refresh, native=b and b.refresh))
            continue
        original_values = (a.refresh, a.score, *a.pilot)
        native_values = (b.refresh, b.score, *b.pilot)
        for key, x, y in zip(('refresh', 'score', *Pilot._fields), original_values, native_values):
            if x != y and key not in first:
                first[key] = dict(update=tick, original=x, native=y)
                if key != 'refresh':
                    first[key].update(original_refresh=a.refresh, native_refresh=b.refresh)
    return dict(stage=stage, original_updates=len(original.updates), native_updates=len(native.updates),
                first_differences=first)


def matches_through_refresh(original, native, refresh, fields):
    if not 1 <= refresh <= fields:
        raise ValueError(f'The comparison refresh must be between 1 and {fields}.')
    for credit in (original, native):
        if credit.ending_refresh is not None and credit.ending_refresh < refresh:
            return False

    def score_at(credit):
        awards = [a for a in credit.awards if a.refresh <= refresh]
        clears = [c for c in credit.clears if c.refresh <= refresh]
        outcome = credit.outcome if credit.ending_refresh == refresh else None
        exits = [e for e in credit.stage_exits.values() if e.refresh <= refresh]
        return credit.ship, awards, clears, exits, outcome

    return score_at(original) == score_at(native)


def compare(args):
    exit_limit = getattr(args, 'max_credits_exit_drift', None)
    if exit_limit is not None and exit_limit < 0:
        raise ValueError('Choose a nonnegative credits exit tolerance in video refreshes.')
    required_awards = getattr(args, 'require_awards_on_refresh', None)
    exact_awards = getattr(args, 'require_exact_awards', None)
    if any(n is not None and n < 1 for n in (required_awards, exact_awards)):
        raise ValueError('Choose a positive number of consecutive score awards.')
    data = args.replay.read_bytes()
    # Both editions can use the English translation and locally scripted inputs.
    # The comparison cartridge always runs with the stock bomb rules.
    enhanced_tape = data[:5] == b'TDRP\x02'
    allowed_flags = 0x01 | 0x04 | 0x80 | (0x40 if enhanced_tape else 0)
    if (len(data) < (15 if enhanced_tape else 14) or data[:4] != b'TDRP' or data[4] not in (1, 2)
            or not data[5] & 1 or bool(data[5] & 0x40) != enhanced_tape or data[5] & ~allowed_flags):
        raise ValueError('Choose an ST-V or Enhanced replay with original timing and the three Sega ships.')
    enhanced = enhanced_tape or getattr(args, 'enhanced', False)
    fields = int.from_bytes(data[6:10], 'little')
    picture_fields = set()
    for start, end, step in getattr(args, 'picture_range', ()):
        if not (1 <= start <= end <= fields and step >= 1):
            raise ValueError('Choose a positive picture interval within the recording and a positive step.')
        picture_fields.update(range(start, end + 1, step))
    required_pictures = getattr(args, 'require_exact_pictures', None)
    if required_pictures is not None and not 1 <= required_pictures <= len(picture_fields):
        raise ValueError('Choose a positive exact-picture count within the requested sample.')
    pixel_limit = getattr(args, 'max_differing_pixels', None)
    if pixel_limit is not None and (pixel_limit < 0 or not picture_fields):
        raise ValueError('Choose a picture interval and a nonnegative total pixel limit.')
    # Native playback validates the whole tape, including its checksum, before the original consumes it.
    with TemporaryDirectory() as temp:
        folder = Path(temp)
        stage = getattr(args, 'inspect_stage', None)
        native = native_credit(args.binary, args.cartridge, args.replay, fields, folder,
                               enhanced=enhanced, inspect_stage=stage, picture_fields=picture_fields)
        original = cartridge_credit(args.core, args.bios, args.rom, data, fields, folder, inspect_stage=stage,
                                    picture_fields=picture_fields, through_credits=exit_limit is not None)
    report = credit_report(data, original, native)
    report['score_sample_phase'] = 'field-end'
    if stage:
        report['gameplay_updates'] = update_report(stage, original, native)
    if picture_fields:
        diffs = original.picture_differences
        report['pictures'] = dict(requested=len(picture_fields), compared=len(diffs),
                                  exact=sum(n == 0 for n in diffs.values()), differing_pixels=sum(diffs.values()),
                                  differences={f: n for f, n in diffs.items() if n},
                                  missing_refreshes=sorted(picture_fields - diffs.keys()))
        report['pictures']['first_difference'] = None
        if original.first_picture_difference:
            reference_sample, (left, top, right, bottom) = original.first_picture_difference
            first = reference_sample.field

            def scene_at(sample):
                return dict(scene=sample.scene, stage=sample.stage + 1 if sample.scene == 0x0602 else None,
                            update=sample.tick, score=sample.score)

            report['pictures']['first_difference'] = dict(
                refresh=first, differing_pixels=diffs[first],
                bounds_inclusive=dict(left=left, top=top, right=right - 1, bottom=bottom - 1),
                original=scene_at(reference_sample), native=scene_at(native.picture_samples[first]))

    if enhanced:
        report.update(edition='Enhanced', reference_rules='stock JUET', enhanced_rules=data[10] if enhanced_tape else 0)
    result = json.dumps(report, indent=2)
    print(result)
    if args.output:
        args.output.write_text(result + '\n')
    if required_pictures is not None or pixel_limit is not None:
        pictures = report['pictures']
        if pictures['missing_refreshes'] or pictures['exact'] < (required_pictures or 0):
            return False
        if pixel_limit is not None and pictures['differing_pixels'] > pixel_limit:
            return False
    if exit_limit is not None:
        return (report['exact'] and report['six_stage_scores_matched']
                and original.credits_exit_refresh is not None and native.credits_exit_refresh is not None
                and abs(native.credits_exit_refresh - original.credits_exit_refresh) <= exit_limit)
    if exact_awards is not None:
        return original.ship == native.ship and report['matching_awards_before_first_difference'] >= exact_awards
    if required_awards is not None:
        return original.ship == native.ship and report['matching_awards_on_original_refresh'] >= required_awards
    if getattr(args, 'require_through_refresh', None) is not None:
        return matches_through_refresh(original, native, args.require_through_refresh, fields)
    if getattr(args, 'require_stage_scores', False):
        return report['six_stage_scores_matched']
    if args.require_through_stage:
        return report['score_exact_through_stage'] >= args.require_through_stage
    return report['exact'] and (not args.require_clear or original.outcome == 'stage 6 cleared')


if __name__ == '__main__':
    cli = argparse.ArgumentParser(description=__doc__)
    for name in ('core', 'bios', 'rom', 'binary', 'cartridge', 'replay'):
        cli.add_argument(name, type=lambda p: Path(p).resolve(strict=True))
    cli.add_argument('--enhanced', action='store_true',
                     help='play a stock arcade tape in Enhanced with its recorded rules')
    gate = cli.add_mutually_exclusive_group()
    gate.add_argument('--require-clear', action='store_true', help='also require reaching the Stage 6 ending')
    gate.add_argument('--max-credits-exit-drift', type=int, metavar='REFRESHES',
                      help='require an exact six-stage credit and both versions to leave the credits within this many refreshes of each other')
    gate.add_argument('--require-stage-scores', action='store_true',
                      help='require matching scores at all six stage exits and the ending, allowing timing differences')
    gate.add_argument('--require-through-stage', type=int, choices=range(1, 7), metavar='N',
                      help='require both credits to clear stage N with matching scores and award timing up to its clear')
    gate.add_argument('--require-through-refresh', type=int, metavar='N',
                      help='require both credits to reach refresh N with identical point awards and stage clears')
    gate.add_argument('--require-awards-on-refresh', type=int, metavar='N',
                      help='require the first N score awards to have the original points and refresh')
    gate.add_argument('--require-exact-awards', type=int, metavar='N',
                      help='require the first N awards to match in points, stage, gameplay update and refresh')
    cli.add_argument('--picture-range', type=int, nargs=3, action='append', default=[],
                     metavar=('FIRST', 'LAST', 'STEP'), help='compare RGB pictures on this inclusive interval of refreshes')
    cli.add_argument('--require-exact-pictures', type=int, metavar='N',
                     help='also require N sampled pictures to match the original cartridge on the same refresh')
    cli.add_argument('--max-differing-pixels', type=int, metavar='N',
                     help='also limit the total mismatching RGB pixels across all requested refreshes')
    cli.add_argument('--output', type=Path)
    cli.add_argument('--inspect-stage', type=int, choices=range(1, 7), metavar='N',
                     help='trace timing, P1 buttons, position, lives, bombs, score, rank and RNG at each update')
    raise SystemExit(0 if compare(cli.parse_args()) else 1)
