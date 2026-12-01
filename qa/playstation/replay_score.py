"""Compare Ōbu's score through a continuous seven-stage SLPS-01172 Special Mode credit."""
import argparse
import csv
import ctypes
from dataclasses import dataclass, field
import hashlib
import multiprocessing
import os
from pathlib import Path
import subprocess
import tempfile
import tomllib

from rank import Original, ROOT, qa_executable
from replay_rank import BUTTONS, PlayStation, menu
from tools.editions import verify_cue

# Start at the title and select Ōbu. Hold Rapid after confirming the pilot.
INTRO = {**menu(1), 1900: 'CIRCLE'}
NATIVE_INTRO = {**menu(1, native=True), 2340: 'CIRCLE'}
MAX_FRAMES = 220000


def award_cases(original):
    # The common AC overlay credits the two players independently. Use the
    # retail instructions as the oracle, including their multiplier display.
    p1, p2 = 0x8004e230, 0x8004e234
    entity = 0x801ea000
    hit_flags, ordinal = entity + 0xd0, entity + 0xdc
    multiplier, display_time = 0x8011cbc0, 0x8011cbc4
    web_hits = [(8, target) for target in range(1, 10)]
    original.write(0x8004e058, 0)  # disable score extends in these isolated calls
    original.write(0x8004e05c, 0)
    for disabled in (0, 0x80):
        original.write(0x8004e2b0, disabled)
        for players in range(4):
            original.write(p1, 12340)
            original.write(p2, 56780)
            for mode, count in [(0, 0), (0x10, 0)] + web_hits:
                original.case()
                original.write(hit_flags, mode | players)
                original.write(ordinal, count, 1)
                original.write(multiplier, 0)
                original.write(display_time, 0)
                original.call(0x800d586c, p1, p2, hit_flags, multiplier, display_time,
                              args=(entity, 1040))
            original.case()
            original.write(hit_flags, players)
            original.call(0x800d5a20, p1, p2, args=(entity, 1000))
            original.case()
            original.write(entity + 3, players, 1)
            original.call(0x800d5c4c, p1, p2, args=(entity,))
            original.case()
            original.write(0x8004e2bc, players << 4)
            original.call(0x800d5b38, p1, p2, args=(100000,))


def reference_rows(cue, core, bios_dir, work, web):
    game = PlayStation(str(core), str(bios_dir), str(cue), ports=1, save_dir=str(work),
                      options={'pcsx_rearmed_bios': 'auto', 'pcsx_rearmed_show_bios_bootlogo': 'disabled',
                               'pcsx_rearmed_drc': 'disabled', 'pcsx_rearmed_region': 'NTSC'})
    try:
        ram = game.lib.retro_get_memory_data(2)
        if not ram or game.lib.retro_get_memory_size(2) != 0x200000:
            raise ValueError('Expected 2 MiB of PlayStation RAM.')
        signature, scene, stage, clock, score, player, rng, bios_rand = (
            ctypes.c_uint32.from_address(ram + a)
            for a in (0xd7194, 0x4e178, 0x4e180, 0x4e010, 0x4e230, 0x4e038, 0x115d70, 0x9010))
        buttons = ctypes.c_uint32.from_address(ram + 0x4dff0)
        stock = ctypes.c_uint8.from_address(ram + 0x4df68)
        seeded = set()
        for frame in range(MAX_FRAMES):
            if frame in INTRO:
                key = INTRO[frame]
                game.pads[0] = set() if key == 'NONE' else {BUTTONS[key]}
            game.run()
            if frame <= 1714 or signature.value != 0x3c038005 or scene.value & 255 != 6:
                continue
            index, tick = stage.value, clock.value
            if index < 7:
                if tick == 0 and index not in seeded and rng.value:
                    rng.value, bios_rand.value = 17947, 1176224989
                    seeded.add(index)
                if tick >= 64 and player.value and not stock.value:
                    stock.value = 1
                if web and frame >= 1900:
                    phase = tick % 384
                    if tick < 64 or (index == 6 and tick >= 3072) or phase < 128:
                        game.pads[0] = {BUTTONS['CIRCLE']}
                    elif phase < 320:
                        game.pads[0] = {1}  # Square: Shot/Web
                    else:
                        game.pads[0] = set()
            if index == 7 and seeded != set(range(7)):
                raise ValueError('Missing a stage-entry seed before the seventh clear.')
            yield index, tick, score.value, buttons.value
            if index == 7:
                return
        raise ValueError('Original disc did not clear all seven stages.')
    finally:
        game.close()


def record_reference(trace, cue, core, work, web):
    with trace.open('w', newline='') as out:
        csv.writer(out).writerows(reference_rows(cue, core, work, work, web))


@dataclass
class Stage:
    scores: list[int] = field(default_factory=list)
    awards: list[int] = field(default_factory=list)
    buttons: list[int] = field(default_factory=list)
    active_fields: int = 0


def stage_scores(rows):
    """Keep the first observation at every tick and every score change between samples."""
    stages = []
    current = Stage()
    total = 0
    for stage, tick, score, buttons in rows:
        if stage == len(stages) + 1 and current.scores:
            if score != total or len(current.awards) < 2:
                raise ValueError(f'Incomplete clear or carry-over on stage {stage}.')
            stages.append(current)
            current = Stage()
            if stage == 7:
                return stages
        if stage != len(stages):
            raise ValueError(f'Unexpected stage index {stage} after {len(stages)} clears.')
        # The stage index advances during loading, before the game resets its clock.
        if not current.scores and score != total:
            raise ValueError(f'Stage {stage + 1} did not carry the previous score.')
        if not current.scores and tick:
            continue
        if tick:
            current.active_fields += 1
        if tick == len(current.scores):
            current.scores.append(score)
            current.buttons.append(buttons)
        elif tick != len(current.scores) - 1:
            raise ValueError(f'Skipped or reversed game clock on stage {stage + 1}, tick {tick}.')
        if not current.awards or score != total:
            current.awards.append(score)
        total = score
    raise ValueError('Missing the transition after the seventh stage clear.')


def controller_script(path, stages):
    # Use the buttons sampled by the disc. The two runtimes can poll a pad
    # on opposite sides of a refresh; issuing the same host-frame input then
    # fires different volleys. Feed only physical button presses to the port.
    with path.open('w') as out:
        for stage, ref in enumerate(stages):
            previous = 0x20
            print(stage, 0, 'dfff', file=out)
            for tick in range(64, len(ref.buttons)):
                held = ref.buttons[tick]
                if held == previous:
                    continue
                word = {0: 'ffff', 0x20: 'dfff', 0x80: '7fff'}[held]
                print(stage, tick - 1, word, file=out)
                previous = held


def compare(native, original):
    for stage, (run, ref) in enumerate(zip(native, original, strict=True), 1):
        if len(run.scores) != len(ref.scores):
            raise ValueError(f'Stage {stage} ended at gameplay tick {len(run.scores) - 1}, '
                             f'the original ended at {len(ref.scores) - 1}.')
        for tick in range(64, len(ref.buttons)):
            if run.buttons[tick] != ref.buttons[tick]:
                raise ValueError(f'Stage {stage}, tick {tick}: different controller sample '
                                 f'(native {run.buttons[tick]:x}, original {ref.buttons[tick]:x}).')
        if run.awards != ref.awards:
            index = next((i for i, (a, b) in enumerate(zip(run.awards, ref.awards)) if a != b),
                         min(len(run.awards), len(ref.awards)))
            raise ValueError(f'Stage {stage}, score change {index}: native {run.awards[index:index+1]}, '
                             f'original {ref.awards[index:index+1]}.')
        for tick, (a, b) in enumerate(zip(run.scores, ref.scores, strict=True)):
            if a != b:
                raise ValueError(f'Stage {stage}, tick {tick}: native {a}, original {b}.')
        print(f'Stage {stage}: {run.awards[-1]:,} points, {len(run.awards)-1:,} score changes, '
              f'clear tick {len(run.scores) - 1}, active display fields '
              f'{run.active_fields} native / {ref.active_fields} original.', flush=True)


def run(args, route):
    project = args.project.resolve()
    config = project / 'game.toml'
    cue = project / tomllib.loads(config.read_text())['game']['disc']
    verify_cue(cue)
    bios = args.bios.read_bytes()
    if hashlib.sha1(bios).hexdigest() != 'b05def971d8ec59f346f2d9ac21fb742e3eb6917':
        raise ValueError('Expected the Japanese SCPH-5500 BIOS.')
    with tempfile.TemporaryDirectory() as tmp:
        work = Path(tmp)
        (work / 'scph5500.bin').write_bytes(bios)
        native = qa_executable(args.binary, work)
        pad = work / 'inputs.txt'
        pad.write_text(''.join(f'{f} {key}\n' for f, key in sorted(NATIVE_INTRO.items())))
        trace = work / 'scores.csv'
        env = dict(os.environ, TERRA_SCORE_CSV=str(trace), SDL_AUDIODRIVER='dummy')
        cases = work / 'award-cases.txt'
        with cases.open('w', encoding='ascii') as output:
            oracle = Original(cue, output)
            award_cases(oracle)
        env['TERRA_SCORE_CASES'] = str(cases)
        # A libretro core can change its host's signal/debug state on macOS.
        # Keep it out of the process that launches and waits for the native game.
        recording = work / 'reference.csv'
        process = multiprocessing.get_context('spawn').Process(
            target=record_reference, args=(recording, cue, args.core.resolve(), work, route == 'web'))
        process.start()
        process.join()
        if process.exitcode != 0:
            raise RuntimeError(f'PlayStation reference exited with status {process.exitcode}.')
        with recording.open(newline='') as stream:
            reference = stage_scores(tuple(map(int, row)) for row in csv.reader(stream))
        env.pop('TERRA_SCORE_INPUT', None)
        if route == 'web':
            controls = work / 'combat.txt'
            controller_script(controls, reference)
            env['TERRA_SCORE_INPUT'] = str(controls)
        with (work / 'native.log').open('w') as log:
            result = subprocess.run([native, '--game', config, '--disc', cue, '--no-launcher', '--hidden-window',
                                     '--renderer', 'software', '--memcard-dir', work / 'cards', '--input-script',
                                     pad, '--exit-at-frame', str(MAX_FRAMES)], env=env, cwd=work,
                                    stdout=log, stderr=subprocess.STDOUT)
        expected = f'PlayStation score: {oracle.cases} cases, {oracle.checks} matching reads'
        if result.returncode or expected not in (work / 'native.log').read_text(errors='replace').splitlines():
            raise RuntimeError((work / 'native.log').read_text(errors='replace')[-2000:])
        with trace.open() as stream:
            scores = stage_scores(tuple(map(int, row)) for row in csv.reader(stream))
        print(f'Ōbu, {route} route', flush=True)
        compare(scores, reference)
        print(expected)


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('binary', type=Path, help='native QA executable built with rank.cmake')
    parser.add_argument('core', type=Path, help='PCSX ReARMed libretro core')
    parser.add_argument('bios', type=Path, help='Japanese SCPH-5500 BIOS')
    parser.add_argument('--project', type=Path, default=ROOT / 'private/psx-special/TerraDiverSpecial')
    parser.add_argument('--route', choices=('rapid', 'web', 'both'), default='both')
    args = parser.parse_args()
    for route in ('rapid', 'web') if args.route == 'both' else (args.route,):
        run(args, route)
