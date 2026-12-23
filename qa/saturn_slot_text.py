"""Check Saturn lettering on cold slot loads and the following stage."""
import argparse
from hashlib import sha256
from pathlib import Path
import sys
import tempfile

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'vendor/saturn-recomp/src'))
from saturnrecomp import agent
from saturn_boss_text import route as boss_route
from saturn_stage6_text import route as zodian_route


# Reviewed RGB frames. A correct font checksum alone can still leave the
# wrong tile map, or the wrong source graphics for the next stage.
# Each row is the warning, result, next stage in the other language and a
# second load made while the warning was already on screen.
PICTURES = {
    'english': ('46649c4c57194b58', 'a7973b9d4534b6c3', '66f23b18ebb84e60', 'd8c961efa3f0cdd2'),
    'japanese': ('d4eb39cfafa59e4f', '7511b30f60f3d62d', '51b7d5d6d1422222', '9170fc108e077685'),
}


# Stage 1 through 6, taken with a same-language slot, 320 fields after Retry.
BRIEFINGS = {
    'english': ('56bf552242aa460f', '44768dfb78530374', '5feb58978c61b968',
                '91b214875b4f6974', 'aebcac8d23d984b9', '4cc50456fa8a771e'),
    'japanese': ('8d85ddd51212726f', 'a0382f2b3fb6ead5', 'da2e3e58c7c2da8d',
                 '799e91959348c030', '016408e263201fbf', '994a69ac6d9684c9'),
}


def check_briefings(engine, args, work, target):
    # A stage jump from a slot can skip pilot selection and its graphics load.
    # Compare to independent same-language runs and repeat from each checkpoint.
    for stage, expected in enumerate(BRIEFINGS[target], 1):
        out = work / f'{target}-stage-{stage}'
        with agent.start(str(engine), args, str(out)) as game:
            if game._ask('player-state load 3') != 'ok':
                raise AssertionError('Failed to load the early Stage 1 slot')
            game.step()
            game.step(10)
            if game._ask(f'practise-stage {stage} 117 4 0 10 stage repeat 1') != 'ok':
                raise AssertionError(f'Stage {stage} Practise unavailable')
            for _ in range(80):
                game.step(32)
                try:
                    game._ask('player-state retry')
                    break
                except agent.AgentError:
                    continue
            else:
                raise AssertionError(f'Stage {stage} checkpoint unavailable')
            for attempt in (1, 2):
                if attempt == 2 and game._ask('player-state retry') != 'ok':
                    raise AssertionError(f'Stage {stage} retry failed')
                game.step()
                game.step(320)
                frame = game.frame()
                actual = sha256(frame.rgb).hexdigest()[:16]
                if actual != expected:
                    frame.save_png(out / 'failure.png')
                    raise AssertionError(f'{target} Stage {stage} briefing on attempt {attempt}: '
                                         f'expected {expected}, got {actual}')
    print(f'All six {target} Practise briefings and retries matched after a language change.', flush=True)


def check_older_slots(engine, cue, root, stage):
    work = root / f'older-{stage}'
    work.mkdir()
    if stage == 6:
        args, fields = zodian_route(engine, cue, 'english', work)
    else:
        args, fields = boss_route(engine, cue, stage, 'english', work)
    # Simulate slots from releases predating the fix, without shipping saved
    # disc data. Use the real graphics left behind by Continue in this stage.
    args[args.index('--save') + 1] = work / 'backup'
    # The routes list the fields before and after Continue, then each message.
    _, resumed, *messages = fields
    address = 0x25e78000
    with agent.start(str(engine), list(map(str, args[1:])), str(work)) as game:
        game.step(resumed - game.vblank)
        stale = game.read(address, 0x5800)
        expected = {}
        for slot, field in enumerate(messages, 1):
            game.step(field - game.vblank)
            correct = game.read(address, len(stale))
            game.write(address, stale)
            if game._ask(f'player-state save {slot}') != 'ok':
                raise AssertionError(f'Stage {stage} field {field} save failed')
            game.step(3)
            broken = game.frame().rgb
            game.write(address, correct)
            expected[slot] = game.frame().rgb
            if broken == expected[slot]:
                raise AssertionError(f'Stage {stage} field {field} did not exercise visible text')

    # Restart with a clean host font cache. The same field should look exactly
    # as it did with a healthy bank, including on the first caption after load.
    with agent.start(str(engine), list(map(str, args[1:args.index('--practise')])),
                     str(work / 'cold')) as game:
        for slot, field in enumerate(messages, 1):
            if game._ask(f'player-state load {slot}') != 'ok':
                raise AssertionError(f'Stage {stage} field {field} load failed')
            game.step()
            game.step(field + 3 - game.vblank)
            if game.frame().rgb != expected[slot]:
                raise AssertionError(f'Stage {stage} field {field} older slot lettering changed')
    print(f'Saturn Stage {stage} older slot checks passed ({len(messages)}).', flush=True)


def verify(engine, cue, root):
    for source in ('english', 'japanese'):
        work = root / source
        work.mkdir(parents=True)
        settings = work / 'settings.ini'
        args = ['--cue', str(cue), '--fast-drive', '--headless', '--clock', '1997-01-28T12:00:00',
                '--save', str(work / 'backup'), '--settings', str(settings)]
        campaign = [*args, '--cheat', 'SOQ:060C55AC=03', '--cheat', 'SOQ:060C55AE=07', '--cheat', 'SOQ:060C5572=05']

        def select(language):
            settings.write_text('[display]\ncrt_filter=off\nearly_sprites=false\n'
                                f'[game]\nlanguage={language}\nsaturn_difficulty=5\n'
                                'prevent_arcade_slowdown=true\nscoring_fixes=false\n')

        select(source)
        inputs = '1450:START,1460:,1670:START,1680:,1850:A,1860:,2050:A,2060:,2290:A,2300:'
        with agent.start(str(engine), [*campaign, '--input', inputs], str(work / 'save')) as game:
            for slot, field in [(3, 3300), (1, 6730), (2, 7350)]:
                game.step(field - game.vblank)
                if game._ask(f'player-state save {slot}') != 'ok':
                    raise AssertionError(f'{source} save {slot} failed')
                game.step(10)

        # A slot load rewinds the input tape. Schedule each event once so a
        # repeated load has the same presses as the first run.
        fire = ','.join(f"{field}:{'A+B' if i % 2 == 0 else 'A'}"
                        for i, field in enumerate(range(6731, 9227, 32)))
        for target in (('japanese',) if source == 'english' else ('english', 'raizing')):
            select(target)
            if target in BRIEFINGS:
                check_briefings(engine, args, work, target)
            with agent.start(str(engine), [*campaign, '--input', fire], str(work / target)) as game:
                def check(index):
                    frame = game.frame()
                    actual = sha256(frame.rgb).hexdigest()[:16]
                    if actual != PICTURES[source][index]:
                        frame.save_png(work / target / f'failure-{game.vblank}.png')
                        raise AssertionError(f'{source} to {target}, field {game.vblank}: '
                                             f'expected {PICTURES[source][index]}, got {actual}')

                def load(slot):
                    if game._ask(f'player-state load {slot}') != 'ok':
                        raise AssertionError(f'{source} load {slot} failed')
                    game.step()

                def advance(field):
                    game.step(field - game.vblank)
                    if game.vblank != field:
                        raise AssertionError(f'{source} to {target}: missed field {field}')

                # Follow the normal campaign path through Gambiter into Stage 2.
                load(1)
                for index, field in enumerate((7307, 8363, 9227)):
                    advance(field)
                    check(index)
                load(2)
                advance(7387)
                check(3)
                load(1)
                advance(8363)
                check(1)
            print(f'Saturn {source} to {target} slot warning, result, Stage 2 and mid-warning load passed.',
                  flush=True)

    for stage in range(1, 7):
        check_older_slots(engine, cue, root, stage)


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('engine', type=Path)
    parser.add_argument('cue', type=Path)
    args = parser.parse_args()
    with tempfile.TemporaryDirectory() as tmp:
        verify(args.engine.resolve(), args.cue.resolve(), Path(tmp))
