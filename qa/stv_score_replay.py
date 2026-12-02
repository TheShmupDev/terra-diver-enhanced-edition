"""Compare a JUET campaign using aligned updates or the original controller refreshes."""

import argparse
import csv
from contextlib import contextmanager
from dataclasses import dataclass, field
import gzip
import hashlib
import json
from pathlib import Path
import tempfile
from typing import NamedTuple

from campaign import LAST_FRAME
from stv_accuracy import CLOCK, ORIGINAL_VIDEO, campaign_buttons, reference, stage_signatures
from saturnrecomp import agent


class State(NamedTuple):
    position: str
    ship: int
    lives: int
    bombs: int
    score: int
    rank: int
    rng: int


def player(stats, read):
    return State(stats[0x30:0x38].hex(), stats[0x5a], stats[0x8c], stats[0x8e],
                 int.from_bytes(stats[0x94:0x98], 'big'),
                 int.from_bytes(read(0x0608dba4, 4), 'big'), int.from_bytes(read(0x06078834, 4), 'big'))


def controller(ship, *, steady_fire=False):
    schedule = campaign_buttons(ship, steady_fire=steady_fire)
    events = {int(f): buttons for f, buttons in (s.split(':', 1) for s in schedule)}
    held = ''
    tape = []
    for f in range(LAST_FRAME + 1):
        held = events.get(f, held)
        tape.append(held)
    return tape


def record(args):
    stages = stage_signatures(args.cartridge)
    tape = controller(args.ship, steady_fire=getattr(args, 'steady_fire', False))
    with tempfile.TemporaryDirectory(dir=args.out.parent) as temp:
        work = Path(temp)
        (work / (args.rom.stem + '.stveep')).write_bytes(args.cabinet.read_bytes())
        with reference(args.core, args.bios, args.rom, work, hold_lives=True) as (step, read, pad, _), \
                gzip.open(work / 'trace.gz', 'wt', newline='', compresslevel=2) as stream:
            writer = csv.writer(stream)
            writer.writerow(('field', 'stage', 'scene', 'tick', *State._fields))
            for f in range(1, LAST_FRAME + 1):
                step()
                if tape[f] != tape[f - 1]:
                    pad('COIN' if tape[f] == 'X' else tape[f])
                if f < 2980:
                    continue
                s = stages.get(read(0x060e0000, 16), 0)
                scene = read(0x0608da80, 1)[0]
                stats = read(0x060bd99c, 0x98)
                writer.writerow((f, s, scene, int.from_bytes(stats[12:16], 'big'), *player(stats, read)))
                if s == 6 and scene == 5:
                    break
            else:
                raise ValueError('The original cartridge did not reach the ending.')
        load_reference(work / 'trace.gz', args.ship)
        (work / 'trace.gz').replace(args.out)


@dataclass
class Stage:
    entry: int
    updates: list[State] = field(default_factory=list)
    first_fields: list[int] = field(default_factory=list)
    last_fields: list[int] = field(default_factory=list)
    clear_score: int | None = None
    clear_field: int | None = None


def load_reference(path, pilot):
    stages = []
    last = 0
    with gzip.open(path, 'rt', newline='') as source:
        for row in csv.DictReader(source):
            f, s, scene, tick = (int(row[k]) for k in ('field', 'stage', 'scene', 'tick'))
            if last and f != last + 1:
                raise ValueError(f'Original controller trace skips a refresh before {f}.')
            last = f
            if s == 6 and scene == 5 and len(stages) == 6:
                stages[-1].clear_field, stages[-1].clear_score = f, int(row['score'])
                break
            if not (1 <= s <= 6 and scene == 6):
                continue
            if s == len(stages) + 1:
                if stages:
                    stages[-1].clear_field, stages[-1].clear_score = f, int(row['score'])
                stages.append(Stage(entry=f))
            if s != len(stages):
                raise ValueError(f'Unexpected original stage {s} on refresh {f}.')
            stage = stages[-1]
            if not tick:
                continue
            if int(row['ship']) != pilot:
                raise ValueError(f'Original Stage {s} uses another pilot.')
            if tick == len(stage.updates) + 1:
                stage.updates.append(State(row['position'], *(int(row[k]) for k in State._fields[1:])))
                stage.first_fields.append(f)
                stage.last_fields.append(f)
            elif tick == len(stage.updates):
                # Carry the last physical switch state into the next update.
                stage.last_fields[-1] = f
            else:
                raise ValueError(f'Missing or out-of-order original Stage {s} update {tick}.')
        else:
            raise ValueError('The original trace must cover the credit through the ending.')
    if any(not s.updates or s.clear_score is None for s in stages):
        raise ValueError('Incomplete original stage.')
    return stages


@contextmanager
def video_trace(path):
    if path is None:
        yield None
        return
    path.parent.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(dir=path.parent) as tmp:
        trace = Path(tmp) / 'pictures.gz'
        with gzip.open(trace, 'wt', newline='', compresslevel=1) as stream:
            writer = csv.writer(stream)
            writer.writerow(('stage', 'tick', 'field', 'sha256'))
            yield writer
        trace.replace(path)


class StageReplay:
    def __init__(self, stage, number, field, game, fixed_refresh=False):
        self.stage = stage
        self.entry = field
        self.fixed_refresh = fixed_refresh
        self.initial_rng = game.read32(0x06078834)
        self.previous_tick = 0
        self.previous_field = None
        self.report = dict(stage=number, reference_updates=len(stage.updates), paired=0, extra=0,
                           reference_seed=stage.updates[0].rng, reference_clear_score=stage.clear_score,
                           reference_clear_field=stage.clear_field, different_update_intervals=0,
                           first_timing_difference=None, differences={}, first_differences={})
        if fixed_refresh:
            self.report['first_refresh_difference'] = None

    def clear(self, field, game):
        self.report.update(clear_score=game.read32(0x060bda30), clear_field=field,
                           clear_refresh_delta=field - self.stage.clear_field)

    def sync_seed(self, tick, game):
        report = self.report
        if 'native_seed_before_sync' in report:
            return
        rng = game.read32(0x06078834)
        if rng != self.initial_rng:
            if tick > 1:
                raise ValueError(f"Missed the Stage {report['stage']} clock seed.")
            report['native_seed_before_sync'] = rng
            if rng != report['reference_seed']:
                game.write(0x06078834, report['reference_seed'].to_bytes(4, 'big'))

    def sample(self, field, game, video):
        stage, report = self.stage, self.report
        stats = game.read(0x060bd99c, 0x98)
        tick = int.from_bytes(stats[12:16], 'big')
        if not self.fixed_refresh:
            self.sync_seed(tick, game)
        if not tick:
            return stage.entry + field - self.entry
        pad_field = stage.last_fields[min(tick, len(stage.updates)) - 1]
        if tick == self.previous_tick:
            return pad_field
        if tick < self.previous_tick:
            raise ValueError(f"Native Stage {report['stage']} update counter went backwards.")
        if self.fixed_refresh and tick == 1:
            if stats[0x5a] != stage.updates[0].ship:
                raise ValueError(f"Wrong native pilot at Stage {report['stage']}.")
            report['native_first_update_seed'] = game.read32(0x06078834)
        if self.fixed_refresh and tick <= len(stage.updates) and report['first_refresh_difference'] is None:
            original = stage.first_fields[tick - 1]
            if field != original:
                report['first_refresh_difference'] = dict(tick=tick, native_field=field, original_field=original)
        if self.previous_field is not None and tick == self.previous_tick + 1 and tick <= len(stage.updates):
            actual = field - self.previous_field
            expected = stage.first_fields[tick - 1] - stage.first_fields[tick - 2]
            if actual != expected:
                report['different_update_intervals'] += 1
                if report['first_timing_difference'] is None:
                    report['first_timing_difference'] = dict(
                        tick=tick, native_field=field, original_field=stage.first_fields[tick - 1],
                        native_interval=actual, original_interval=expected)
        self.previous_tick, self.previous_field = tick, field
        if tick > len(stage.updates):
            report['extra'] += 1
        else:
            report['paired'] += 1
            for key, actual, expected in zip(State._fields, player(stats, game.read), stage.updates[tick - 1]):
                if actual != expected:
                    report['differences'][key] = report['differences'].get(key, 0) + 1
                    report['first_differences'].setdefault(key, dict(tick=tick, native=actual, original=expected))
        if video:
            image = game.frame()
            if (image.width, image.height) != (352, 224):
                raise ValueError(f"Unexpected native picture dimensions on Stage {report['stage']}, update {tick}.")
            video.writerow((report['stage'], tick, field, hashlib.sha256(image.rgb).hexdigest()))
        return pad_field


@contextmanager
def native_campaign(args):
    with tempfile.TemporaryDirectory() as temp:
        settings = ORIGINAL_VIDEO
        rules = getattr(args, 'enhanced', None)
        command = ['--headless', '--save', '-', '--clock', CLOCK, '--cartridge', str(args.cartridge),
                   '--cheat', 'STV:060BDA28=03']
        if rules:
            command.append('--enhanced')
            if rules == 'stock':
                settings = Path(temp) / 'stock-rules.ini'
                settings.write_text(ORIGINAL_VIDEO.read_text() + '\n[game]\n'
                                    'enhanced_bonus_step = false\nenhanced_bonus_cap = false\n'
                                    'enhanced_bomb_stock = false\n')
        with agent.start(str(args.binary), [*command, '--settings', str(settings)], temp) as game:
            yield game


def compare(args):
    stages = load_reference(args.reference, args.ship)
    tape = controller(args.ship, steady_fire=getattr(args, 'steady_fire', False))
    signatures = stage_signatures(args.cartridge)
    reports = []
    active = None
    last_pad = ''
    fixed = getattr(args, 'fixed_refresh', False)
    last_stage = getattr(args, 'last_stage', 6)
    phase_field = 1 if fixed else stages[0].last_fields[0] - 1
    with native_campaign(args) as game, video_trace(args.video_out) as video:
        for field in range(1, LAST_FRAME + 1):
            if field == phase_field:
                # The recorder returns at field end, after the visible picture.
                game._ask('sample-phase field-end-video' if video else 'sample-phase field-end')
            pad_field = field
            if field >= 2980:
                overlay = signatures.get(game.read(0x060e0000, 16))
                scene = game.read(0x0608da80, 1)[0]
                if overlay == 6 and len(reports) == 6 and scene == 5:
                    active.clear(field, game)
                    break
                if scene == 6 and overlay and overlay <= 6:
                    if overlay == len(reports) + 1:
                        if active:
                            active.clear(field, game)
                            if len(reports) == last_stage:
                                break
                        active = StageReplay(stages[overlay - 1], overlay, field, game, fixed)
                        reports.append(active.report)
                    if active and overlay == len(reports):
                        pad_field = active.sample(field, game, video)
            held = tape[field if fixed else pad_field]
            if held != last_pad:
                game.pad(held)
                last_pad = held
            game.step()
        else:
            raise ValueError(f'Native campaign did not clear Stage {last_stage}.')
    seed_key = 'native_first_update_seed' if fixed else 'native_seed_before_sync'
    if len(reports) != last_stage or any(seed_key not in row for row in reports):
        raise ValueError(f'Incomplete native stage or seed through Stage {last_stage}.')
    for row in reports:
        row['missing'] = row['reference_updates'] - row['paired']
        print(f"Stage {row['stage']}: {row['clear_score']:,} points "
              f"(original {row['reference_clear_score']:,}), {row['paired']:,} paired updates, "
              f"{row['differences'].get('score', 0):,} score differences, "
              f"{row['different_update_intervals']:,} differing update intervals, "
              f"clear {row['clear_refresh_delta']:+d} refreshes from original.", flush=True)
    result = dict(ship=args.ship, stages=reports)
    if getattr(args, 'enhanced', None):
        result.update(edition='Enhanced', enhanced_rules=args.enhanced)
    if fixed:
        result['controller_schedule'] = 'original_refresh'
    args.out.write_text(json.dumps(result, indent=2) + '\n')
    if getattr(args, 'require_exact_timing', False) and any(
            row['different_update_intervals'] or row['clear_refresh_delta'] or row.get('first_refresh_difference')
            for row in reports):
        return True
    return any(row['differences'] or row['missing'] or row['extra'] or row['clear_score'] != row['reference_clear_score']
               for row in reports)


if __name__ == '__main__':
    cli = argparse.ArgumentParser(description=__doc__)
    commands = cli.add_subparsers(dest='mode', required=True)
    for mode, names in [('record', ('core', 'bios', 'rom', 'cartridge', 'cabinet', 'out')),
                        ('compare', ('binary', 'cartridge', 'reference', 'out'))]:
        sub = commands.add_parser(mode)
        for name in names:
            sub.add_argument(name, type=lambda s: Path(s).resolve())
        sub.add_argument('--ship', type=int, choices=(1, 2, 3), default=1)
        sub.add_argument('--steady-fire', action='store_true', help='hold A throughout combat')
        if mode == 'compare':
            sub.add_argument('--enhanced', choices=('stock', 'default'),
                             help='launch Enhanced with cartridge bomb rules or the Enhanced defaults')
            sub.add_argument('--fixed-refresh', action='store_true',
                             help='play the recorded buttons by refresh from boot and let the game choose each seed')
            sub.add_argument('--last-stage', type=int, choices=range(1, 7), default=6,
                             help='compare through this stage’s clear, including its transition refresh')
            sub.add_argument('--require-exact-timing', action='store_true',
                             help='also fail on differing update intervals, stage-clear refreshes or fixed-schedule updates')
            sub.add_argument('--video-out', type=lambda s: Path(s).resolve(),
                             help='Write the displayed RGB hashes for stv_campaign_video.py report')
    args = cli.parse_args()
    inputs = {args.core, args.rom, args.cartridge, args.cabinet} if args.mode == 'record' else {
        args.binary, args.cartridge, args.reference}
    outputs = [args.out] + ([args.video_out] if getattr(args, 'video_out', None) else [])
    if set(outputs) & inputs or len(outputs) != len(set(outputs)):
        cli.error('Give the trace, result and optional video distinct output paths.')
    args.out.parent.mkdir(parents=True, exist_ok=True)
    if args.mode == 'record':
        record(args)
    else:
        raise SystemExit(int(compare(args)))
