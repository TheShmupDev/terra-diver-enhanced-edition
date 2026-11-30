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
            for _ in range(6964 - 1):
                step()
            assert read(0x0608da80, 1) == b'\x0c', 'Demo ended early'
            step()
            assert read(0x0608da80, 1) == b'\x07', 'Ranking did not open on refresh 6965'
            # On the entry refresh VDP1 is still displaying the outgoing demo.
            digest = sha256()
            for _ in range(6966, 7768):
                step()
                digest.update(sha256(frame().tobytes()).digest()[:12])
            assert digest.hexdigest() == expected, 'Ranking pixels or insert-coin blink changed'
            step()
            assert read(0x0608da80, 1) == b'\x03', 'Ranking did not end on refresh 7768'


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ('binary', 'cartridge'):
        parser.add_argument(name, type=lambda p: Path(p).resolve(strict=True))
    args = parser.parse_args()
    check(args.binary, args.cartridge)
    print('Ranking opened on refresh 6965. All 802 following refreshes matched.')
