"""Compare the first unattended JUET ranking with the original cartridge."""
import argparse
from hashlib import sha256
from pathlib import Path
import tempfile

from stv_accuracy import native


def check(binary, cartridge):
    # Each reference frame is the unscaled 352 x 224 RGB viewport from Beetle.
    expected = 'e937353b150d31089e7f6d8688cf42d5cdfd2816a07c38a2f14f16b72bd1f843'
    with tempfile.TemporaryDirectory() as folder:
        with native(binary, cartridge, Path(folder)) as (step, read, _, frame):
            for _ in range(6900 - 1):
                step()
            assert read(0x0608da80, 1) == b'\x0c', 'Expected the unattended demo at refresh 6900'
            for entry in range(6901, 7769):
                step()
                if read(0x0608da80, 1) == b'\x07':
                    break
            else:
                raise AssertionError('The unattended ranking never opened during the original ranking window')
            # On the entry refresh VDP1 is still displaying the outgoing demo.
            digest = sha256()
            for elapsed in range(1, 803):
                step()
                if read(0x0608da80, 1) != b'\x07':
                    raise AssertionError(f'Ranking opened at {entry} and ended after {elapsed} refreshes, original 803')
                digest.update(sha256(frame().tobytes()).digest()[:12])
            step()
            differences = []
            if entry != 6965:
                differences.append(f'ranking opened on refresh {entry}, original 6965')
            if digest.hexdigest() != expected:
                differences.append('the 802 pictures following entry differ from the original sequence')
            if read(0x0608da80, 1) != b'\x03':
                differences.append(f'expected the next scene 803 refreshes after entry (refresh {entry + 803})')
            if differences:
                raise AssertionError('. '.join(differences))


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ('binary', 'cartridge'):
        parser.add_argument(name, type=lambda p: Path(p).resolve(strict=True))
    args = parser.parse_args()
    check(args.binary, args.cartridge)
    print('Ranking opened on refresh 6965. All 802 following refreshes matched.')
