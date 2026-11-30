"""Check the native picture against the Japanese disc in Beetle Saturn. Requires Pillow."""
import argparse
from pathlib import Path
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'vendor' / 'saturn-recomp' / 'src'))
from PIL import Image, ImageChops, ImageStat
from saturnrecomp.reference import Core, OPTIONS, presses


def compare(core_file, bios, cue, shots):
    # The BIOS and drive delays differ. Align the title and the gameplay
    # introduction separately. The opening of Stage 1 still has small differences.
    pairs = {952: 300, 2816: 1700, 3400: 2050, 4869: 2979}
    inputs = presses('2100:START,2110:,2800:START,2810:,3120:START,3130:,3430:A,3440:,3660:A,3670:,3900:A,3910:')
    with tempfile.TemporaryDirectory() as temp:
        # Beetle's SMPC battery RAM starts with a valid flag, seven Saturn
        # RTC bytes and four settings bytes. Tuesday 28 January 1997, noon.
        rtc = Path(temp) / (cue.stem + '.smpc')
        rtc.write_bytes(bytes.fromhex('01 19 97 21 28 12 00 00 00 00 00 00'))
        options = dict(OPTIONS, beetle_saturn_autortc='disabled')
        core = Core(str(core_file), str(bios), str(cue), options=options, save_dir=temp)
        try:
            for frame in range(1, max(pairs) + 1):
                for port, buttons in inputs.get(frame, []):
                    core.pads[port] = buttons
                core.run()
                if frame not in pairs:
                    continue
                with Image.open(shots / f'shot-{pairs[frame]}.png') as png:
                    native = png.convert('RGB')
                result = core.frame
                original = Image.frombytes('RGB', (result.width, result.height), result.rgb)
                x = (original.width - native.width) // 2
                y = (original.height - native.height) // 2
                view = original.crop((x, y, x + native.width, y + native.height))
                delta = ImageChops.difference(view, native)
                if frame in (3400, 4869):
                    name, minimum, maximum = ('Pilot selection', 0.92, 5) if frame == 3400 else ('Stage 1 opening', 0.85, 5)
                    error = sum(ImageStat.Stat(delta).mean) / 3
                    identical = delta.getcolors(native.width * native.height)
                    exact = sum(count for count, rgb in identical if rgb == (0, 0, 0)) / (native.width * native.height)
                    print(f'{name}: {exact:.2%} identical pixels, mean channel error {error:.2f}/255.')
                    if exact < minimum or error > maximum:
                        raise SystemExit(f'{name} differs from the verified Saturn reference tolerance.')
                elif delta.getbbox():
                    raise SystemExit(f'Beetle frame {frame} differs from native frame {pairs[frame]}.')
                else:
                    print(f'Beetle {frame} and native {pairs[frame]} match every visible pixel.')
        finally:
            core.close()


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    for field in ('core', 'bios_directory', 'cue', 'native_captures'):
        parser.add_argument(field, type=Path)
    args = parser.parse_args()
    compare(*(p.resolve() for p in (args.core, args.bios_directory, args.cue, args.native_captures)))
