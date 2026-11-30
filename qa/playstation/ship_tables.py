"""Check the converted ship's shot geometry, timing and damage from all three original images."""
import argparse
from pathlib import Path
import sys

ROOT = Path(__file__).resolve().parents[2]
sys.path[:0] = [str(ROOT), str(ROOT / 'vendor/saturn-recomp/src')]
from saturnrecomp.disc import Disc
from tools import oubu, stv


def main():
    cli = argparse.ArgumentParser(description=__doc__)
    cli.add_argument('playstation', type=Path)
    cli.add_argument('saturn', type=Path)
    cli.add_argument('cartridge', type=Path)
    args = cli.parse_args()
    _, _, ps = oubu.ship_assets(args.playstation)
    saturn = Disc(str(args.saturn))
    record = saturn.iso.find('0SSSOQ.BIN')
    resident = saturn.read(record.lba, record.size)
    arcade, = stv.read_chips(args.cartridge, stv.CHIPS[:1])
    for label, data, row, templates in [
        ('Saturn', resident, 0x06073c8c, 0x0606b324),
        ('ST-V', arcade[0x1000:], 0x0606f490, 0x0606223c),
    ]:
        oubu.shot_row(ps, data, row, templates)
        print(f'{label} matches all PlayStation Ōbu shot lists, projectile records and all six firing schedules.')


if __name__ == '__main__':
    main()
