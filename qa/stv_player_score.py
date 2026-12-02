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
from stv_accuracy import original_cabinet

CABINET_BUTTONS = tuple((bit, 'COIN' if name == 'X' else name) for bit, name in BUTTONS
                        if name in ('A', 'B', 'C', 'START', 'X', 'RIGHT', 'LEFT', 'DOWN', 'UP'))


class Sample(NamedTuple):
    field: int
    scene: int
    score: int
    stage: int
    tick: int
    ships: int
    pad: int | None = None


class Update(NamedTuple):
    refresh: int
    pad: int
    score: int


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

    def observe(self, sample):
        f, scene, score, index, tick, ships, pad = sample
        if self.ending_refresh is not None:
            return
        if not self.ship:
            if scene >> 8 == 10:
                self.selected = True
            elif scene >> 8 in (2, 7, 12, 14, 15):
                self.selected = False
            if not self.selected or scene != 0x0602 or index != 0 or ships >> 8 not in (1, 2, 3):
                return
            self.ship = ships >> 8
        if scene == 0x0602:
            if ships & 255:
                raise ValueError('A second pilot joined. Choose a solo P1 recording.')
            if index == len(self.stages) and index < 6:
                if self.stages:
                    self.clears.append(StageClear(index, f, score))
                self.stages.append(index + 1)
            if index + 1 == self.inspect_stage and tick > 0 and pad is not None:
                self.updates.setdefault(tick, Update(f, pad, score))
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


def native_credit(binary, cartridge, replay, fields, folder, *, enhanced=False, inspect_stage=None):
    ranges = ['0608DA80:2', '060BDA30:4', '0608DB98:4', '060BD9A8:4', '060BD9F6:2']
    if inspect_stage:
        ranges.append('060BDA1C:2')
    marker = folder / f'shot-{fields}.png'

    def playback(trigger):
        path = folder / 'credit.trace'
        path.write_text('')
        marker.unlink(missing_ok=True)
        edition = ['--enhanced'] if enhanced else []
        proc = subprocess.run([binary, *edition, '--headless', '--cartridge', cartridge, '--settings', '-',
                               '--play-replay', replay, '--out', folder, '--shot', str(fields),
                               '--progress', path, '--progress-keep', ','.join([trigger, *ranges])],
                              cwd=folder, capture_output=True, text=True)
        if proc.returncode or not marker.is_file():
            raise ValueError(f'Desktop playback did not reach field {fields}.\n{proc.stderr[-1500:]}')
        with path.open() as trace:
            for line in trace:
                f, _, *state = line.split()
                yield Sample(int(f), *(int(x, 16) for x in state))

    # Reading the SH-2 free-running counter is side-effect free. Its changing
    # value makes the desktop tracer emit every field in one playback. JUET
    # can emit the first two fields at the same counter value during reset.
    credit = Credit(inspect_stage=inspect_stage)
    previous = 0
    for sample in playback('FFFFFE12:2'):
        if sample.field <= previous or (sample.field > 2 and sample.field != max(2, previous) + 1):
            break
        credit.observe(sample)
        previous = sample.field
        if credit.ending_refresh is not None:
            return credit
    else:
        if previous == fields:
            return credit

    # If the counter stopped or repeated during a credit, reconstruct all
    # changes to the scene, points, stage and pilots with independent watches.
    samples = {}
    triggers = ranges if inspect_stage else (ranges[0], ranges[1], ranges[2], ranges[4])
    for trigger in triggers:
        for sample in playback(trigger):
            if samples.setdefault(sample.field, sample) != sample:
                raise ValueError(f'Desktop playbacks disagree at refresh {sample.field}.')
    credit = Credit(inspect_stage=inspect_stage)
    for f in sorted(samples):
        credit.observe(samples[f])
    return credit


def cartridge_credit(core, bios, rom, data, fields, folder, *, inspect_stage=None):
    header = 11 if data[4] == 2 else 10
    changes = iter(struct.iter_unpack('<IHHB', memoryview(data)[header:-4]))
    change = next(changes, None)
    buttons = (0, 0)
    rapid_start = [None, None]
    credit = Credit(inspect_stage=inspect_stage)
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
            credit.observe(Sample(f + 1, int.from_bytes(game.read(0x0608da80, 2), 'big'), game.read32(0x060bda30),
                                  game.read32(0x0608db98), game.read32(0x060bd9a8),
                                  int.from_bytes(game.read(0x060bd9f6, 2), 'big'),
                                  int.from_bytes(game.read(0x060bda1c, 2), 'big') if inspect_stage else None))
            if credit.ending_refresh is not None:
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
    if original.ship == native.ship:
        for a, b in zip(original.clears, native.clears):
            if a != b or (first_different_refresh is not None and first_different_refresh <= a.refresh):
                break
            exact_through_stage = a.stage

    def summary(credit):
        return dict(ship=credit.ship, stages=credit.stages, stage_clears=[s._asdict() for s in credit.clears],
                    score=credit.score, awards=len(credit.awards), outcome=credit.outcome,
                    ending_refresh=credit.ending_refresh)

    return dict(replay_sha256=sha256(data).hexdigest(), recorded_refreshes=int.from_bytes(data[6:10], 'little'),
                scripted_input=bool(data[5] & 128), original=summary(original), native=summary(native),
                matching_awards_before_first_difference=matched_awards, first_different_award=first,
                matching_awards_on_original_refresh=matched_score_refreshes,
                first_different_score_refresh=first_different_score_refresh,
                matching_award_totals_before_first_difference=matched_totals,
                first_different_award_total=first_different_total,
                score_exact_through_stage=exact_through_stage,
                final_score_matched=original.score == native.score, exact=original == native)


def update_report(stage, original, native):
    """Compare the first refresh exposing each nonzero gameplay update in this stage."""
    first = {}
    for tick in sorted(original.updates.keys() | native.updates.keys()):
        a, b = original.updates.get(tick), native.updates.get(tick)
        if a is None or b is None:
            first.setdefault('missing_update', dict(update=tick, original=a and a.refresh, native=b and b.refresh))
            continue
        for key in Update._fields:
            x, y = getattr(a, key), getattr(b, key)
            if x != y and key not in first:
                first[key] = dict(update=tick, original=x, native=y)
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
        return credit.ship, awards, clears, outcome

    return score_at(original) == score_at(native)


def compare(args):
    required_awards = getattr(args, 'require_awards_on_refresh', None)
    if required_awards is not None and required_awards < 1:
        raise ValueError('Choose a positive number of consecutive score awards.')
    data = args.replay.read_bytes()
    # Both editions can use the English translation and locally scripted inputs.
    # The comparison cartridge always runs with the stock bomb rules.
    enhanced = data[:5] == b'TDRP\x02'
    allowed_flags = 0x01 | 0x04 | 0x80 | (0x40 if enhanced else 0)
    if (len(data) < (15 if enhanced else 14) or data[:4] != b'TDRP' or data[4] not in (1, 2)
            or not data[5] & 1 or bool(data[5] & 0x40) != enhanced or data[5] & ~allowed_flags):
        raise ValueError('Choose an ST-V or Enhanced replay with original timing and the three Sega ships.')
    fields = int.from_bytes(data[6:10], 'little')
    # Native playback validates the whole tape, including its checksum, before the original consumes it.
    with TemporaryDirectory() as temp:
        folder = Path(temp)
        stage = getattr(args, 'inspect_stage', None)
        native = native_credit(args.binary, args.cartridge, args.replay, fields, folder,
                               enhanced=enhanced, inspect_stage=stage)
        original = cartridge_credit(args.core, args.bios, args.rom, data, fields, folder, inspect_stage=stage)
    report = credit_report(data, original, native)
    if stage:
        report['gameplay_updates'] = update_report(stage, original, native)
    if enhanced:
        report.update(edition='Enhanced', reference_rules='stock JUET', enhanced_rules=data[10])
    result = json.dumps(report, indent=2)
    print(result)
    if args.output:
        args.output.write_text(result + '\n')
    if required_awards is not None:
        return original.ship == native.ship and report['matching_awards_on_original_refresh'] >= required_awards
    if getattr(args, 'require_through_refresh', None) is not None:
        return matches_through_refresh(original, native, args.require_through_refresh, fields)
    if args.require_through_stage:
        return report['score_exact_through_stage'] >= args.require_through_stage
    return report['exact'] and (not args.require_clear or original.outcome == 'stage 6 cleared')


if __name__ == '__main__':
    cli = argparse.ArgumentParser(description=__doc__)
    for name in ('core', 'bios', 'rom', 'binary', 'cartridge', 'replay'):
        cli.add_argument(name, type=lambda p: Path(p).resolve(strict=True))
    gate = cli.add_mutually_exclusive_group()
    gate.add_argument('--require-clear', action='store_true', help='also require reaching the Stage 6 ending')
    gate.add_argument('--require-through-stage', type=int, choices=range(1, 7), metavar='N',
                      help='require both credits to clear stage N with matching scores and award timing up to its clear')
    gate.add_argument('--require-through-refresh', type=int, metavar='N',
                      help='require both credits to reach refresh N with identical point awards and stage clears')
    gate.add_argument('--require-awards-on-refresh', type=int, metavar='N',
                      help='require the first N score awards to have the original points and refresh')
    cli.add_argument('--output', type=Path)
    cli.add_argument('--inspect-stage', type=int, choices=range(1, 7), metavar='N',
                     help='compare the refresh, latched P1 buttons and score on the first field of each update')
    raise SystemExit(0 if compare(cli.parse_args()) else 1)
