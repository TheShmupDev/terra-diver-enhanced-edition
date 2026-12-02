"""Record and compare a Rev A Saturn campaign, including the final boss and stage results."""
import argparse
import csv
import gzip
import hashlib
import json
import os
import struct
import tempfile
from pathlib import Path

from campaign import campaign_input
from reference import Core, INTRO, OPTIONS, ROOT, presses

STAGES = ('STG_B', 'STG_O', 'STG_C', 'STG_A', 'STG_S', 'STG_L')
MENU = {
    1: '',
    2: '3320:RIGHT,3330:',
    3: '3300:RIGHT,3310:,3340:RIGHT,3350:',
}
COLUMNS = ('field', 'stage', 'tick', 'clock', 'pad', 'ship', 'lives', 'bombs',
           'score', 'pos_x', 'pos_y', 'rng', 'draw_count', 'spawned', 'destroyed',
           'enemy_state', 'enemy_positions', 'enemy_damage', 'enemy_records', 'rank')
BUTTONS = ((0x8000, 'RIGHT'), (0x4000, 'LEFT'), (0x2000, 'DOWN'), (0x1000, 'UP'),
           (0x0800, 'START'), (0x0400, 'A'), (0x0200, 'C'), (0x0100, 'B'),
           (0x0080, 'R'), (0x0040, 'X'), (0x0020, 'Y'), (0x0010, 'Z'), (0x0008, 'L'))


def enemy_digests(pool):
    # The original allocator at 06007E30 scans 48 slots with a 192-byte stride.
    # Include the slot number so moving an otherwise identical entity is visible.
    state = bytearray()
    positions = bytearray()
    damage = bytearray()
    records = bytearray()
    for slot in range(48):
        enemy = pool[slot * 192:(slot + 1) * 192]
        if not enemy[0]:
            continue
        key = bytes([slot])
        state.extend(key + enemy[:8])
        positions.extend(key + enemy[0x34:0x40])
        damage.extend(key + enemy[0x80:0xa0])
        records.extend(key + enemy)
    return tuple(hashlib.blake2b(block, digest_size=16).hexdigest()
                 for block in (state, positions, damage, records))


def values(read, stats, field, stage):
    tick = int.from_bytes(stats[0x0c:0x10], 'big')
    clock_ptr = int.from_bytes(read(0x060D9B94, 4), 'big')
    clock = int.from_bytes(read(clock_ptr, 4), 'little')
    return (field, stage, tick, clock, int.from_bytes(stats[0x80:0x82], 'big'),
            stats[0x56], stats[0x8c], stats[0x8e], int.from_bytes(stats[0x94:0x98], 'big'),
            *struct.unpack_from('>ii', stats, 0x2c), int.from_bytes(read(0x0607AD6C, 4), 'big'),
            int.from_bytes(read(0x060B59BE, 2), 'big'), *struct.unpack('>II', read(0x060D3DBC, 8)),
            *enemy_digests(read(0x06087AF8, 48 * 192)), int.from_bytes(read(0x06090120, 4), 'big'))


def signatures():
    return {(ROOT / 'private/modules' / (name + '.BIN')).read_bytes()[:32]: name
            for name in (*STAGES, 'STG_E')}


def credit_reset(previous_tick, previous_stock, stats):
    # The game can start another credit in the same overlay after losing the last ship.
    return bool(previous_tick) and previous_stock == 0 and stats[0x8c] > 0 and not any(stats[0xc:0x10])


def combat_start_field(combat_delay_fields):
    if combat_delay_fields < 0:
        raise ValueError('Combat input delay must be zero or more refreshes.')
    # The campaign's first combat input (script field 2980) reaches the disc on field 4871.
    return 4871 + combat_delay_fields


def record(core_file, bios, cue, ship, target, alternate_weapons=False, unassisted=False, *, steady_fire=False,
           cpu_cache='auto', combat_delay_fields=0):
    stage_ids = signatures()
    intro = presses(INTRO + (',' + MENU[ship] if MENU[ship] else ''))
    route = presses(campaign_input(alternate_weapons, steady_fire=steady_fire))
    combat_start = combat_start_field(combat_delay_fields)
    stages_seen = []
    stage = None
    previous_tick = previous_stock = None
    with tempfile.TemporaryDirectory() as saves, gzip.open(target, 'wt', newline='', compresslevel=2) as output:
        (Path(saves) / (cue.stem + '.smpc')).write_bytes(bytes.fromhex('01 19 97 21 28 11 59 33 00 00 00 00'))
        options = dict(OPTIONS, beetle_saturn_autortc='disabled', beetle_saturn_cpucache_emumode=cpu_cache)
        core = Core(str(core_file), str(bios), str(cue), options=options, save_dir=saves)
        writer = csv.writer(output)
        writer.writerow(COLUMNS + (('controller',) if unassisted else ()))
        try:
            for field in range(1, 160001):
                for port, buttons in (intro.get(field, ()) if field < combat_start
                                      else route.get(field - combat_start + 2980, ())):
                    core.pads[port] = buttons
                if not unassisted and field >= combat_start - 1:
                    core.write(0x060C55AC, b'\x03')
                core.run()
                core.audio.clear()
                if field < 3900:
                    continue
                current = stage_ids.get(core.read(0x060E0000, 32))
                if current == 'STG_E' and stages_seen and (unassisted or stages_seen == list(STAGES)):
                    return
                if current in STAGES and current != stage:
                    if current != STAGES[len(stages_seen)]:
                        raise RuntimeError(f'Unexpected stage {current} at field {field}.')
                    stage = current
                    previous_tick = previous_stock = None
                    stages_seen.append(stage)
                    print(f'Ship {ship} entered {stage} at field {field}.', flush=True)
                if stage is None:
                    continue
                stats = core.read(0x060C5520, 0xa0)
                if unassisted:
                    if current == stage and credit_reset(previous_tick, previous_stock, stats):
                        return
                    previous_tick = int.from_bytes(stats[0xc:0x10], 'big')
                    previous_stock = stats[0x8c]
                if field == combat_start - 1 and (stats[0x56] != ship or int.from_bytes(stats[0x94:0x98], 'big') != 0):
                    raise RuntimeError('The original disc did not start the expected ship with zero score.')
                sample = values(core.read, stats, field, stage)
                if unassisted:
                    sample += (sum(bit for bit, name in BUTTONS if name in core.pads[0]),)
                writer.writerow(sample)
        finally:
            core.close()
    raise RuntimeError('The original replay did not reach the ending.')


def reference_stages(path):
    """The first observed held pad belongs to this update. A later field can already contain the next input."""
    from itertools import groupby

    with gzip.open(path, 'rt', newline='') as source:
        reader = csv.reader(source)
        columns = tuple(next(reader))
        has_controller = columns[-1:] == ('controller',)
        if has_controller:
            columns = columns[:-1]
        if columns not in (COLUMNS, COLUMNS[:-1]):
            raise ValueError('Unexpected reference trace header.')
        for stage, fields in groupby(reader, key=lambda row: row[1]):
            ticks = {}
            pads = {}
            controller = {}
            seed = None
            for row in fields:
                if has_controller:
                    controller[int(row[0])] = int(row.pop())
                sample = tuple(int(x) if (i < 15 and i != 1) or columns[i] == 'rank' else x for i, x in enumerate(row))
                field, _, tick, clock, pad = sample[:5]
                if seed is None and sample[11] == clock:
                    seed = clock
                if seed is not None and tick > 0:
                    ticks.setdefault(tick, sample)
                    pads.setdefault(tick, pad)
            if seed is None or not ticks or set(ticks) != set(range(1, max(ticks) + 1)):
                raise ValueError(f'Incomplete reference updates for {stage}.')
            yield stage, seed, ticks, pads, controller


def native_replay_args(cue, ship, clock='1997-01-28T11:59:48'):
    # Send ordinary controller transitions. The original menu selects the ship.
    intro = [s for s in campaign_input().split(',') if int(s.partition(':')[0]) < 2980]
    intro += {1: [], 2: ['2010:RIGHT', '2018:'],
              3: ['2008:RIGHT', '2015:', '2032:RIGHT', '2040:']}[ship]
    intro.extend(('2980:A', '2982:'))
    intro.sort(key=lambda s: int(s.partition(':')[0]))
    return ['--headless', '--accurate-drive', '--cue', str(cue), '--save', '-',
            '--clock', clock, '--input', ','.join(intro),
            '--settings', str(ROOT / 'qa/original-video.ini')]


def compare(binary, cue, reference, ship, output, unassisted=False, sample=None, on_ending=None):
    from saturnrecomp import agent

    args = native_replay_args(cue, ship)
    stage_ids = signatures()
    reports = {}
    stages = iter(reference_stages(reference))
    following = None
    current = None
    previous_tick = previous_stock = None
    last_pad = None
    assisted = False
    with tempfile.TemporaryDirectory() as tmp, agent.start(str(binary), args, tmp) as run:
        def set_pad(pad):
            nonlocal last_pad
            if pad is not None and pad != last_pad:
                run.pad('+'.join(name for bit, name in BUTTONS if pad & bit))
                last_pad = pad

        run.step(3200 - run.vblank)
        for field in range(3200, 160001):
            if run.vblank != field:
                run.step()
            stage = stage_ids.get(run.read(0x060E0000, 32))
            stats = None
            if unassisted and current is not None and stage == current:
                stats = run.read(0x060C5520, 0xa0)
                if credit_reset(previous_tick, previous_stock, stats):
                    stage = 'STG_E'
            if stage == 'STG_E' and current is None:
                continue
            if stage != current and stage in (*STAGES, 'STG_E'):
                if current is not None:
                    missing = sorted(expected.keys() - seen)
                    report['missing_updates'] = len(missing)
                    if missing:
                        report['missing_update_ids'] = missing
                    report['final_score'] = last_score
                    report['reference_final_score'] = expected[max(expected)][8]
                    output.write_text(json.dumps(reports, indent=2) + '\n')
                    print(f'Ship {ship} {current}: {len(seen):,} updates, score {last_score:,} '
                          f'(Saturn {report["reference_final_score"]:,}).', flush=True)
                if stage == 'STG_E':
                    if following is not None or next(stages, None) is not None:
                        raise RuntimeError('Native run ended before the reference.')
                    if not unassisted and list(reports) != list(STAGES):
                        raise RuntimeError('Ending reached before all six combat stages.')
                    if on_ending is not None:
                        on_ending(run)
                    break
                label, seed, expected, pads, controller = following or next(stages)
                if unassisted and not controller:
                    raise ValueError('Record with --unassisted to capture controller inputs during continues.')
                field_offset = None
                following = None
                final_tick = max(expected)
                if label != stage or expected[1][5] != ship:
                    raise ValueError(f'Reference ship or stage differs at {stage}.')
                if current is not None:
                    # The previous stage supplied the first latched input.
                    # During the load the next SMPC poll can sample the second.
                    set_pad(pads[2])
                current = stage
                clock_ptr = run.read32(0x060D9B94)
                seeded = False
                seen = set()
                last_score = 0
                report = reports[stage] = dict(updates=0, extra_updates=0, mismatches={},
                                                repeated_fields=0, reference_repeated_fields=0)
                previous_tick = previous_stock = None
                previous_field = None
            if current is None:
                continue
            if not seeded:
                if run.read32(0x0607AD6C) != seed:
                    run.write(clock_ptr, seed.to_bytes(4, 'little'))
                    continue
                seeded = True
            if stats is None:
                stats = run.read(0x060C5520, 0xa0)
            previous_stock = stats[0x8c]
            tick = int.from_bytes(stats[0xc:0x10], 'big')
            pad = pads.get(tick + 2)
            if tick in (final_tick - 1, final_tick) and current != STAGES[-1]:
                # The pad can stay latched across a disc load. Set the next
                # stage's first input as soon as this stage consumes its last.
                if following is None:
                    following = next(stages, None)
                if following is not None:
                    pad = following[3][1]
            if unassisted:
                # Gameplay stops advancing the counter on the continue screen. The
                # controller still changes every field and can dismiss that screen.
                if field_offset is None and tick in expected:
                    field_offset = expected[tick][0] - field
                if field_offset is not None:
                    pad = controller.get(field + field_offset + 1, pad)
            set_pad(pad)
            if tick and tick not in seen:
                seen.add(tick)
                obs = values(run.read, stats, field, stage)
                last_score = obs[8]
                if sample is not None:
                    sample(stage, tick, run)
                ref = expected.get(tick)
                if ref is None:
                    report['extra_updates'] += 1
                else:
                    report['updates'] += 1
                    for i in range(4, len(ref)):
                        if obs[i] != ref[i]:
                            item = report['mismatches'].setdefault(COLUMNS[i], dict(
                                count=0, tick=tick, native_field=field, reference_field=ref[0],
                                native=obs[i], reference=ref[i]))
                            item['count'] += 1
                    if previous_tick is not None and tick == previous_tick + 1:
                        interval = field - previous_field
                        original_interval = ref[0] - expected[previous_tick][0]
                        report['repeated_fields'] += interval - 1
                        report['reference_repeated_fields'] += original_interval - 1
                        if interval != original_interval:
                            item = report['mismatches'].setdefault('field_interval', dict(
                                count=0, tick=tick, native_field=field, reference_field=ref[0],
                                native=interval, reference=original_interval))
                            item['count'] += 1
                    previous_field, previous_tick = field, tick
            # Same test assistance on both machines, immediately before the
            # next field. No gameplay result is copied from the reference.
            if not unassisted and current == STAGES[0] and tick >= 458:
                assisted = True
            if assisted:
                run.write(0x060C55AC, b'\x03')
        else:
            raise RuntimeError('Native replay did not reach the ending.')
    output.write_text(json.dumps(reports, indent=2) + '\n')
    return all(not r['mismatches'] and not r['extra_updates'] and not r['missing_updates']
               and r['repeated_fields'] == r['reference_repeated_fields'] for r in reports.values())


if __name__ == '__main__':
    cli = argparse.ArgumentParser(description=__doc__)
    sub = cli.add_subparsers(dest='mode', required=True)
    for mode, files in [('record', ('core', 'bios', 'cue')), ('compare', ('binary', 'cue', 'reference'))]:
        parser = sub.add_parser(mode)
        for file in files:
            parser.add_argument(file, type=Path)
        parser.add_argument('ship', type=int, choices=(1, 2, 3))
        parser.add_argument('output', type=Path)
        parser.add_argument('--unassisted', action='store_true',
                            help='use the normal life stock and follow the credit through game over or the ending')
        if mode == 'record':
            parser.add_argument('--cpu-cache', choices=('auto', 'data', 'full'), default='auto',
                                help='Beetle SH-2 cache mode for this recording (default: per-game setting)')
            parser.add_argument('--combat-delay-fields', type=int, default=0,
                                help='delay the combat input schedule for a startup alignment experiment')
            controls = parser.add_mutually_exclusive_group()
            controls.add_argument('--alternate-weapons', action='store_true',
                                help='also use the C button, move vertically and bomb throughout the run')
            controls.add_argument('--steady-fire', action='store_true', help='hold A throughout combat')
    args = cli.parse_args()
    if args.mode == 'record':
        # Publish the capture only after the game reaches its ending.
        with tempfile.TemporaryDirectory(dir=args.output.parent) as work:
            capture = Path(work) / 'campaign.csv.gz'
            record(args.core.resolve(), args.bios.resolve(), args.cue.resolve(), args.ship, capture,
                   args.alternate_weapons, args.unassisted, steady_fire=args.steady_fire,
                   cpu_cache=args.cpu_cache, combat_delay_fields=args.combat_delay_fields)
            os.replace(capture, args.output)
    else:
        if not compare(args.binary.resolve(), args.cue.resolve(), args.reference, args.ship, args.output,
                       args.unassisted):
            raise SystemExit('Gameplay differences found. See ' + str(args.output))
