"""Exercise the retail selectors and both players' ship parameters through controller input."""
import argparse
from pathlib import Path
import sys
import tempfile

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "vendor/saturn-recomp/src"))
from saturnrecomp import agent


def press(game, key, player=1):
    game.pad(key, player)
    game.step(3)
    game.pad("", player)
    game.step(45)


def portrait(frame):
    # The face is static while the countdown and arrow sprites animate.
    return b"".join(frame.rgb[(y * frame.width + 257) * 3:(y * frame.width + 331) * 3]
                    for y in range(135, 199))


def check_confirmation(game, edition):
    game.pad("A")
    game.step(3)
    game.pad("")
    game.step(39)
    confirmed = game.frame()
    loader_frames = 0
    scene = 0x0608da80 if edition == "arcade" else 0x0608ffb8
    for _ in range(60):
        game.step()
        if not game.read(0x25f80000, 1)[0] & 0x80:
            break  # The game has blanked the display for loading.
        if game.read(scene, 2) != b"\x04\x00":
            continue
        frame = game.frame()
        assert portrait(frame) == portrait(confirmed), (edition, "confirmed pilot changed")
        for y in range(4, 27):  # The ship's nose, above the confirmation stamp.
            start = (y * frame.width + 110) * 3
            assert frame.rgb[start:start + 390] == confirmed.rgb[start:start + 390], (edition, "confirmed ship changed")
        loader_frames += 1
    assert loader_frames, (edition, "missed the last visible selector frame")


def check_launch(frame, player, fourth):
    centre = (101, 250)[player]
    gold = blue = 0
    for y in range(101, 145):
        for x in range(centre - 20, centre + 21):
            r, g, b = frame.pixel(x, y)
            gold += r >= 80 and g >= 56 and r > g and g > 2 * b
            blue += b >= 64 and 5 * b > 7 * max(r, g)
    if fourth:
        assert gold > 230 and blue < 15, (player, "expected Ou-bu", gold, blue)
    else:
        assert blue > 120, (player, "expected blue ship", gold, blue)


def check_coop_stamps(frame, english):
    # Both players have confirmed on the same field. Compare the red ink in
    # Ōbu's panel with the stock ship's stamp at the same local coordinates.
    ink = (184, 48, 0) if english else (248, 72, 32)
    def stamp(left, top):
        return {(x, y) for y in range(64) for x in range(144)
                if frame.pixel(left + x, top + y) == ink}

    upper = stamp(208, 32)
    lower = stamp(16, 128)
    assert len(upper) > 2000 and upper == lower, ("confirmation stamps", len(upper), len(lower))


def exercise(engine, media, arcade, root, library):
    if arcade:
        args = ["--cartridge", media]
        boot = "1950:X,1960:,1970:X,1980:,2050:START,2060:"
        fields, cursor, locks = 2200, 0x060bd9f6, 0x060c1076
    else:
        args = ["--cue", media, "--fast-drive"]
        boot = "1450:START,1460:,1670:START,1680:,1850:A,1860:"
        fields, cursor, locks = 1960, 0x060c5576, 0x060c8bfa
    args += ["--headless", "--save", "-", "--input", boot, "--clock", "1997-01-28T12:00:00"]
    edition = "arcade" if arcade else "saturn"
    stock = []
    for mode in ("missing-disc", "three", "four", "player-one", "player-two", "late-join"):
        folder = root / edition / mode
        folder.mkdir(parents=True, exist_ok=True)
        settings = folder / "settings.ini"
        language = "english" if mode == "player-two" else "japanese"
        settings.write_text(f"[game]\n{edition}_oubu = {'false' if mode == 'three' else 'true'}\nlanguage = {language}\n")
        ship_library = folder / "empty" if mode == "missing-disc" else library
        options = [*map(str, args), "--settings", str(settings)]
        if ship_library:
            options.extend(["--ship-library", str(ship_library)])
        with agent.start(str(engine), options, str(folder)) as game:
            game.step(fields - 1)
            if mode in ("missing-disc", "three", "four"):
                cards = [portrait(game.frame())]
                count = 4 if mode == "four" else 3
                for _ in range(count):
                    press(game, "RIGHT")
                    cards.append(portrait(game.frame()))
                assert len(set(cards)) == count and cards[-1] == cards[0], (edition, mode, "wrap")
                if mode == "missing-disc":
                    stock = cards[:3]
                elif mode == "three":
                    assert cards[:3] == stock, (edition, "disabled selector changed")
                else:
                    assert cards[:3] == stock, (edition, "original portrait changed")
                    press(game, "LEFT")
                    assert portrait(game.frame()) == cards[3], (edition, "reverse wrap")
                    frame = game.frame()
                    frame.save_png(folder / "oubu.png")
                    if not arcade:
                        # Hangar tiles are visible to the left of Ōbu's wing.
                        visible = sum(any(frame.pixel(x, y)) for x in range(138, 151) for y in range(37, 58))
                        assert visible > 100, "Ōbu's cutout obscured the Saturn hangar"
                    check_confirmation(game, edition)
                    game.step(400)
                    check_launch(game.frame(), 0, True)
                    game.frame().save_png(folder / "launch.png")
                continue

            if mode == "late-join":
                press(game, "A")
                game.step(1920)
                press(game, "START", 2)
                device_heading = game.read(0x25e72000 + 30 * 2, 4)
                assert device_heading == bytes.fromhex("ca44ca45"), (edition, "late join HUD")
                game.frame().save_png(folder / "four-devices.png")
                press(game, "LEFT", 2)
                assert game.read(cursor, 2) == bytes([1, 2]), (edition, "fourth device")
                press(game, "A", 2)
                game.step(180)
                assert game.read(locks + 2, 2) == bytes([0, 9]), (edition, "late join locks")
                continue
            press(game, "START", 2)
            if mode == "player-one":
                press(game, "LEFT")          # P1 from red to fourth, P2 stays blue.
                expected = (9, 7)
            else:
                press(game, "LEFT", 2)       # P2 from blue skips P1's red to reach fourth.
                press(game, "RIGHT")         # P1 can still choose blue.
                expected = (7, 9)
            assert game.read(cursor, 2) == bytes([2, 2]), (edition, mode, "co-op cursor")
            game.frame().save_png(folder / "pilots.png")
            game.pad("A", 1)
            game.pad("A", 2)
            game.step(4)
            game.pad("", 1)
            game.pad("", 2)
            game.step(38)
            check_coop_stamps(game.frame(), language == "english")
            game.step(382)
            launch = game.frame()
            check_launch(launch, 0, mode == "player-one")
            check_launch(launch, 1, mode == "player-two")
            launch.save_png(folder / "launch.png")
            game.step(1280)
            capacity = game.read(locks, 4)
            assert capacity == bytes([0, expected[0], 0, expected[1]]), (edition, mode, capacity.hex())
        print(edition, mode, "passed", flush=True)
    print(edition, "three original cards and distinct fourth card verified", flush=True)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ("saturn", "cue", "arcade", "cartridge"):
        parser.add_argument(name, type=Path)
    parser.add_argument("--output", type=Path, help="keep the pilot-screen captures and logs")
    parser.add_argument("--ship-library", type=Path, help="use the verified folder created by PS1 setup")
    options = parser.parse_args()
    library = options.ship_library.resolve() if options.ship_library else None
    with tempfile.TemporaryDirectory() as temporary:
        output = (options.output or Path(temporary)).resolve()
        exercise(options.saturn.resolve(), options.cue.resolve(), False, output, library)
        exercise(options.arcade.resolve(), options.cartridge.resolve(), True, output, library)
