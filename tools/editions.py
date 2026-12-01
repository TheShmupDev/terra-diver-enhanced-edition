"""Select an edition and build the optional PlayStation content from a local disc."""
import hashlib
import mmap
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile
import tomllib

from saturnrecomp.disc import parse_cue

from . import oubu

ROOT = Path(__file__).resolve().parents[1]
PRIVATE = ROOT / "private"
VARIANTS = PRIVATE / "variants"
PROJECT = PRIVATE / "psx-special" / "TerraDiverSpecial"
FRAMEWORK = PROJECT / "psxrecomp"
PIN = "c6d850a17e7e6365840cdf50a30df12861cb8d24"
TRACK_SHA1 = "8e4df26bf94b5f9a2c29b95f5ea43ce7dec8a02c"
EDITIONS = ("saturn", "saturn-oubu", "playstation", "stv", "stv-oubu", "stv-music", "stv-oubu-music", "stv-ps-rules", "media")


def apply_framework_patches(checkout, *names):
    patches = [ROOT / "playstation" / name for name in names]
    # A later patch can replace lines introduced by its predecessor. Resume
    # from the latest installed patch, including on previously imported discs.
    remaining = patches
    for i in reversed(range(len(patches))):
        check = subprocess.run(["git", "apply", "--reverse", "--check", patches[i]],
                               cwd=checkout, capture_output=True)
        if check.returncode == 0:
            remaining = patches[i + 1:]
            break
    for patch in remaining:
        subprocess.run(["git", "apply", patch], cwd=checkout, check=True)


def framework():
    if not FRAMEWORK.exists():
        FRAMEWORK.mkdir(parents=True)
        subprocess.run(["git", "init", "-q", FRAMEWORK], check=True)
    if not (FRAMEWORK / ".git").exists():
        raise ValueError(f"Expected a PSXRecomp checkout at {FRAMEWORK}.")
    head = subprocess.run(["git", "rev-parse", "--verify", "HEAD"], cwd=FRAMEWORK,
                          capture_output=True, text=True)
    if head.returncode:
        url = "https://github.com/RetroPortingToolKit/psxrecomp.git"
        subprocess.run(["git", "fetch", "--depth", "1", url, PIN], cwd=FRAMEWORK, check=True)
        subprocess.run(["git", "checkout", "--detach", PIN], cwd=FRAMEWORK, check=True)
    elif head.stdout.strip() != PIN:
        raise ValueError(f"Expected PSXRecomp {PIN} in {FRAMEWORK}.")
    subprocess.run(["git", "submodule", "update", "--init", "--recursive"], cwd=FRAMEWORK, check=True)
    apply_framework_patches(FRAMEWORK, "openbios-b0.patch")
    apply_framework_patches(FRAMEWORK, "cdda-seek.patch", "data-seek.patch")
    # This revision's registration guard requires two tests missing from its CMake list.
    cmake = FRAMEWORK / "recompiler" / "CMakeLists.txt"
    content = cmake.read_text(encoding="utf-8")
    guard = "psxrecomp_check_all_tests_registered()"
    missing = [name for name in ("test_audited_region_cache", "test_debug_transport")
               if f"add_test(NAME {name} " not in content]
    if missing:
        if content.count(guard) != 1:
            raise ValueError("Unexpected upstream test registration layout.")
        tests = [f"add_test(NAME {name} COMMAND ${{Python3_EXECUTABLE}} "
                 f"${{CMAKE_CURRENT_SOURCE_DIR}}/../tools/tests/{name}.py)" for name in missing]
        cmake.write_text(content.replace(guard, "\n".join([*tests, guard])), encoding="utf-8")


def verify_cue(cue):
    tracks = parse_cue(str(cue))
    if (len(tracks) != 32 or [t.number for t in tracks] != list(range(1, 33)) or
            tracks[0].mode != "MODE2/2352" or any(not t.is_audio for t in tracks[1:])):
        raise ValueError("Expected the 32-track Japanese PlayStation disc SLPS-01172.")
    with Path(tracks[0].path).open("rb") as stream:
        if hashlib.file_digest(stream, "sha1").hexdigest() != TRACK_SHA1:
            raise ValueError("Expected the SLPS-01172 data track in a split-track CUE/BIN dump.")


def unpack_chd(image):
    # Keep an immutable cache per source CHD so an interrupted import cannot
    # replace an edition that has already been prepared.
    with image.open("rb") as stream:
        digest = hashlib.file_digest(stream, "sha256").hexdigest()
    cache = VARIANTS / "discs" / digest
    cue = cache / "game.cue"
    if cue.exists():
        verify_cue(cue)
        return cue
    sys.path.insert(0, str(FRAMEWORK))
    from psxrecomp_cli import ProgressReporter, ensure_chd_reader, psx_chd

    library = ensure_chd_reader(PROJECT, ProgressReporter(json_progress=False))
    if library is None:
        raise ValueError("Could not build the PlayStation CHD reader. Supply a split-track CUE.")
    cache.parent.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(dir=cache.parent) as temp:
        dest = Path(temp) / "disc"
        try:
            with psx_chd.ChdDisc(image, psx_chd.LibChdr(library)) as disc:
                extracted = psx_chd.extract(disc, dest, "game.cue", layout="multi")
        except psx_chd.ChdError as error:
            raise ValueError(str(error)) from error
        verify_cue(extracted)
        if not cache.exists():
            dest.rename(cache)
    return cue


def prepare(image, jobs):
    image = image.expanduser().resolve(strict=True)
    if jobs < 1:
        raise ValueError("--jobs must be positive.")
    kind = image.suffix.lower()
    if kind == ".cue":
        verify_cue(image)
    elif kind != ".chd":
        raise ValueError("Supply a PlayStation CUE or CHD.")
    framework()
    cue = unpack_chd(image) if kind == ".chd" else image
    from . import stv
    images, palette, ac = oubu.ship_assets(cue)
    stv.write(stv.ASSETS / "oubu.bin", images + palette)
    stv.write(stv.ASSETS / "oubu-web.bin", oubu.web_projectiles(ac))
    stv.write(stv.ASSETS / "special-rank.bin", ac[0x714:0x76b])
    location = PRIVATE / "disc-location.txt"
    if location.is_file():
        oubu.prepare(Path(location.read_text(encoding="utf-8").strip()), cue, VARIANTS / "saturn-oubu")
        print("Saturn with Ōbu is ready.", flush=True)
    probe = FRAMEWORK / "tools" / "new_project_layout" / "probe_disc.py"
    subprocess.run([sys.executable, probe, cue, "--display-name", "TerraDiverSpecial",
                    "--players", "2", "--disc-rel", cue.as_posix(),
                    "--write-game-toml", "game.toml", "--write-seeds", "seeds/ghidra_funcs.txt",
                    "--write-boot-exe", "disc", "--json-out", "disc_probe.json"], cwd=PROJECT, check=True)
    shutil.copyfile(ROOT / "playstation" / "CMakeLists.txt", PROJECT / "CMakeLists.txt")
    (PROJECT / "aot").mkdir(exist_ok=True)
    shutil.copyfile(ROOT / "playstation" / "overlays.json", PROJECT / "aot" / "overlays.json")
    subprocess.run([sys.executable, FRAMEWORK / "psxrecomp_cli.py", "generate", "--config", "game.toml",
                    "--project-root", ".", "--disc", cue], cwd=PROJECT, check=True,
                   env={**os.environ, "PSXRECOMP_AOT_WORKERS": str(jobs),
                        "CMAKE_BUILD_PARALLEL_LEVEL": str(jobs)})
    build = PROJECT / "build-test"
    subprocess.run(["cmake", "-S", PROJECT, "-B", build, "-G", "Ninja",
                    "-DCMAKE_BUILD_TYPE=Release"], check=True)
    subprocess.run(["cmake", "--build", build, "--target", "psx-runtime",
                    "--parallel", str(jobs)], check=True)
    print("PlayStation Special Mode is ready. Run port.py play to choose an edition.")


def playstation_disc():
    config = PROJECT / "game.toml"
    if not config.is_file():
        raise ValueError("Import the PlayStation disc with port.py prepare-playstation first.")
    disc = PROJECT / tomllib.loads(config.read_text(encoding="utf-8"))["game"]["disc"]
    if not disc.is_file():
        raise ValueError(f"PlayStation disc missing at {disc}. Reimport it with port.py prepare-playstation.")
    return disc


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
    try:
        playstation_disc()
    except (ValueError, OSError):
        has_disc = False
    else:
        has_disc = True
    special = "TerraDiverSpecial.exe" if os.name == "nt" else "TerraDiverSpecial"
    flags["playstation"] = has_disc and (PROJECT / "build-test" / special).is_file()
    flags["saturn-oubu"] = flags["saturn"] and all((VARIANTS / "saturn-oubu" / f).is_file()
                                                  for f in ("oubu.cue", "oubu.iso", "oubu-web.bin"))
    flags["stv-oubu"] = flags["stv"] and all((stv.ASSETS / f).is_file() for f in ("oubu.bin", "oubu-web.bin"))
    flags["stv-music"] = flags["stv"] and (stv.ASSETS / "music/STG01.pcm").is_file()
    flags["stv-oubu-music"] = flags["stv-oubu"] and flags["stv-music"]
    flags["stv-ps-rules"] = flags["stv-oubu-music"] and (stv.ASSETS / "special-rank.bin").is_file()
    return [edition for edition in EDITIONS if flags[edition]]


def collection_launcher():
    from . import stv
    game = "TerraDiver.exe" if os.name == "nt" else "TerraDiver"
    arcade = "TerraDiverSTV.exe" if os.name == "nt" else "TerraDiverSTV"
    for program in (dual_edition_directory("Collection") / game, ROOT / "build/host" / game, stv.BUILD / arcade):
        if program.is_file() and program.stat().st_size:
            # Older front ends treat extra menu arguments as gameplay options.
            with program.open("rb") as stream, mmap.mmap(stream.fileno(), 0, access=mmap.ACCESS_READ) as image:
                if image.find(b"--choose-installed") >= 0:
                    return program
    return None


def choose_edition():
    choices = available_editions()
    if not choices:
        raise ValueError("Import a Saturn disc, ST-V cartridge or optional PlayStation disc first.")
    if program := collection_launcher():
        menu = subprocess.run([program, "--choose-installed", *choices], cwd=ROOT, capture_output=True, text=True)
        if menu.returncode == 0:
            choice = menu.stdout.strip()
            if not choice or choice in choices:
                return choice
    # SDL's per-user preference directory also serves the terminal fallback.
    if sys.platform == "darwin":
        profile = Path.home() / "Library/Application Support"
    elif os.name == "nt":
        profile = Path(os.environ["APPDATA"])
    else:
        profile = Path(os.environ.get("XDG_DATA_HOME") or Path.home() / ".local/share")
    pref = profile / "TerraDiver/Collection/playstation-content"
    sega = [edition for edition in choices if edition in ("saturn", "stv")]
    shelves = []
    if "media" in choices:
        index = VARIANTS / "collection/index.tsv"
        shelves = [line.partition("\t")[0] for line in index.read_text(encoding="utf-8").splitlines()]
        if "Saturn disc audio" in shelves:
            sega.append("media")
    optional = sega != choices or any(s.startswith("PlayStation ") for s in shelves)
    status = pref.read_text().strip() if pref.exists() else ""
    try:
        while True:
            if optional and status not in ("enabled", "skipped"):
                answer = input("Include PlayStation content? [y/N] ").strip().lower()
                status = "enabled" if answer in ("y", "yes") else "skipped"
                pref.parent.mkdir(parents=True, exist_ok=True)
                with tempfile.NamedTemporaryFile("w", dir=pref.parent, delete=False) as tmp:
                    tmp.write(status + "\n")
                os.replace(tmp.name, pref)
            visible = choices if status == "enabled" else sega
            print("\n".join(f"{i}  {name}" for i, name in enumerate(visible, 1)))
            if optional:
                print("M  Manage content")
            choice = input("Play edition [1]: ").strip().lower() or "1"
            if choice == "m" and optional:
                status = ""
            elif choice in {str(i + 1) for i in range(len(visible))}:
                return visible[int(choice) - 1]
            elif not visible:
                return ""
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
    if edition in ("stv", "stv-oubu", "stv-music", "stv-oubu-music", "stv-ps-rules"):
        from . import stv
        if edition == "stv-ps-rules":
            extra = ["--oubu", "--arranged-music", "--special-rank", *extra]
        if edition.endswith("-music"):
            extra = ["--arranged-music", *extra]
        if edition.startswith("stv-oubu"):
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
    if edition == "playstation":
        name = "TerraDiverSpecial.exe" if os.name == "nt" else "TerraDiverSpecial"
        exe = PROJECT / "build-test" / name
        disc = playstation_disc()
        if not exe.is_file():
            raise ValueError("Import the PlayStation disc with port.py prepare-playstation first.")
        saves = VARIANTS / "saves" / "playstation"
        saves.mkdir(parents=True, exist_ok=True)
        args = [exe, "--no-launcher", "--game", PROJECT / "game.toml", "--disc", disc, "--memcard-dir", saves]
        cwd = PROJECT
    else:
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
                oubu.prepare(Path(location.read_text(encoding="utf-8").strip()), playstation_disc(), cue.parent)
            saves = VARIANTS / "saves"
            saves.mkdir(parents=True, exist_ok=True)
            args.extend(["--cue", cue, "--cheat", oubu.saturn_tables(cue), "--save", saves / "saturn-oubu.bup"])
    return subprocess.run([*args, *extra], cwd=cwd).returncode
