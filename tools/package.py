"""Assemble a private playable folder from a native build and the imported Rev A disc."""
import argparse
import hashlib
from pathlib import Path
import plistlib
import shutil
import subprocess
import sys
import tempfile
import tomllib

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT))
from port import PRIVATE, prepare
from saturnrecomp.disc import parse_cue


def pack_disc(cue, destination):
    destination.mkdir(parents=True)
    lines = ['CATALOG 0000000000000']
    for track in parse_cue(str(cue)):
        name = f'track{track.number:02}.bin'
        shutil.copyfile(track.path, destination / name)
        lines += [f'FILE "{name}" BINARY', f'  TRACK {track.number:02} {track.mode}']
        offset = track.file_offset // track.sector_size
        if track.number != 1:
            lines.append('    INDEX 00 00:00:00')
        lines.append(f'    INDEX 01 {offset // 4500:02}:{offset // 75 % 60:02}:{offset % 75:02}')
    (destination / 'game.cue').write_text('\n'.join(lines) + '\n', encoding='ascii')


def pack_playstation(kind, binary, sdl, destination, notices):
    from tools.editions import FRAMEWORK, PROJECT, playstation_disc, verify_cue
    cue = playstation_disc()
    verify_cue(cue)
    name = 'TerraDiverSpecial.exe' if kind == 'windows' else 'TerraDiverSpecial'
    runtime = destination / 'runtime'
    runtime.mkdir(parents=True)
    game = runtime / name
    shutil.copy2(binary, game)
    for entry in ('assets', 'bios', 'mods/bundled'):
        shutil.copytree(binary.parent / entry, runtime / entry)
    shutil.copy2(binary.with_suffix('.execution.json'), runtime)
    if kind == 'macos':
        deps = subprocess.check_output(['otool', '-L', game], text=True).splitlines()[1:]
        for line in deps:
            dependency = line.strip().split(' (')[0]
            if dependency.startswith(('/usr/lib/', '/System/Library/')):
                continue
            src = Path(dependency)
            if src.name.startswith('libSDL3'):
                src = sdl
            shutil.copy2(src, runtime / src.name)
            subprocess.run(['install_name_tool', '-change', dependency, '@loader_path/' + src.name, game], check=True)
            subprocess.run(['codesign', '--force', '--sign', '-', runtime / src.name], check=True)
            if src.name.startswith('libcrypto'):
                shutil.copy2(src.parents[1] / 'LICENSE.txt', notices / 'OpenSSL.txt')
        subprocess.run(['codesign', '--force', '--sign', '-', game], check=True)
    else:
        shutil.copy2(sdl, runtime / ('SDL3.dll' if kind == 'windows' else 'libSDL3.so.0'))
        for pattern in (('*.dll',) if kind == 'windows' else ('*.so*',)):
            for dep in binary.parent.glob(pattern):
                if dep.is_file():
                    shutil.copy2(dep, runtime)
    for name in ('LICENSE', 'THIRD_PARTY_ATTRIBUTION.md'):
        shutil.copy2(FRAMEWORK / name, notices / ('PlayStation-' + name))
    pack_disc(cue, destination / 'disc')
    config = (PROJECT / 'game.toml').read_text(encoding='utf-8')
    exe = tomllib.loads(config)['game']['exe']
    shutil.copy2(PROJECT / exe, destination / exe)
    config = '\n'.join('disc = "disc/game.cue"' if line.startswith('disc = ') else line
                       for line in config.splitlines()) + '\n'
    (destination / 'game.toml').write_text(config, encoding='utf-8')
    digest = hashlib.sha256()
    for path in sorted(runtime.rglob('*')):
        if path.is_file():
            digest.update(path.relative_to(runtime).as_posix().encode())
            with path.open('rb') as stream:
                digest.update(hashlib.file_digest(stream, 'sha256').digest())
    (destination / 'runtime-id.txt').write_text(digest.hexdigest() + '\n', encoding='ascii')


def bundle(kind, executable, sdl, output, with_disc, stv_binary=None, with_media=False, ps_binary=None):
    if (with_media or ps_binary) and not with_disc:
        raise ValueError('Personal media and PlayStation builds require --with-disc.')
    if output.exists():
        raise ValueError(f'{output} exists. Pick a new output directory.')
    cue = Path((PRIVATE / 'disc-location.txt').read_text().strip())
    if with_disc:
        prepare(cue)
    output.parent.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(dir=output.parent) as scratch:
        package = Path(scratch) / output.name
        package.mkdir()
        assets = package
        if kind == 'macos':
            contents = package / 'Contents'
            bin_dir = contents / 'MacOS'
            library_dir = contents / 'Frameworks'
            assets = contents / 'Resources'
            bin_dir.mkdir(parents=True)
            library_dir.mkdir()
            assets.mkdir()
            binary = bin_dir / 'TerraDiver'
            lib = library_dir / 'libSDL3.0.dylib'
            shutil.copy2(sdl, lib)
            shutil.copy2(executable, binary)
            deps = subprocess.check_output(['otool', '-L', str(binary)], text=True)
            dependency = next(line.strip().split(' (')[0] for line in deps.splitlines() if 'libSDL3' in line)
            subprocess.run(['install_name_tool', '-change', dependency, '@executable_path/../Frameworks/' + lib.name,
                            str(binary)], check=True)
            info = dict(CFBundleExecutable='TerraDiver', CFBundleName='Terra Diver', CFBundlePackageType='APPL',
                        CFBundleIdentifier='local.terradiver.native', CFBundleVersion='1', CFBundleShortVersionString='0.1',
                        NSHighResolutionCapable=True)
            (contents / 'Info.plist').write_bytes(plistlib.dumps(info))
        elif kind == 'windows':
            shutil.copy2(executable, package / 'TerraDiver.exe')
            shutil.copy2(sdl, package / 'SDL3.dll')
        else:
            (package / 'lib').mkdir()
            shutil.copy2(executable, package / 'TerraDiver')
            shutil.copy2(sdl, package / 'lib/libSDL3.so.0')
        if stv_binary:
            from tools.stv import ASSETS as stv_assets
            name = 'TerraDiverSTV.exe' if kind == 'windows' else 'TerraDiverSTV'
            companion = (bin_dir if kind == 'macos' else package) / name
            shutil.copy2(stv_binary, companion)
            if kind == 'macos':
                deps = subprocess.check_output(['otool', '-L', str(companion)], text=True)
                dependency = next(line.strip().split(' (')[0] for line in deps.splitlines() if 'libSDL3' in line)
                subprocess.run(['install_name_tool', '-change', dependency,
                                '@executable_path/../Frameworks/' + lib.name, str(companion)], check=True)
            if with_disc:
                target = assets / 'stv'
                target.mkdir()
                for filename in ('cartridge.bin', 'firmware.bin', 'cabinet.bin'):
                    shutil.copyfile(stv_assets / filename, target / filename)
                if (stv_assets / 'music/STG01.pcm').is_file():
                    shutil.copytree(stv_assets / 'music', target / 'music', ignore=shutil.ignore_patterns('tmp*'))
                if (stv_assets / 'special-rank.bin').is_file():
                    shutil.copyfile(stv_assets / 'special-rank.bin', target / 'special-rank.bin')
                if all((stv_assets / f).is_file() for f in ('oubu.bin', 'oubu-web.bin')):
                    for filename in ('oubu.bin', 'oubu-web.bin'):
                        shutil.copyfile(stv_assets / filename, target / filename)
        notices = assets / 'licenses'
        notices.mkdir()
        runtime = ROOT / 'vendor' / 'saturn-recomp'
        for name in ('LICENSE', 'THIRD_PARTY.md'):
            shutil.copy2(runtime / name, notices / name)
        shutil.copy2(ROOT / 'licenses' / 'SDL3.txt', notices)
        shutil.copy2(ROOT / 'licenses' / 'Mednafen-GPL2.txt', notices)
        shutil.copy2(ROOT / 'licenses' / 'CRT-filters.txt', notices)
        if kind == 'windows':
            shutil.copy2(ROOT / 'vendor' / 'nvapi' / 'License.txt', notices / 'NVIDIA-NVAPI.txt')
        for name in ('imgui/LICENSE.txt', 'inter/LICENSE.txt', 'rcheevos/LICENSE'):
            origin = runtime / 'runtime' / 'third_party' / name
            shutil.copy2(origin, notices / (origin.parent.name + '.txt'))
        if with_disc:
            if with_media:
                from tools.collection import LIBRARY
                index = LIBRARY / 'index.tsv'
                if not index.is_file():
                    raise ValueError('Import the music and movies with port.py prepare-media first.')
                rows = index.read_text(encoding='utf-8').splitlines()
                target = assets / 'collection'
                target.mkdir()
                for row in rows:
                    _, _, stem, width, _, *media_type = row.split('\t')
                    files = ('.bmp',) if media_type == ['still'] else (('.wav', '.yuv') if int(width) else ('.wav',))
                    for extension in files:
                        name = Path(stem + extension)
                        (target / name.parent).mkdir(exist_ok=True)
                        shutil.copyfile(LIBRARY / name, target / name)
                shutil.copy2(index, target / index.name)
            if ps_binary:
                pack_playstation(kind, ps_binary, sdl, assets / 'playstation', notices)
            pack_disc(cue, assets / 'disc')
            variant = PRIVATE / 'variants/saturn-oubu'
            if all((variant / f).is_file() for f in ('oubu.cue', 'oubu.iso', 'oubu-web.bin')):
                from tools.oubu import saturn_tables
                folder = assets / 'saturn-oubu'
                folder.mkdir()
                shutil.copyfile(variant / 'oubu.iso', folder / 'oubu.iso')
                layout = (assets / 'disc/game.cue').read_text(encoding='ascii')
                layout = layout.replace('FILE "track', 'FILE "../disc/track')
                layout = layout.replace('../disc/track01.bin', 'oubu.iso').replace('MODE1/2352', 'MODE1/2048')
                (folder / 'game.cue').write_text(layout, encoding='ascii')
                (folder / 'tables.txt').write_text(saturn_tables(variant / 'oubu.cue') + '\n', encoding='ascii')
        else:
            (assets / 'disc-location.txt').write_text(str(cue) + '\n', encoding='utf-8')
        if kind == 'macos':
            subprocess.run(['codesign', '--force', '--deep', '--sign', '-', str(package)], check=True)
            subprocess.run(['codesign', '--verify', '--deep', '--strict', str(package)], check=True)
        package.rename(output)


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('platform', choices=('macos', 'windows', 'linux'))
    parser.add_argument('binary', type=Path)
    parser.add_argument('sdl', type=Path)
    parser.add_argument('output', type=Path)
    parser.add_argument('--with-disc', action='store_true', help='include your verified game data for offline personal use')
    parser.add_argument('--stv-binary', type=Path, help='include the native arcade executable built for this platform')
    parser.add_argument('--with-media', action='store_true', help='include the prepared offline music and movies')
    parser.add_argument('--playstation-binary', type=Path, help='include the native Special Mode build and its disc')
    args = parser.parse_args()
    try:
        bundle(args.platform, args.binary, args.sdl, args.output.resolve(), args.with_disc, args.stv_binary,
               args.with_media, args.playstation_binary)
    except (OSError, ValueError, subprocess.CalledProcessError) as error:
        raise SystemExit(str(error)) from error
