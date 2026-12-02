"""Build a tester download from a native game, setup wizard and matching SDL3 library."""
import argparse
import os
from pathlib import Path
import plistlib
import re
import shutil
import subprocess
import tarfile
import tempfile
import zipfile

from PIL import Image, ImageDraw, ImageFont

ROOT = Path(__file__).resolve().parents[1]
VENDOR = ROOT / 'vendor/saturn-recomp'
FONTS = VENDOR / 'runtime/third_party/inter'
TITLE = 'Terra Diver Playtest'
VERSION = '0.4.0'
DOWNLOADS = ('Terra-Diver-Playtest-Windows-x64.exe', 'Terra-Diver-Playtest-Mac-Apple-Silicon.dmg',
             'Terra-Diver-Playtest-Linux-x64.deb', 'Terra-Diver-Playtest-Linux-x64.tar.gz')

GUIDES = {
    'windows': 'Windows x64: Open the .exe, then select Finish.',
    'macos': 'Apple Silicon Mac (13+): Open the .dmg. Drag Terra Diver Playtest to Applications and open it.',
    'linux': 'Linux x64 (Ubuntu 24.04 or compatible): Install the .deb, or extract the .tar.gz and open Terra Diver.',
}


def guide(platform=None):
    install = GUIDES[platform] if platform else '\n'.join(GUIDES.values())
    return (f'Terra Diver Playtest\n\n1. Install\n{install}\n\n'
            '2. Open Terra Diver\nOn Files, choose Download both editions, download one edition, or import your own files.\n'
            'Choose Japanese or English on Play. Experimental has online leaderboards and the optional fourth pilot, Ōbu.\n\n'
            '3. Play\nDuring setup, keep the suggested leaderboard name, roll another or enter your own. Online highscores are on by default. Play normally. The launcher sends new session highscores for verification when you reach rankings or leave the game. Change your name or opt out under Replays > Leaderboard settings.\n'
            'Select Enhanced Edition, ST-V Arcade, or Saturn. Enhanced Edition is selected by default when installed. Esc pauses.\n'
            'Install Ōbu on Experimental and enable it for the editions you play.\n'
            'Arcade controls: click the left stick to add a coin, then press Start / Menu. On a keyboard, press A then Enter.\n\n'
            '4. Replays\nOpen Replays and choose Record. Quit the game to save your run.\n'
            'Choose Export replay for a local .tdr file. To share online, allow replay uploads on Experimental, then choose Share & copy link.\n'
            'Under Replays > Online leaderboard, choose Watch beside a high score or the Stage 1 sample. Watched runs stay in your library. Use Import copied link for a private share link.\n')


def make_kit(output):
    missing = [name for name in DOWNLOADS if not (output / name).is_file()]
    if missing:
        raise SystemExit('Build each platform first. Missing: ' + ', '.join(missing))
    instructions = guide()
    with tempfile.TemporaryDirectory(dir=output) as scratch:
        work = Path(scratch)
        guide_file = work / 'Start Here.txt'
        guide_file.write_text(instructions, encoding='utf-8')
        bundle = work / 'Terra-Diver-Playtest-Kit.zip'
        with zipfile.ZipFile(bundle, 'w') as archive:
            for path in (guide_file, *(output / name for name in DOWNLOADS)):
                archive.write(path, path.name)
        os.replace(guide_file, output / guide_file.name)
        os.replace(bundle, output / bundle.name)


def make_icon(path):
    image = Image.new('RGBA', (1024, 1024))
    draw = ImageDraw.Draw(image)
    draw.rounded_rectangle((34, 34, 990, 990), radius=215, fill='#14252c')
    draw.rounded_rectangle((91, 91, 933, 933), radius=168, outline='#44636a', width=12)
    font = ImageFont.truetype(str(FONTS / 'Inter-SemiBold.ttf'), 448)
    draw.text((512, 485), 'TD', font=font, fill='#a9f2d5', anchor='mm', stroke_width=3)
    draw.rounded_rectangle((273, 744, 751, 774), radius=15, fill='#69c5ac')
    image.save(path)


def notices(target, windows):
    target.mkdir()
    files = [(VENDOR / 'LICENSE', 'LICENSE'), (VENDOR / 'THIRD_PARTY.md', 'THIRD_PARTY.md'),
             (VENDOR / 'runtime/third_party/imgui/LICENSE.txt', 'imgui.txt'), (FONTS / 'LICENSE.txt', 'inter.txt'),
             (VENDOR / 'runtime/third_party/rcheevos/LICENSE', 'rcheevos.txt')]
    files.extend((ROOT / 'licenses' / n, n) for n in ('CRT-filters.txt', 'SDL3.txt', 'Mednafen-GPL2.txt', 'miniz.txt'))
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
    make_icon(assets / 'Playtest.icns')
    notices(assets / 'licenses', False)
    info = dict(CFBundleExecutable='TerraDiverSetup', CFBundleName=TITLE, CFBundleDisplayName=TITLE,
                CFBundleIdentifier='local.terradiver.playtest', CFBundlePackageType='APPL', CFBundleVersion='4',
                CFBundleShortVersionString=VERSION, CFBundleIconFile='Playtest.icns', LSMinimumSystemVersion='13.0',
                NSHighResolutionCapable=True)
    (contents / 'Info.plist').write_bytes(plistlib.dumps(info))
    for item in (libs / 'libSDL3.0.dylib', binaries / 'TerraDiver', binaries / 'TerraDiverSTV', app):
        subprocess.run(['codesign', '--force', '--sign', '-', item], check=True)
    subprocess.run(['codesign', '--verify', '--deep', '--strict', app], check=True)
    (volume / 'Applications').symlink_to('/Applications')
    (volume / 'Start Here.txt').write_text(guide('macos'))
    artifact = work / 'Terra-Diver-Playtest-Mac-Apple-Silicon.dmg'
    subprocess.run(['hdiutil', 'create', '-quiet', '-srcfolder', volume, '-volname', TITLE, '-format', 'UDZO', artifact], check=True)
    os.replace(artifact, output / artifact.name)


def payload(work, platform, engine, arcade, wizard, sdl):
    root = work / TITLE
    game = root / 'Game'
    game.mkdir(parents=True)
    windows = platform == 'windows'
    shutil.copy2(engine, game / ('TerraDiver.exe' if windows else 'TerraDiver'))
    shutil.copy2(arcade, game / ('TerraDiverSTV.exe' if windows else 'TerraDiverSTV'))
    shutil.copy2(wizard, root / ('Terra Diver.exe' if windows else 'Terra Diver'))
    if windows:
        for folder in (root, game):
            shutil.copy2(sdl, folder / 'SDL3.dll')
    else:
        (game / 'lib').mkdir()
        shutil.copy2(sdl, game / 'lib/libSDL3.so.0')
    shutil.copy2(FONTS / 'Inter-Regular.ttf', root)
    notices(root / 'licenses', windows)
    make_icon(root / ('Playtest.ico' if windows else 'Playtest.png'))
    (root / 'Start Here.txt').write_text(guide(platform), encoding='utf-8')
    return root


def linux_packages(work, output, root):
    tar = work / 'Terra-Diver-Playtest-Linux-x64.tar.gz'
    def public_owner(member):
        member.uid = member.gid = 0
        member.uname = member.gname = 'root'
        return member

    with tarfile.open(tar, 'w:gz') as archive:
        archive.add(root, arcname=TITLE, filter=public_owner)
    deb = work / 'deb'
    app = deb / 'opt/terra-diver-playtest'
    app.parent.mkdir(parents=True)
    root.rename(app)
    meta = deb / 'DEBIAN'
    meta.mkdir()
    (meta / 'control').write_text(f'Package: terra-diver-playtest\nVersion: {VERSION}\nArchitecture: amd64\n'
                                   'Maintainer: Terra Diver Playtest\nSection: games\nPriority: optional\n'
                                   'Depends: libc6 (>= 2.38), libstdc++6, libgcc-s1, curl\n'
                                   'Description: Terra Diver native game and first-time setup\n')
    launcher = deb / 'usr/share/applications/terra-diver-playtest.desktop'
    launcher.parent.mkdir(parents=True)
    launcher.write_text('[Desktop Entry]\nType=Application\nName=Terra Diver Playtest\n'
                        'Exec="/opt/terra-diver-playtest/Terra Diver"\nIcon=terra-diver-playtest\nTerminal=false\nCategories=Game;ArcadeGame;\n')
    icon = deb / 'usr/share/icons/hicolor/256x256/apps/terra-diver-playtest.png'
    icon.parent.mkdir(parents=True)
    with Image.open(app / 'Playtest.png') as im:
        im.resize((256, 256), Image.Resampling.LANCZOS).save(icon)
    package = work / 'Terra-Diver-Playtest-Linux-x64.deb'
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
    sub.add_parser('kit', help='combine the finished installers and tester guide').add_argument('output', type=Path)
    args = cli.parse_args()
    args.output.mkdir(parents=True, exist_ok=True)
    if args.platform == 'kit':
        make_kit(args.output)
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
                artifact = work / 'Terra-Diver-Playtest-Windows-x64.exe'
                subprocess.run([os.environ.get('MAKENSIS', 'makensis'), '-V2', '-DVERSION=' + VERSION, '-DPAYLOAD=' + str(root),
                                '-DOUTPUT=' + str(artifact), str(ROOT / 'setup/playtest.nsi')], check=True)
                os.replace(artifact, args.output / artifact.name)


if __name__ == '__main__':
    main()
