"""Launch the Sega editions and prepare their bundled Ōbu ship."""
import hashlib
import mmap
import os
from pathlib import Path
import subprocess
import sys

from saturnrecomp.disc import parse_cue

from . import oubu

ROOT = Path(__file__).resolve().parents[1]
PRIVATE = ROOT / "private"
VARIANTS = PRIVATE / "variants"
TRACK_SHA1 = "8e4df26bf94b5f9a2c29b95f5ea43ce7dec8a02c"
EDITIONS = ("saturn", "saturn-oubu", "stv", "stv-oubu", "media")


def verify_cue(cue):
    tracks = parse_cue(str(cue))
    if (len(tracks) != 32 or [t.number for t in tracks] != list(range(1, 33)) or
            tracks[0].mode != "MODE2/2352" or any(not t.is_audio for t in tracks[1:])):
        raise ValueError("Expected the 32-track Japanese PlayStation disc SLPS-01172.")
    with Path(tracks[0].path).open("rb") as stream:
        if hashlib.file_digest(stream, "sha1").hexdigest() != TRACK_SHA1:
            raise ValueError("Expected the SLPS-01172 data track in a split-track CUE/BIN dump.")


def prepare_ship(folder):
    from . import stv
    if folder.resolve() != stv.ASSETS.resolve():
        for name, data in oubu.bundled_assets(folder).items():
            stv.write(stv.ASSETS / name, data)
    else:
        oubu.bundled_assets(folder)
    prepare_saturn_ship()
    print("Ōbu is ready for the Sega editions.")


def prepare_saturn_ship():
    from . import stv
    location = PRIVATE / "disc-location.txt"
    if location.is_file() and all((stv.ASSETS / f).is_file() for f in ("oubu.bin", "oubu-web.bin")):
        oubu.prepare_from_ship(Path(location.read_text().strip()), stv.ASSETS, VARIANTS / "saturn-oubu")


def saturn_ship_ready():
    folder = VARIANTS / "saturn-oubu"
    return all(path.is_file() and path.stat().st_size > 0
               for path in (folder / "oubu.cue", folder / "oubu.iso", folder / "oubu-web.bin"))


def dual_edition_directory(release="Arcade"):
    folder = ROOT / "dist" / release
    if sys.platform == "darwin":
        return folder / "Terra Diver.app/Contents/MacOS"
    return folder / ("TerraDiver-windows-x64" if os.name == "nt" else "TerraDiver-linux-x86_64")


def saturn_executable():
    name = "TerraDiver.exe" if os.name == "nt" else "TerraDiver"
    dirs = [ROOT / "build/host", dual_edition_directory("Collection")]
    if sys.platform == "darwin":
        dirs.extend([ROOT / "build/apple-silicon", ROOT / "dist/Terra Diver.app/Contents/MacOS",
                     ROOT / "build/mac"])
    else:
        package = "TerraDiver-windows-x64" if os.name == "nt" else "TerraDiver-linux-x86_64"
        dirs.append(ROOT / "dist" / package)
    for folder in [*dirs, dual_edition_directory()]:
        if (folder / name).is_file():
            return folder / name
    raise ValueError("Build the Saturn edition with port.py build first.")


def available_editions():
    from . import stv
    index = VARIANTS / "collection/index.tsv"
    flags = {"saturn": (PRIVATE / "disc-location.txt").is_file(),
             "stv": (stv.ASSETS / "cartridge.bin").is_file(),
             "media": index.is_file() and any(row.startswith("Saturn disc audio\t")
                                             for row in index.read_text(encoding="utf-8").splitlines())}
    ship_assets = all((stv.ASSETS / name).is_file() for name in ("oubu.bin", "oubu-web.bin"))
    flags["saturn-oubu"] = flags["saturn"] and (ship_assets or saturn_ship_ready())
    flags["stv-oubu"] = flags["stv"] and ship_assets
    return [edition for edition in EDITIONS if flags[edition]]


def collection_launcher():
    from . import stv
    game = "TerraDiver.exe" if os.name == "nt" else "TerraDiver"
    arcade = "TerraDiverSTV.exe" if os.name == "nt" else "TerraDiverSTV"
    for program in (dual_edition_directory("Collection") / game, ROOT / "build/host" / game, stv.BUILD / arcade):
        if program.is_file() and program.stat().st_size:
            # Older front ends treat extra menu arguments as gameplay options.
            with program.open("rb") as stream, mmap.mmap(stream.fileno(), 0, access=mmap.ACCESS_READ) as image:
                if image.find(b"--choose-sega") >= 0 and image.find(b"Use Oubu ship") >= 0:
                    return program
    return None


def choose_edition():
    choices = available_editions()
    if not choices:
        raise ValueError("Import the Saturn disc or ST-V cartridge first.")
    if program := collection_launcher():
        menu = subprocess.run([program, "--choose-sega", *choices], cwd=ROOT, capture_output=True, text=True)
        if menu.returncode == 0:
            choice = menu.stdout.strip()
            if not choice or choice in choices:
                return choice
    names = {"saturn": "Sega Saturn", "stv": "ST-V Arcade", "media": "Saturn disc audio"}
    menu = [game for game in names if game in choices]
    ship_games = [game for game in menu if f"{game}-oubu" in choices]
    if os.name == "nt":
        data = Path(os.environ["APPDATA"])
    elif sys.platform == "darwin":
        data = Path.home() / "Library/Application Support"
    else:
        data = Path(os.getenv("XDG_DATA_HOME") or Path.home() / ".local/share")
    marker = data / "Terra Diver/Playtest/oubu-ship"
    use_oubu = marker.is_file()
    try:
        while True:
            for i, game in enumerate(menu, 1):
                print(f"{i}  {names[game]}")
            if ship_games:
                scope = f" ({names[ship_games[0]]} only)" if len(ship_games) < len(set(menu) - {"media"}) else ""
                print(f"O  [{'x' if use_oubu else ' '}] Use Oubu ship{scope}")
                if use_oubu:
                    print("Select the second pilot to fly Oubu.")
            choice = input("Choose [1]: ").strip().lower() or "1"
            if choice == "o" and ship_games:
                use_oubu = not use_oubu
                try:
                    if use_oubu:
                        marker.parent.mkdir(parents=True, exist_ok=True)
                        marker.touch()
                    else:
                        marker.unlink(missing_ok=True)
                except OSError:
                    print("Could not remember the ship choice for next time.", file=sys.stderr)
            elif choice in {str(i + 1) for i in range(len(menu))}:
                game = menu[int(choice) - 1]
                return f"{game}-oubu" if use_oubu and game in ship_games else game
    except EOFError as error:
        raise ValueError("Supply an edition on the command line.") from error


def play(edition, extra):
    if edition is None:
        while choice := choose_edition():
            status = play(choice, extra)
            if status or choice != "media":
                return status
        return 0
    if edition == "media":
        from . import collection, stv
        if not (collection.LIBRARY / "index.tsv").is_file():
            collection.prepare()
        program = collection_launcher() or stv.BUILD / ("TerraDiverSTV.exe" if os.name == "nt" else "TerraDiverSTV")
        if not program.is_file():
            program = saturn_executable()
        return subprocess.run([program, "--media-library", collection.LIBRARY], cwd=ROOT).returncode
    if edition in ("stv", "stv-oubu"):
        from . import stv
        if edition == "stv-oubu":
            extra = ["--oubu", *extra]
        name = "TerraDiverSTV.exe" if os.name == "nt" else "TerraDiverSTV"
        exe = stv.BUILD / name
        if exe.is_file():
            return subprocess.run([exe, "--cartridge", stv.ASSETS / "cartridge.bin", *extra], cwd=ROOT).returncode
        for release in ("Collection", "Arcade"):
            packaged = dual_edition_directory(release) / name
            if packaged.is_file():
                return subprocess.run([packaged, *extra], cwd=ROOT).returncode
        raise ValueError("Run port.py prepare-stv sokyugrt.zip stvbios.zip first.")
    exe = saturn_executable()
    output = VARIANTS / "logs" / edition
    output.mkdir(parents=True, exist_ok=True)
    args = [exe, "--out", output]
    cwd = ROOT
    if edition == "saturn-oubu":
        cue = VARIANTS / "saturn-oubu" / "oubu.cue"
        if not saturn_ship_ready():
            location = PRIVATE / "disc-location.txt"
            if not location.is_file():
                raise ValueError("Import the Saturn Rev A disc with port.py prepare first.")
            prepare_saturn_ship()
            if not saturn_ship_ready():
                raise ValueError("Import Ōbu with port.py prepare-oubu /path/to/oubu first.")
        saves = VARIANTS / "saves"
        saves.mkdir(parents=True, exist_ok=True)
        args.extend(["--cue", cue, "--cheat", oubu.saturn_tables(cue), "--save", saves / "saturn-oubu.bup"])
    return subprocess.run([*args, *extra], cwd=cwd).returncode
