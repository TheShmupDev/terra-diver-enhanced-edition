"""Import the supported Saturn disc, generate native C++, and build Terra Diver."""
import argparse
import hashlib
import json
import os
from pathlib import Path
import subprocess
import sys
import tempfile
import zlib

ROOT = Path(__file__).resolve().parent
PRIVATE = ROOT / "private"
VENDOR = ROOT / "vendor" / "saturn-recomp"
GENERATED = ROOT / "build" / "generated"
sys.path.insert(0, str(VENDOR / "src"))
try:
    from saturnrecomp import build as recomp_build, config
    from saturnrecomp.disc import Disc, DiscError, parse_cue
    from tools.recompile import generate_native
except ImportError as error:
    raise SystemExit("Use Python 3.11+ and run git submodule update --init first.") from error


def write_changed(path, data):
    if path.is_file() and path.read_bytes() == data:
        return
    path.parent.mkdir(parents=True, exist_ok=True)
    with tempfile.NamedTemporaryFile(dir=path.parent, delete=False) as output:
        output.write(data)
        temp = Path(output.name)
    try:
        os.replace(temp, path)
    finally:
        temp.unlink(missing_ok=True)


def sha1(path):
    with path.open("rb") as stream:
        return hashlib.file_digest(stream, "sha1").hexdigest()


def prepare(cue):
    cue = cue.resolve(strict=True)
    expected = json.loads((ROOT / "disc-rev-a.json").read_text())
    tracks = parse_cue(str(cue))
    if len(tracks) != len(expected):
        raise ValueError("Expected the 52-track Japanese Rev A CUE/BIN dump.")
    for track, spec in zip(tracks, expected):
        layout = (track.number, track.mode, track.pregap, track.file_offset)
        if layout != (spec["number"], spec["mode"], spec["pregap"], spec["index"] * track.sector_size):
            raise ValueError(f"Track {spec['number']} has a different layout from Rev A.")
        if sha1(Path(track.path)) != spec["sha1"]:
            raise ValueError(f"Track {track.number} differs from Japanese Rev A.")
    disc = Disc(str(cue))
    record, module = disc.first_read()
    if (record.name, disc.ip.first_read_addr) != ("0SSSOQ.BIN", 0x06004000):
        raise ValueError("Unexpected Saturn boot program.")
    records = {item.path: item for item in disc.iso.walk() if not item.is_dir}
    for program in config.load(str(ROOT / "game.toml")).modules:
        data = module if program.source == record.path else disc.read_file(records[program.source])
        write_changed(Path(program.file), data)
    write_changed(PRIVATE / "disc-location.txt", (str(cue) + "\n").encode())
    print(f"Verified all {len(tracks)} tracks. {record.name} loads at 0x{disc.ip.first_read_addr:08X}.")


def generate_game():
    game = config.load(str(ROOT / "game.toml"))
    if any(not Path(module.file).is_file() for module in game.modules):
        raise ValueError("Import your disc with port.py prepare first.")
    signatures = {}
    for module in game.modules:
        if module.callable_entry:
            data = Path(module.file).read_bytes()
            prefix = zlib.crc32(data[:64])
            if prefix in signatures:
                raise ValueError("Two stage modules have the same code signature.")
            signatures[prefix] = zlib.crc32(data)
    table = "".join(f"    {{0x{key:08X}u, 0x{value:08X}u}},\n" for key, value in signatures.items())
    write_changed(GENERATED / "stage-signatures.inc", table.encode())
    stamp = GENERATED / "inputs.json"
    sources = recomp_build.inputs(game)
    sources["Terra Diver discovery"] = sha1(ROOT / "tools" / "recompile.py")
    sources["Combat scheduler"] = sha1(ROOT / "tools" / "combat_codegen.py")
    sources["Saturn routine names"] = sha1(ROOT / "tools" / "saturn_symbols.py")
    sources["Ōbu lock banks"] = sha1(ROOT / "tools" / "ship_codegen.py")
    inputs = json.dumps(sources, sort_keys=True).encode()
    if stamp.is_file() and stamp.read_bytes() == inputs and (GENERATED / "CMakeLists.txt").exists():
        return
    stamp.unlink(missing_ok=True)
    generate_native(game, GENERATED)
    write_changed(stamp, inputs)


def build_game(args):
    generate_game()
    output = args.output.resolve()
    subprocess.run(["cmake", "-S", str(GENERATED), "-B", str(output), "-G", "Ninja",
                    "-DCMAKE_BUILD_TYPE=Release", f"-DSATURN_RUNTIME={VENDOR / 'runtime'}",
                    f"-DSATURN_EXTRA={ROOT / 'cmake' / 'game.cmake'}", "-DSATURN_NO_NET=ON",
                    "-DSATURN_REQUIRE_SDL=ON", "-DSATURN_VDP1_GPL=ON", *args.cmake], check=True)
    subprocess.run(["cmake", "--build", str(output), "--target", "saturn",
                    "--parallel", str(args.jobs)], check=True)
    write_changed(output / "disc-location.txt", (PRIVATE / "disc-location.txt").read_bytes())
    print(f"Built TerraDiver in {output}")


def main():
    from tools import editions
    cli = argparse.ArgumentParser(description=__doc__)
    actions = cli.add_subparsers(dest="action", required=True)
    importer = actions.add_parser("prepare", help="verify all tracks and extract the game program locally")
    importer.add_argument("cue", type=Path)
    arcade = actions.add_parser("prepare-stv", help="verify and recompile the Japanese arcade cartridge and cabinet BIOS")
    arcade.add_argument("cartridge", type=Path, help="sokyugrt.zip")
    arcade.add_argument("bios", type=Path, help="stvbios.zip with epr-20091.ic8")
    arcade.add_argument("--jobs", type=int, default=min(6, os.cpu_count() or 1))
    arcade.add_argument("--output", type=Path, default=ROOT / "build" / "stv")
    arcade.add_argument("cmake", nargs="*", help="additional CMake definitions after --")
    ps = actions.add_parser("prepare-playstation", help="build Special Mode and import Ōbu for Saturn")
    ps.add_argument("disc", type=Path, help="SLPS-01172 split-track CUE or CHD")
    ps.add_argument("--jobs", type=int, default=2)
    media = actions.add_parser("prepare-media", help="import the collection's music, radio and movies")
    media.add_argument("--ffmpeg", type=Path, help="FFmpeg executable for movie import")
    media.add_argument("--core", type=Path, help="PCSX ReARMed library for missing sequenced music")
    media.add_argument("--bios", type=Path, help="Japanese SCPH-5500 BIOS for music import")
    player = actions.add_parser("play", help="choose the original Saturn game, Ōbu, or Special Mode")
    player.add_argument("edition", choices=editions.EDITIONS, nargs="?")
    player.add_argument("options", nargs=argparse.REMAINDER, help="native runtime options after --")
    actions.add_parser("generate", help="translate the game to C++")
    builder = actions.add_parser("build", help="compile the native SDL3 executable")
    builder.add_argument("--output", type=Path, default=ROOT / "build" / "host")
    builder.add_argument("--jobs", type=int, default=min(8, os.cpu_count() or 1))
    builder.add_argument("cmake", nargs=argparse.REMAINDER, help="pass extra CMake options after --")
    args = cli.parse_args()
    if args.action == "prepare":
        prepare(args.cue)
    elif args.action == "prepare-stv":
        from tools import stv
        stv.prepare(args.cartridge, args.bios, args.jobs, args.output.resolve(), args.cmake)
    elif args.action == "prepare-playstation":
        editions.prepare(args.disc, args.jobs)
    elif args.action == "prepare-media":
        from tools import collection
        collection.prepare(args.ffmpeg, args.core, args.bios)
    elif args.action == "play":
        options = args.options[1:] if args.options[:1] == ["--"] else args.options
        raise SystemExit(editions.play(args.edition, options))
    elif args.action == "generate":
        generate_game()
    else:
        if args.cmake[:1] == ["--"]:
            args.cmake = args.cmake[1:]
        build_game(args)


if __name__ == "__main__":
    try:
        main()
    except (OSError, ValueError, DiscError, subprocess.CalledProcessError) as error:
        raise SystemExit(str(error)) from error
