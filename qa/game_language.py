"""Exercise all three language choices across the Sega editions and Enhanced."""
import argparse
from hashlib import sha256
from pathlib import Path
import subprocess
import tempfile

from PIL import Image

from option_persistence import game as cabinet_route, saturn as options_route
from stv_accuracy import agent, CLOCK
from saturn_slot_text import verify as check_saturn_slots


def check_region(png, rect, expected, colour=None):
    with Image.open(png) as frame:
        crop = frame.convert('RGB').crop(rect)
        pixels = crop.tobytes()
        if colour is not None:
            # Isolate the lettering from the scrolling background.
            pixels = bytes(crop.getpixel((x, y)) == colour
                           for y in range(crop.height) for x in range(crop.width))
    actual = sha256(pixels).hexdigest()[:16]
    if actual != expected:
        raise AssertionError(f'{png.parent.name}/{png.name} {rect}: expected {expected}, got {actual}')


def step_to_boss(game, edition):
    assert game._ask('practise-stage 1 117 4 0 10 boss repeat 1') == 'ok'
    for _ in range(150):
        game.step(120)
        try:
            game._ask('player-state retry')
            break
        except agent.AgentError:
            continue
    else:
        raise AssertionError(edition + ' boss checkpoint unavailable')
    game.step()
    game.step(144)


def check_options(saturn, cue, settings, out):
    # Traverse the original menu, including a selection change on each page.
    args = ['--cue', str(cue), '--fast-drive', '--headless', '--clock', CLOCK,
            '--save', '-', '--settings', str(settings), '--input', ','.join(options_route(None)[0])]
    with agent.start(str(saturn), args, str(out)) as game:
        def tap(button, wait=20):
            game.pad(button)
            game.step(4)
            game.pad('')
            game.step(wait)

        def check(label, rect, fingerprint):
            path = out / (label + '.png')
            game.frame().save_png(path)
            check_region(path, rect, fingerprint)

        game.step(2076 - game.vblank)
        check('options', (14, 30, 132, 66), '15712bc67cf70bf5')
        tap('RIGHT')
        check('difficulty', (227, 125, 340, 163), '2d971976ff71fa14')
        tap('DOWN')
        tap('A', 100)
        check('controls', (12, 22, 147, 69), '27b4b7dd91165466')
        tap('START', 160)
        tap('DOWN', 24)
        tap('RIGHT', 24)
        check('mono', (176, 167, 314, 201), '0e3010de8073256a')
        tap('DOWN')
        tap('A', 100)
        check('scores', (214, 31, 348, 82), '221f31b4e2438dca')
        tap('START', 160)
        tap('DOWN')
        tap('RIGHT', 24)
        check('sound-test', (130, 247, 276, 281), 'c9ee8e9483ef1dd5')
        tap('DOWN')
        tap('LEFT', 24)
        check('balance', (80, 324, 335, 358), '757ebfaad99d6cc3')


def check_training(saturn, cue, settings, out, full):
    args = ['--cue', str(cue), '--fast-drive', '--headless', '--clock', CLOCK,
            '--save', '-', '--settings', str(settings), '--input', '1450:START,1454:,1670:START,1674:']
    with agent.start(str(saturn), args, str(out)) as game:
        def tap(button, wait):
            game.pad(button)
            game.step(4)
            game.pad('')
            game.step(wait)

        game.step(1780 - game.vblank)
        tap('DOWN', 30)
        tap('A', 260)
        game.frame().save_png(out / 'training.png')
        check_region(out / 'training.png', (16, 24, 160, 74),
                     '9a0a7ae6d4c1a6c3' if full else 'cbf665c0dea52e27')
        tap('DOWN', 30)
        tap('A', 350)
        game.frame().save_png(out / 'pilot-file.png')
        check_region(out / 'pilot-file.png', (174, 90, 347, 295),
                     '63456b5bc395c27b' if full else '48f9ff524b60800d')


def check_arcade(arcade, cartridge, inputs, root):
    args = ['--cartridge', str(cartridge), '--headless', '--clock', CLOCK]
    settings = root / 'arcade-language.ini'
    settings.write_text('[game]\nlanguage = english\n', encoding='utf-8')
    out = root / 'cabinet-options'
    with agent.start(str(arcade), [*args, '--settings', str(settings), '--save', '-',
                     '--input', ','.join(cabinet_route(True)[0])], str(out)) as game:
        for field, rect, fingerprint in [
                (2250, (64, 10, 290, 110), '77000defae383a51'),
                (2700, (40, 10, 290, 122), 'e0102da4857c1bfc'),
                (3010, (25, 28, 320, 45), '221fc97d2371c294')]:
            game.step(field - game.vblank)
            path = out / f'{field}.png'
            game.frame().save_png(path)
            check_region(path, rect, fingerprint)

    # The slot includes the old script cursor and the font it was using.
    # Check rendered glyphs in both directions, before and during a warning.
    warnings = {'english': '6e573170b458f355', 'japanese': '6bfc243138cbda04'}
    briefings = {'english': 'cededbb7e7ddf213', 'japanese': '8f96945db64a1e33'}

    def wait_for_text(game, expected, label, timeout):
        for elapsed in range(0, timeout, 8):
            frame = game.frame()
            crop = Image.frombytes('RGB', (frame.width, frame.height), frame.rgb).crop((22, 34, 124, 50))
            # The fade can tint the brightest ink by one palette step.
            mask = bytes(min(crop.getpixel((x, y))) > 235
                         for y in range(crop.height) for x in range(crop.width))
            if sha256(mask).hexdigest()[:16] == expected:
                return
            game.step(8)
        raise AssertionError(label)

    for source, target in [('japanese', 'english'), ('english', 'japanese')]:
        profile = [*args, '--save', str(root / (source + '.eep')), '--settings', str(settings)]
        settings.write_text(f'[game]\nlanguage = {source}\n', encoding='utf-8')
        with agent.start(str(arcade), [*profile, '--input', inputs], str(root / ('save-' + source))) as game:
            game.step(3250 - game.vblank)
            while game.vblank < 7050:
                game.write(0x060bda28, b'\x08')  # Keep the idle pilot in play.
                game.step(min(200, 7050 - game.vblank))
            assert game._ask('player-state save 2') == 'ok'
            game.step(340)
            wait_for_text(game, warnings[source], source + ' original warning', 480)
            assert game._ask('player-state save 3') == 'ok'
            game.step(20)
        settings.write_text(f'[game]\nlanguage = {target}\n', encoding='utf-8')
        out = root / (source + '-to-' + target)
        with agent.start(str(arcade), profile, str(out)) as game:
            assert game._ask('player-state load 2') == 'ok'
            game.step(2)
            game.step(7390 - game.vblank)
            wait_for_text(game, warnings[target], out.name + ' new warning', 480)
            assert game._ask('player-state load 3') == 'ok'
            game.step(2)
            wait_for_text(game, warnings[source], out.name + ' saved warning', 32)
            assert game._ask('practise-stage 2 117 4 0 10 stage repeat 1') == 'ok'
            game.step(300)
            wait_for_text(game, briefings[target], out.name + ' Stage 2 briefing', 540)
    print('ST-V cabinet menus, cross-language slots and Stage 2 briefings passed.')


def verify(saturn, cue, arcade, cartridge, root):
    route = '@' + str(Path(__file__).with_name('stage1.input').resolve())
    arcade_inputs = '1950:X,1960:,2050:START,2060:,2300:A,2310:,2700:A,2800:'
    editions = [
        ('Saturn', [saturn, '--cue', cue, '--fast-drive'], route, 1960, 2630),
        ('ST-V', [arcade, '--cartridge', cartridge], arcade_inputs, 2200, 2880),
        ('Enhanced', [arcade, '--enhanced', '--cartridge', cartridge], arcade_inputs, 2200, 2880),
    ]
    settings = root / 'settings.ini'
    for language, profile in [('Japanese', '[display]\nvsync = off\n'),
                              ('Raizing English', '[game]\nlanguage = raizing\n'),
                              ('Full English', '[game]\nlanguage = english\n')]:
        settings.write_text(profile, encoding='utf-8')
        for edition, program, inputs, pilot, city in editions:
            out = root / f'{edition}-{language}'
            out.mkdir()
            english = language != 'Japanese'
            fields = [pilot]
            if english:
                fields.append(city)
                if edition == 'Saturn' and language == 'Full English':
                    fields.insert(0, 1780)
            run = subprocess.run([*program, '--headless', '--settings', settings, '--save', '-',
                                  '--clock', '1997-01-28T12:00:00', '--input', inputs,
                                  '--vblanks', str(fields[-1]), '--shot', ','.join(map(str, fields)),
                                  '--out', out], capture_output=True, timeout=180)
            if run.returncode:
                raise RuntimeError(run.stderr.decode(errors='replace')[-1800:])
            check_region(out / f'shot-{pilot}.png', (10, 164, 245, 207),
                         'ca3d778651ec8c0c' if english else '86d011e37e9b6499')
            if english:
                check_region(out / f'shot-{city}.png', (170, 114, 310, 153),
                             '39e6ef05b340b048', (248, 0, 0))
                if edition == 'Saturn' and language == 'Full English':
                    check_region(out / 'shot-1780.png', (80, 352, 275, 381),
                                 '26bc47bd871180e8', (248, 248, 248))
            if edition == 'Saturn':
                check_training(saturn, cue, settings, out / 'training', language == 'Full English')
            print(f'{edition} {language} passed.', flush=True)


    # Rev A reuses the title alphabet's VRAM for Options and stage graphics.
    # The two visits must produce identical lettering.
    out = root / 'english-options'
    inputs = ','.join(options_route('RIGHT')[0])
    with agent.start(str(saturn), ['--cue', str(cue), '--fast-drive', '--headless', '--clock', CLOCK,
                     '--save', '-', '--settings', str(settings), '--input', inputs], str(out)) as game:
        for field in (1840, 2400):
            game.step(field - game.vblank)
            path = out / f'options-{field}.png'
            game.frame().save_png(path)
            check_region(path, (80, 352, 275, 381), '199f31ec66a1e01c', (248, 248, 248))

    for edition, program, _, _, _ in editions:
        with agent.start(str(program[0]), [*map(str, program[1:]), '--headless', '--clock', CLOCK,
                         '--save', '-', '--settings', str(settings)], str(root / (edition + '-boss'))) as game:
            game.step(1730 if edition == 'Saturn' else 1950)
            step_to_boss(game, edition)
            png = root / (edition + '-boss') / 'briefing.png'
            game.frame().save_png(png)
            # Check the three lines against the original briefing. Pickups can
            # move through the gaps between lines at different display fields.
            check_region(png, (14, 31, 344, 56), 'b1083afd3e4cc82f', (248, 248, 248))
            check_region(png, (190, 56, 335, 81), '504ce3f62b12789a', (248, 0, 0))
            check_region(png, (125, 91, 342, 112), '24a002d1cea56724', (248, 248, 248))
    # The reference shows "Arcade normal" after one press to the right.
    # Start on level 4 regardless of the default for a fresh profile.
    settings.write_text('[game]\nlanguage = english\nsaturn_difficulty = 4\n', encoding='utf-8')
    check_options(saturn, cue, settings, root / 'saturn-options')
    settings.write_text('[game]\nlanguage = english\n', encoding='utf-8')
    # Loading a gameplay slot on a fresh process skips the title font upload.
    args = ['--cue', str(cue), '--fast-drive', '--headless', '--clock', CLOCK,
            '--settings', str(settings), '--save', str(root / 'slot-profile')]
    with agent.start(str(saturn), [*args, '--input', route], str(root / 'create-slot')) as game:
        game.step(3250 - game.vblank)
        assert game._ask('player-state save 1') == 'ok'
        game.step(20)
    cold = root / 'cold-slot'
    with agent.start(str(saturn), args, str(cold)) as game:
        assert game._ask('player-state load 1') == 'ok'
        game.step(24)
        step_to_boss(game, 'Saturn cold save')
        game.frame().save_png(cold / 'boss.png')
        check_region(cold / 'boss.png', (10, 31, 145, 59), 'e52705e7a555aeda', (248, 248, 248))
    print('English Options, title return, boss lettering and cold save reload passed.')
    check_saturn_slots(saturn, cue, root / 'slot-language')
    check_arcade(arcade, cartridge, arcade_inputs, root)


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ('saturn', 'cue', 'arcade', 'cartridge'):
        parser.add_argument(name, type=lambda p: Path(p).resolve(strict=True))
    with tempfile.TemporaryDirectory() as temp:
        verify(**vars(parser.parse_args()), root=Path(temp))
