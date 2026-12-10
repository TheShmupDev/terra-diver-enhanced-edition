"""Package Terra Diver Enhanced Edition from a native game, setup wizard and matching SDL3 library."""
import argparse
import hashlib
import os
from pathlib import Path
import plistlib
import re
import shutil
import subprocess
import sys
import tarfile
import tempfile
import zipfile

from PIL import Image

ROOT = Path(__file__).resolve().parents[1]
VENDOR = ROOT / 'vendor/saturn-recomp'
FONTS = VENDOR / 'runtime/third_party/inter'
TITLE = 'Terra Diver Enhanced Edition'
ICONS = ROOT / 'src/desktop'
VERSION = (ROOT / 'setup/VERSION').read_text().strip()
DOWNLOADS = ('Terra-Diver-Enhanced-Edition-Windows-x64.exe', 'Terra-Diver-Enhanced-Edition-Mac-Apple-Silicon.dmg',
             'Terra-Diver-Enhanced-Edition-Linux-x64.deb', 'Terra-Diver-Enhanced-Edition-Linux-x64.tar.gz')

GUIDES = {
    'windows': 'Windows x64: Open the .exe. Keep the default install folder or choose a new or empty one, then select Finish.',
    'macos': f'Apple Silicon Mac (13+): Open the .dmg. Drag {TITLE} to Applications and open it.',
    'linux': f'Linux x64 (Ubuntu 24.04 or compatible): Install the .deb, or extract the .tar.gz and open {TITLE}.',
}


def guide(platform=None):
    install = GUIDES[platform] if platform else '\n'.join(GUIDES.values())
    return (f'{TITLE}\n\n1. Install\n{install}\n\n'
            f'2. Open {TITLE}\nOn Files, choose either edition. The launcher does not download game files.\nArcade (ST-V): Choose BIOS ZIP for stvbios.zip (Japanese BIOS) and Choose Arcade Game ZIP for sokyugrt.zip. Keep them zipped. If both are together, choose either ZIP to find the other.\nSega Saturn: Choose Saturn disc folder for your Japanese Rev A disc folder with all tracks. No Arcade ROM or BIOS is needed.\nOptional Ōbu ship: Choose PlayStation disc for your Japanese SLPS-01172 ISO, CUE or data BIN.\n'
            'Choose Japanese, Raizing English, or Full English under Game > In-game language. Launcher language changes only the launcher.\n\n'
            '3. Play\nIn the top-right dropdown, choose an installed edition, then press the green Play button. Choose difficulty for the selected edition in Game. Saturn defaults to 5, matching Arcade level 4. Use Play for bomb scoring and slowdown. Fresh profiles use Original; choose Fixed to enable all three scoring fixes. In Leaderboards > Pilot, enter your name and choose Create. Sharing scores and replays is optional and applies to future eligible runs. Change pilot name keeps your scores on the same pilot.\n'
            'Choose Original or Fixed on the leaderboards to compare runs using the same rules. Esc pauses. F10 toggles Hitboxes / Hurtboxes without restarting.\n'
            'Install Ōbu on Files and enable it for the editions you play under Gameplay > Enable Ōbu.\n'
            'Arcade controls: press LB/L1 (left shoulder), then Start / Menu. On a keyboard, press A then Enter. Change Coin (arcade) in Controls if needed.\n\n'
            '4. Replays\nOpen Replays and choose Record. Quit the game to save your run.\n'
            'Choose Export replay for a local .tdr file. To share online, allow replay uploads under Leaderboards > Pilot, then choose Share & copy link in Replays.\n'
            'Select Watch on the website to open a replay in the installed launcher. On Linux, install the .deb for website replay links.\n'
            'In the launcher, open Leaderboards > Full leaderboard and choose Watch. In game, press Esc > Online leaderboard and choose View Replay when it is available; confirm before leaving your run. Use Import copied link in Replays for a private share link.\n')


PORTABLE_DOWNLOADS = ('Terra-Diver-Enhanced-Edition-Windows-x64.zip',
                      'Terra-Diver-Enhanced-Edition-macOS-arm64.zip')


def short_release_notes():
    source = ROOT / '.github' / 'release-notes' / f'v{VERSION}.md'
    lines = []
    for line in source.read_text(encoding='utf-8').splitlines():
        if line.startswith('- '):
            lines.append(line.replace('**', '').replace('`', ''))
    if not 2 <= len(lines) <= 4 or any(not 3 <= len(line.encode('utf-8')) <= 240 for line in lines):
        raise SystemExit(f'{source.name} must contain 2–4 short release bullets, each at most 240 UTF-8 bytes.')
    return '\n'.join(lines) + '\n'


def make_archive(output):
    missing = [name for name in DOWNLOADS if not (output / name).is_file()]
    if missing:
        raise SystemExit('Build each platform first. Missing: ' + ', '.join(missing))
    instructions = guide()
    notes = short_release_notes()
    with tempfile.TemporaryDirectory(dir=output) as scratch:
        work = Path(scratch)
        guide_file = work / 'Start Here.txt'
        guide_file.write_text(instructions, encoding='utf-8')
        bundle = work / 'Terra-Diver-Enhanced-Edition.zip'
        with zipfile.ZipFile(bundle, 'w') as archive:
            for path in (guide_file, *(output / name for name in DOWNLOADS)):
                archive.write(path, path.name)
        manifest = work / 'terra-diver-updates.txt'
        rows = [VERSION]
        for name in DOWNLOADS:
            package = output / name
            digest = hashlib.sha256()
            with package.open('rb') as stream:
                for block in iter(lambda: stream.read(1024 * 1024), b''):
                    digest.update(block)
            rows.append(f'{name} {package.stat().st_size} {digest.hexdigest()}')
        manifest.write_text('\n'.join(rows) + '\n', encoding='ascii')
        release_notes = work / 'terra-diver-release-notes.txt'
        release_notes.write_text(notes, encoding='utf-8')
        os.replace(release_notes, output / release_notes.name)
        os.replace(manifest, output / manifest.name)
        os.replace(guide_file, output / guide_file.name)
        os.replace(bundle, output / bundle.name)


def notices(target, windows):
    target.mkdir()
    files = [(VENDOR / 'LICENSE', 'LICENSE'), (VENDOR / 'THIRD_PARTY.md', 'THIRD_PARTY.md'),
             (VENDOR / 'runtime/third_party/imgui/LICENSE.txt', 'imgui.txt'), (FONTS / 'LICENSE.txt', 'inter.txt'),
             (VENDOR / 'runtime/third_party/rcheevos/LICENSE', 'rcheevos.txt')]
    files.extend((ROOT / 'licenses' / n, n) for n in ('CRT-filters.txt', 'SDL3.txt', 'Mednafen-GPL2.txt', 'miniz.txt', 'launcher-japanese-font.txt'))
    if windows:
        files.append((ROOT / 'vendor/nvapi/License.txt', 'NVIDIA-NVAPI.txt'))
    for source, name in files:
        shutil.copyfile(source, target / name)


def mac_bundle(work, output, engine, arcade, wizard, sdl):
    volume = work / 'volume'
    app = volume / (TITLE + '.app')
    contents = app / 'Contents'
    binaries = contents / 'MacOS'
    assets = contents / 'Resources'
    libs = contents / 'Frameworks'
    for d in (binaries, assets, libs):
        d.mkdir(parents=True)
    for src, name in ((engine, 'TerraDiver'), (arcade, 'TerraDiverSTV'), (wizard, 'TerraDiverSetup')):
        target = binaries / name
        shutil.copy2(src, target)
        deps = subprocess.check_output(['otool', '-L', target], text=True).splitlines()[1:]
        old = next(line.strip().split(' (')[0] for line in deps if 'libSDL3' in line)
        changes = ['-change', old, '@executable_path/../Frameworks/libSDL3.0.dylib']
        commands = subprocess.check_output(['otool', '-l', target], text=True)
        for path in re.findall(r'cmd LC_RPATH\s+cmdsize \d+\s+path (/.+?) \(offset \d+\)', commands):
            changes.extend(['-delete_rpath', path])
        subprocess.run(['install_name_tool', *changes, target], check=True)
    shutil.copy2(sdl, libs / 'libSDL3.0.dylib')
    shutil.copy2(FONTS / 'Inter-Regular.ttf', assets)
    shutil.copy2(ICONS / 'TerraDiver.icns', assets)
    shutil.copyfile(ROOT / 'setup/VERSION', assets / 'VERSION')
    (assets / 'terra-diver-release-notes.txt').write_text(short_release_notes(), encoding='utf-8')
    notices(assets / 'licenses', False)
    info = dict(CFBundleExecutable='TerraDiverSetup', CFBundleName=TITLE, CFBundleDisplayName=TITLE,
                CFBundleIdentifier='local.terradiver.playtest', CFBundlePackageType='APPL', CFBundleVersion=VERSION,
                CFBundleURLTypes=[dict(CFBundleURLName='Terra Diver replay', CFBundleURLSchemes=['terradiver'])],
                CFBundleShortVersionString=VERSION, CFBundleIconFile='TerraDiver.icns', LSMinimumSystemVersion='13.0',
                NSHighResolutionCapable=True)
    (contents / 'Info.plist').write_bytes(plistlib.dumps(info))
    for item in (libs / 'libSDL3.0.dylib', binaries / 'TerraDiver', binaries / 'TerraDiverSTV', app):
        subprocess.run(['codesign', '--force', '--sign', '-', item], check=True)
    subprocess.run(['codesign', '--verify', '--deep', '--strict', app], check=True)
    portable = work / PORTABLE_DOWNLOADS[1]
    subprocess.run(['ditto', '-c', '-k', '--keepParent', app, portable], check=True)
    os.replace(portable, output / portable.name)
    (volume / 'Applications').symlink_to('/Applications')
    (volume / 'Start Here.txt').write_text(guide('macos'))
    artifact = work / 'Terra-Diver-Enhanced-Edition-Mac-Apple-Silicon.dmg'
    subprocess.run(['hdiutil', 'create', '-quiet', '-srcfolder', volume, '-volname', TITLE, '-format', 'UDZO', artifact], check=True)
    os.replace(artifact, output / artifact.name)


def payload(work, platform, engine, arcade, wizard, sdl):
    root = work / TITLE
    game = root / 'Game'
    game.mkdir(parents=True)
    windows = platform == 'windows'
    shutil.copy2(engine, game / ('TerraDiver.exe' if windows else 'TerraDiver'))
    shutil.copy2(arcade, game / ('TerraDiverSTV.exe' if windows else 'TerraDiverSTV'))
    shutil.copy2(wizard, root / (TITLE + ('.exe' if windows else '')))
    shutil.copyfile(ROOT / 'setup/VERSION', root / 'VERSION')
    (root / 'terra-diver-release-notes.txt').write_text(short_release_notes(), encoding='utf-8')
    if windows:
        shutil.copyfile(ROOT / 'setup/upgrade.ps1', root / 'upgrade.ps1')
        for folder in (root, game):
            shutil.copy2(sdl, folder / 'SDL3.dll')
    else:
        (game / 'lib').mkdir()
        shutil.copy2(sdl, game / 'lib/libSDL3.so.0')
    shutil.copy2(FONTS / 'Inter-Regular.ttf', root)
    notices(root / 'licenses', windows)
    shutil.copy2(ICONS / ('TerraDiver.ico' if windows else 'TerraDiver.png'), root)
    (root / 'Start Here.txt').write_text(guide(platform), encoding='utf-8')
    return root


def linux_packages(work, output, root):
    tar = work / 'Terra-Diver-Enhanced-Edition-Linux-x64.tar.gz'
    def public_owner(member):
        member.uid = member.gid = 0
        member.uname = member.gname = 'root'
        return member

    with tarfile.open(tar, 'w:gz') as archive:
        # A stable entry point lets an upgrade replace the managed files as one directory.
        archive.add(root, arcname=f'{TITLE}/app', filter=public_owner)
        entry = tarfile.TarInfo(f'{TITLE}/{TITLE}')
        entry.type = tarfile.SYMTYPE
        entry.linkname = f'app/{TITLE}'
        entry.mode = 0o755
        archive.addfile(entry)
    deb = work / 'deb'
    app = deb / 'opt/terra-diver-enhanced-edition'
    app.parent.mkdir(parents=True)
    root.rename(app)
    meta = deb / 'DEBIAN'
    meta.mkdir()
    (meta / 'control').write_text(f'Package: terra-diver-enhanced-edition\nVersion: {VERSION}\nArchitecture: amd64\n'
                                   f'Maintainer: {TITLE}\nSection: games\nPriority: optional\n'
                                   'Provides: terra-diver-playtest\nReplaces: terra-diver-playtest\nConflicts: terra-diver-playtest\n'
                                   'Depends: libc6 (>= 2.38), libstdc++6, libgcc-s1, curl, pkexec\n'
                                   f'Description: {TITLE} and first-time setup\n')
    launcher = deb / 'usr/share/applications/terra-diver-enhanced-edition.desktop'
    launcher.parent.mkdir(parents=True)
    launcher.write_text(f'[Desktop Entry]\nType=Application\nName={TITLE}\n'
                        f'Exec="/opt/terra-diver-enhanced-edition/{TITLE}" %u\nMimeType=x-scheme-handler/terradiver;\nIcon=terra-diver-enhanced-edition\nTerminal=false\nCategories=Game;ArcadeGame;\n')
    icon = deb / 'usr/share/icons/hicolor/256x256/apps/terra-diver-enhanced-edition.png'
    icon.parent.mkdir(parents=True)
    with Image.open(app / 'TerraDiver.png') as im:
        im.resize((256, 256), Image.Resampling.LANCZOS).save(icon)
    package = work / 'Terra-Diver-Enhanced-Edition-Linux-x64.deb'
    subprocess.run(['dpkg-deb', '--root-owner-group', '--build', deb, package], check=True)
    for artifact in (package, tar):
        os.replace(artifact, output / artifact.name)


def main():
    cli = argparse.ArgumentParser(description=__doc__)
    sub = cli.add_subparsers(dest='platform', required=True)
    for platform in ('macos', 'windows', 'linux'):
        cmd = sub.add_parser(platform)
        for arg in ('engine', 'arcade', 'wizard', 'sdl', 'output'):
            cmd.add_argument(arg, type=Path)
    sub.add_parser('archive', help='combine the installers and setup guide').add_argument('output', type=Path)
    # Accept the command used by older release scripts.
    argv = sys.argv[1:]
    if argv[:1] == ['kit']:
        argv[0] = 'archive'
    args = cli.parse_args(argv)
    args.output.mkdir(parents=True, exist_ok=True)
    if args.platform == 'archive':
        make_archive(args.output)
        return
    with tempfile.TemporaryDirectory(dir=args.output) as scratch:
        work = Path(scratch).resolve()
        if args.platform == 'macos':
            mac_bundle(work, args.output, args.engine, args.arcade, args.wizard, args.sdl)
        else:
            root = payload(work, args.platform, args.engine, args.arcade, args.wizard, args.sdl)
            if args.platform == 'linux':
                linux_packages(work, args.output, root)
            else:
                artifact = work / 'Terra-Diver-Enhanced-Edition-Windows-x64.exe'
                subprocess.run([os.environ.get('MAKENSIS', 'makensis'), '-V2', '-DVERSION=' + VERSION, '-DPAYLOAD=' + str(root),
                                '-DOUTPUT=' + str(artifact), str(ROOT / 'setup/installer.nsi')], check=True)
                os.replace(artifact, args.output / artifact.name)
                portable = work / PORTABLE_DOWNLOADS[0]
                with zipfile.ZipFile(portable, 'w', compression=zipfile.ZIP_DEFLATED) as archive:
                    for item in sorted(root.rglob('*')):
                        if item.is_file():
                            archive.write(item, item.relative_to(root))
                os.replace(portable, args.output / portable.name)


if __name__ == '__main__':
    main()
