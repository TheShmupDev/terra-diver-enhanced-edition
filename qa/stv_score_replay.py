"""Compare JUET gameplay at equal controller updates and stage-entry random seeds."""

import argparse
import csv
from contextlib import ExitStack
from dataclasses import dataclass, field
import gzip
import hashlib
import json
from pathlib import Path
import tempfile
from typing import NamedTuple

from campaign import LAST_FRAME
from stv_accuracy import CLOCK, campaign_buttons, reference, stage_signatures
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


def controller(ship):
    events = {int(f): buttons for f, buttons in (s.split(':', 1) for s in campaign_buttons(ship))}
    held = ''
    tape = []
    for f in range(LAST_FRAME + 1):
        held = events.get(f, held)
        tape.append(held)
    return tape


def record(args):
    stages = stage_signatures(args.cartridge)
    tape = controller(args.ship)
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
    last_fields: list[int] = field(default_factory=list)
    clear_score: int | None = None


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
                stages[-1].clear_score = int(row['score'])
                break
            if not (1 <= s <= 6 and scene == 6):
                continue
            if s == len(stages) + 1:
                if stages:
                    stages[-1].clear_score = int(row['score'])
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


def compare(args):
    stages = load_reference(args.reference, args.ship)
    tape = controller(args.ship)
    signatures = stage_signatures(args.cartridge)
    command = ['--headless', '--settings', '-', '--save', '-', '--clock', CLOCK, '--cartridge', str(args.cartridge),
               '--cheat', 'STV:060BDA28=03']
    reports = []
    last_pad = ''
    with ExitStack() as stack:
        tmp = stack.enter_context(tempfile.TemporaryDirectory())
        game = stack.enter_context(agent.start(str(args.binary), command, tmp))
        video = None
        if args.video_out:
            work = Path(stack.enter_context(tempfile.TemporaryDirectory(dir=args.video_out.parent)))
            stream = stack.enter_context(gzip.open(work / 'pictures.gz', 'wt', newline='', compresslevel=1))
            video = csv.writer(stream)
            video.writerow(('stage', 'tick', 'field', 'sha256'))
        s = previous_tick = 0
        for f in range(1, LAST_FRAME + 1):
            if f == stages[0].last_fields[0] - 1:
                # Both machines now stop after the last visible line, before the next input poll.
                game._ask('sample-phase field-end')
            pad_field = f
            if f >= 2980:
                overlay = signatures.get(game.read(0x060e0000, 16))
                scene = game.read(0x0608da80, 1)[0]
                if s == 6 and scene == 5:
                    report['clear_score'] = game.read32(0x060bda30)
                    break
                if scene == 6 and overlay == s + 1 and overlay <= 6:
                    if s:
                        report['clear_score'] = game.read32(0x060bda30)
                    s = overlay
                    stage = stages[s - 1]
                    entry = f
                    initial_rng = game.read32(0x06078834)
                    seed = stage.updates[0].rng
                    seeded = False
                    previous_tick = 0
                    report = dict(stage=s, reference_updates=len(stage.updates), paired=0, extra=0,
                                  reference_seed=seed, reference_clear_score=stage.clear_score,
                                  differences={}, first_differences={})
                    reports.append(report)
                if s and scene == 6 and overlay == s:
                    stats = game.read(0x060bd99c, 0x98)
                    tick = int.from_bytes(stats[12:16], 'big')
                    pad_field = stage.entry + f - entry
                    if not seeded:
                        rng = game.read32(0x06078834)
                        if rng != initial_rng:
                            if tick > 1:
                                raise ValueError(f'Missed the Stage {s} clock seed.')
                            report['native_seed_before_sync'] = rng
                            if rng != seed:
                                game.write(0x06078834, seed.to_bytes(4, 'big'))
                            seeded = True
                    if tick:
                        pad_field = stage.last_fields[min(tick, len(stage.updates)) - 1]
                    if tick > previous_tick:
                        previous_tick = tick
                        if tick > len(stage.updates):
                            report['extra'] += 1
                        else:
                            expected = stage.updates[tick - 1]
                            observed = player(stats, game.read)
                            report['paired'] += 1
                            for key, a, b in zip(State._fields, observed, expected):
                                if a != b:
                                    report['differences'][key] = report['differences'].get(key, 0) + 1
                                    report['first_differences'].setdefault(key, dict(tick=tick, native=a, original=b))
                        if video:
                            image = game.frame()
                            if (image.width, image.height) != (352, 224):
                                raise ValueError(f'Unexpected native dimensions on Stage {s}, update {tick}.')
                            video.writerow((s, tick, f, hashlib.sha256(image.rgb).hexdigest()))
            held = tape[pad_field]
            if held != last_pad:
                game.pad(held)
                last_pad = held
            game.step()
        else:
            raise ValueError('Native campaign did not reach the ending.')
        if video:
            stream.close()
            (work / 'pictures.gz').replace(args.video_out)
    if len(reports) != 6 or any('native_seed_before_sync' not in row for row in reports):
        raise ValueError('The native trace did not complete six seeded stages.')
    for row in reports:
        row['missing'] = row['reference_updates'] - row['paired']
        print(f"Stage {row['stage']}: {row['clear_score']:,} points "
              f"(original {row['reference_clear_score']:,}), {row['paired']:,} paired updates, "
              f"{row['differences'].get('score', 0):,} score differences.", flush=True)
    args.out.write_text(json.dumps(dict(ship=args.ship, stages=reports), indent=2) + '\n')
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
        if mode == 'compare':
            sub.add_argument('--video-out', type=Path, help='Write per-update RGB hashes for stv_campaign_video.py compare')
    args = cli.parse_args()
    args.out.parent.mkdir(parents=True, exist_ok=True)
    if args.mode == 'record':
        record(args)
    else:
        raise SystemExit(int(compare(args)))
