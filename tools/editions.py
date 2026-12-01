"""Select an edition and build the optional PlayStation content from a local disc."""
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


def prepare_ship(image):
    from . import stv
    image = image.expanduser().resolve(strict=True)
    if image.suffix.lower() == ".cue":
        verify_cue(image)
        images, palette, ac = oubu.ship_assets(image)
        stv.write(stv.ASSETS / "oubu.bin", images + palette)
        stv.write(stv.ASSETS / "oubu-web.bin", oubu.web_projectiles(ac))
    elif image.suffix.lower() == ".chd":
        build = ROOT / "build/ship-import"
        subprocess.run(["cmake", "-S", ROOT / "setup", "-B", build, "-G", "Ninja",
                        "-DCMAKE_BUILD_TYPE=Release"], check=True)
        subprocess.run(["cmake", "--build", build, "--target", "TerraDiverShip"], check=True)
        program = build / ("TerraDiverShip.exe" if os.name == "nt" else "TerraDiverShip")
        subprocess.run([program, image, stv.ASSETS], check=True)
    else:
        raise ValueError("Supply the Japanese SLPS-01172 CUE or CHD.")
    prepare_saturn_ship()
    print("Imported Ōbu for the Sega editions.")


def prepare_saturn_ship():
    from . import stv
    location = PRIVATE / "disc-location.txt"
    if location.is_file() and all((stv.ASSETS / f).is_file() for f in ("oubu.bin", "oubu-web.bin")):
        oubu.prepare_from_ship(Path(location.read_text().strip()), stv.ASSETS, VARIANTS / "saturn-oubu")


def dual_edition_directory(release="Arcade"):
    folder = ROOT / "dist" / release
    if sys.platform == "darwin":
        return folder / "Terra Diver.app/Contents/MacOS"
    return folder / ("TerraDiver-windows-x64" if os.name == "nt" else "TerraDiver-linux-x86_64")


def saturn_executable(oubu=False):
    name = "TerraDiver.exe" if os.name == "nt" else "TerraDiver"
    dirs = [ROOT / "build" / "host"]
    if oubu:
        dirs.append(dual_edition_directory("PlayStation Extras"))
    else:
        dirs.append(dual_edition_directory("Saturn fidelity"))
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
    flags = {"saturn": (PRIVATE / "disc-location.txt").is_file(),
             "stv": (stv.ASSETS / "cartridge.bin").is_file(),
             "media": (VARIANTS / "collection/index.tsv").is_file()}
    flags["saturn-oubu"] = flags["saturn"] and all((VARIANTS / "saturn-oubu" / f).is_file()
                                                  for f in ("oubu.cue", "oubu.iso", "oubu-web.bin"))
    flags["stv-oubu"] = flags["stv"] and all((stv.ASSETS / f).is_file() for f in ("oubu.bin", "oubu-web.bin"))
    return [edition for edition in EDITIONS if flags[edition]]


def collection_launcher():
    from . import stv
    game = "TerraDiver.exe" if os.name == "nt" else "TerraDiver"
    arcade = "TerraDiverSTV.exe" if os.name == "nt" else "TerraDiverSTV"
    for program in (ROOT / "build/host" / game, stv.BUILD / arcade, dual_edition_directory("Collection") / game):
        if program.is_file() and program.stat().st_size:
            # Older front ends treat extra menu arguments as gameplay options.
            with program.open("rb") as stream, mmap.mmap(stream.fileno(), 0, access=mmap.ACCESS_READ) as image:
                if image.find(b"--choose-sega") >= 0:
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
    try:
        while True:
            print("\n".join(f"{i}  {name}" for i, name in enumerate(choices, 1)))
            choice = input("Play edition [1]: ").strip() or "1"
            if choice in {str(i + 1) for i in range(len(choices))}:
                return choices[int(choice) - 1]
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
        releases = ("Arcade", "PlayStation Extras") if edition == "stv" else ("PlayStation Extras", "Arcade")
        for release in releases:
            packaged = dual_edition_directory(release) / name
            if packaged.is_file():
                return subprocess.run([packaged, *extra], cwd=ROOT).returncode
        raise ValueError("Run port.py prepare-stv sokyugrt.zip stvbios.zip first.")
    exe = saturn_executable(oubu=edition == "saturn-oubu")
    output = VARIANTS / "logs" / edition
    output.mkdir(parents=True, exist_ok=True)
    args = [exe, "--out", output]
    cwd = ROOT
    if edition == "saturn-oubu":
        cue = VARIANTS / "saturn-oubu" / "oubu.cue"
        if not cue.is_file() or not (cue.parent / "oubu-web.bin").is_file():
            location = PRIVATE / "disc-location.txt"
            if not location.is_file():
                raise ValueError("Import the Saturn Rev A disc with port.py prepare first.")
            prepare_saturn_ship()
            if not cue.is_file():
                raise ValueError("Import Ōbu with port.py prepare-oubu first.")
        saves = VARIANTS / "saves"
        saves.mkdir(parents=True, exist_ok=True)
        args.extend(["--cue", cue, "--cheat", oubu.saturn_tables(cue), "--save", saves / "saturn-oubu.bup"])
    return subprocess.run([*args, *extra], cwd=cwd).returncode
