"""Compare consecutive stock bomb pickups with the original Sega games during live Stage 1."""
import argparse
from contextlib import closing
from dataclasses import dataclass
from pathlib import Path
from tempfile import TemporaryDirectory
from typing import NamedTuple

from behavior import INTRO, MENU, native_replay_args, presses
from stv_accuracy import CLOCK, ORIGINAL_VIDEO, Core, OPTIONS, agent, menu, original_cabinet


@dataclass(frozen=True)
class Layout:
    player: int
    callback: int
    pickup: int
    tick: int
    ship: int
    stock: int
    tier: int
    score: int


SATURN = Layout(0x0607def8 + 14 * 192, 0x0601ba40, 0x06017c40, 0x060c552c,
                0x060c5576, 0x060c55ae, 0x060c557b, 0x060c55b4)
STV = Layout(0x0607b9c0 + 14 * 192, 0x060195a0, 0x06015b48, 0x060bd9a8,
             0x060bd9f6, 0x060bda2a, 0x060bd9f9, 0x060bda30)


class PlayerState(NamedTuple):
    bombs: int
    tier: int
    points: int
    spares: int
    next_extend: int


def pickups(game, layout, advance, button):
    def state():
        return PlayerState(game.read(layout.stock, 1)[0], game.read(layout.tier, 1)[0], game.read32(layout.score),
                           game.read(layout.stock - 2, 1)[0], game.read32(layout.score + 0x14))

    def update():
        tick = game.read32(layout.tick)
        for _ in range(5):
            advance()
            if game.read32(layout.tick) == tick + 1:
                return
        raise ValueError(f'Stage 1 did not advance one update from {tick}.')

    # Dispatch through the live player task. Leave both the score and its
    # award routine untouched. No enemy fires or pays points in this window.
    callback = layout.player + 4
    game.write(layout.player + 0x70, bytes(2))  # P1 owns each pickup.
    game.write(layout.stock, bytes([6]))
    game.write(layout.tier, bytes(1))
    samples = [state()]
    game.write(callback, layout.pickup.to_bytes(4, 'big'))
    for _ in range(76):  # Refill, then 75 surplus bombs, enough to cross 45 million.
        update()
        samples.append(state())

    game.write(callback, layout.callback.to_bytes(4, 'big'))
    button('B')
    for _ in range(5):
        update()
    samples.append(state())
    button('')
    game.write(callback, layout.pickup.to_bytes(4, 'big'))
    for _ in range(7):
        update()
        samples.append(state())
    game.write(callback, layout.callback.to_bytes(4, 'big'))
    return samples


def capture(layout, ship, game, advance, button):
    for _ in range(5600):
        advance()
        if game.read32(layout.tick) == 120 and game.read32(layout.player + 4) == layout.callback:
            if game.read(layout.ship, 1) != bytes([ship]) or game.read32(layout.score) != 0:
                raise ValueError(f'Expected ship {ship} at zero points.')
            return pickups(game, layout, advance, button)
    raise ValueError('The recording did not reach the Stage 1 player callback.')


def compare(layout, ship, core_path, bios, original, binary, media):
    arcade = layout == STV
    schedule = menu(ship) if arcade else {}
    with TemporaryDirectory() as folder:
        if arcade:
            session = original_cabinet(core_path, bios, original, Path(folder))
            inputs = presses(','.join(f'{field}:{keys}' for field, keys in schedule.items()))
        else:
            (Path(folder) / (original.stem + '.smpc')).write_bytes(bytes.fromhex('01 19 97 21 28 11 59 33 00 00 00 00'))
            session = closing(Core(str(core_path), str(bios), str(original), save_dir=folder,
                                   options=dict(OPTIONS, beetle_saturn_autortc='disabled')))
            inputs = presses(','.join(filter(None, (INTRO, MENU[ship]))))
        with session as game:
            field = 0

            def advance():
                nonlocal field
                field += 1
                for port, buttons in inputs.get(field, ()):
                    game.pads[port] = buttons
                game.run()
                game.audio.clear()

            def button(name):
                game.pads[0] = {name} if name else set()

            expected = capture(layout, ship, game, advance, button)

    if arcade:
        intro = ','.join(f'{f}:{"X" if b == "COIN" else b}' for f, b in schedule.items())
        args = ['--headless', '--settings', str(ORIGINAL_VIDEO), '--save', '-', '--clock', CLOCK,
                '--cartridge', str(media), '--input', intro]
    else:
        args = native_replay_args(media, ship)
    with TemporaryDirectory() as folder, agent.start(str(binary), args, folder) as game:
        game.step(2600 - game.vblank)
        actual = capture(layout, ship, game, game.step, game.pad)

    for index, (observed, source) in enumerate(zip(actual, expected, strict=True)):
        if observed != source:
            raise ValueError(f'Ship {ship}, sample {index}: port {observed}, original {source}.')
    if (expected[76][:3], expected[77][:3], expected[-1][:3]) != (
            (7, 6, 47_207_712), (6, 6, 47_207_712), (7, 6, 51_139_938)):
        raise ValueError(f'Unexpected original pickup or bomb sequence: {expected[76:]}.')
    print(f'{"ST-V" if arcade else "Saturn"} ship {ship}: {len(actual)} samples matched through '
          f'{actual[-1].points:,} points, with {actual[-1].spares} spares and next extend {actual[-1].next_extend:,}.',
          flush=True)


def fixed_saturn_args(media, ship, folder):
    options = Path(folder) / 'fixed.ini'
    args = native_replay_args(media, ship)
    settings = args.index('--settings') + 1
    stock = Path(args[settings]).read_text()
    options.write_text(stock.replace('[game]', '[game]\nscoring_fixes = true', 1)
                       if '[game]' in stock else stock + '\n[game]\nscoring_fixes = true\n')
    args[settings] = str(options)
    return args


def verify_saturn_fixes(ship, binary, media):
    with TemporaryDirectory() as folder:
        args = fixed_saturn_args(media, ship, folder)
        with agent.start(str(binary), args, folder) as game:
            game.step(2600 - game.vblank)
            actual = capture(SATURN, ship, game, game.step, game.pad)

    previous = 0
    for sample, value in enumerate(actual[1:77], 1):
        award = 0 if sample == 1 else (1000 << min(sample - 2, 5))
        assert value.points - previous == award, (ship, sample, value, award)
        assert value.tier == min(5, max(0, sample - 1)), (ship, sample, value)
        assert value.bombs == min(9, sample + 6), (ship, sample, value)
        previous = value.points
    # With the stock display already at nine, firing a real bomb must consume
    # reserve while subsequent awards stay at the capped amount.
    assert actual[77].bombs == 9 and actual[77].points == previous, (ship, actual[77])
    assert actual[-1].points - previous == 7 * 32000, (ship, actual[-1])
    print(f'Saturn fixes ship {ship}: bonus ladder 1,000 to 32,000; extra stock survives firing.',
          flush=True)


def verify_saturn_reserve(binary, media):
    with TemporaryDirectory() as folder:
        args = fixed_saturn_args(media, 1, folder)
        args[args.index('--save') + 1] = str(Path(folder) / 'test-profile')
        layout = SATURN
        with agent.start(str(binary), args, folder) as game:
            for _ in range(5600):
                game.step()
                if game.read32(layout.tick) == 120 and game.read32(layout.player + 4) == layout.callback:
                    break
            else:
                raise AssertionError('never entered Stage 1')
            callback = layout.player + 4
            game.write(layout.player + 0x70, bytes(2))
            game.write(layout.stock, bytes([9]))
            game.write(layout.tier, bytes(1))
            game.write(callback, layout.pickup.to_bytes(4, 'big'))
            tick = game.read32(layout.tick)
            while game.read32(layout.tick) < tick + 2:
                game.step()
            game.write(callback, layout.callback.to_bytes(4, 'big'))
            # Two real extra pickups above the display limit, so we have 11.
            assert game._ask('player-state save 3') == 'ok'
            game.step(30)
            saved = game.vblank

            def spend_bombs(count):
                # Use normal presses and follow the guest's actual spent-bombs
                # counter. Clear only collision as this is a stock test.
                used = 0x060c55b0
                stock = []
                for _ in range(count):
                    before = game.read(used, 1)
                    for _ in range(200):
                        game.write(layout.player + 0x9a, b'\x02')
                        game.pad('B')
                        game.step(2)
                        game.pad('')
                        game.step(2)
                        if game.read(used, 1) != before:
                            stock.append(game.read(layout.stock, 1)[0])
                            break
                    else:
                        raise AssertionError('no actual bomb activated')
                return stock

            first = spend_bombs(4)
            assert first == [9, 9, 8, 7], first
            assert game._ask('player-state load 3') == 'ok'
            assert game.step() < saved
            game.step(saved - game.vblank)
            restored = spend_bombs(4)
            assert restored == first, restored

            # Restore the two reserve bombs again, then let the live game
            # take a life. A new ship must not inherit the previous reserve.
            assert game._ask('player-state load 3') == 'ok'
            assert game.step() < saved
            game.step(saved - game.vblank)
            spares = game.read(layout.stock - 2, 1)[0]
            for _ in range(900):
                game.step(12)
                if (game.read(layout.stock - 2, 1)[0] < spares and
                        game.read(layout.stock, 1)[0] <= 7 and
                        game.read32(callback) == layout.callback):
                    break
            else:
                raise AssertionError('No natural death and respawn during the stock test')
            game.write(layout.stock, bytes([9]))
            assert spend_bombs(1) == [8], 'Old reserve carried across death'
    print('Saturn fixes reserve: 11 bombs spent down to seven, exact after save/load; death resets reserve.', flush=True)


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ('core', 'saturn_bios', 'cue', 'saturn_binary', 'stv_bios', 'stv_rom', 'cartridge', 'stv_binary'):
        parser.add_argument(name, type=lambda p: Path(p).resolve(strict=True))
    parser.add_argument('--ship', type=int, choices=(1, 2, 3))
    parser.add_argument('--saturn-only', action='store_true')
    args = parser.parse_args()
    verify_saturn_reserve(args.saturn_binary, args.cue)
    for pilot in ([args.ship] if args.ship else (1, 2, 3)):
        compare(SATURN, pilot, args.core, args.saturn_bios, args.cue, args.saturn_binary, args.cue)
        compare(STV, pilot, args.core, args.stv_bios, args.stv_rom, args.stv_binary, args.cartridge)
