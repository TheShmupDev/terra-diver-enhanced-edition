"""Compare both Sega projectile initializers with SLPS-01172 for both players and every lock."""
import argparse
from pathlib import Path
import struct
import subprocess
from tempfile import TemporaryDirectory

from rank import ROOT
from tools.oubu import ship_assets, web_projectiles


def original(data, switched):
    from unicorn import Uc, UC_ARCH_MIPS, UC_MODE_MIPS32, UC_MODE_LITTLE_ENDIAN
    from unicorn.mips_const import UC_MIPS_REG_A0, UC_MIPS_REG_RA, UC_MIPS_REG_SP, UC_MIPS_REG_PC
    cpu = Uc(UC_ARCH_MIPS, UC_MODE_MIPS32 | UC_MODE_LITTLE_ENDIAN)
    cpu.mem_map(0, 0x200000)
    cpu.mem_write(0xc66c0, data)
    # These are the initial damage settings in a default Special Mode credit.
    for address, damage in ((0x4df90, 6), (0x4e2e4, 5), (0x4e2e8, 3)):
        cpu.mem_write(address, struct.pack('<I', damage))
    cpu.mem_write(0x4dfac, bytes([8]))
    entity = 0x1e0000
    for player in range(2):
        for web in (6, 7):
            cpu.mem_write(0x11d8d8 + player * 2, struct.pack('<H', 13 - web if switched else web))
            for ordinal in range(9):
                obj = bytearray(256)
                struct.pack_into('<4H', obj, 0xb2, ordinal, player, 0, 2 if web == 6 else 0)
                struct.pack_into('<I', obj, 0xc8, 0x801e2000)
                cpu.mem_write(entity, bytes(obj))
                cpu.reg_write(UC_MIPS_REG_A0, 0x80000000 | entity)
                cpu.reg_write(UC_MIPS_REG_SP, 0x801fe000)
                cpu.reg_write(UC_MIPS_REG_RA, 0x801fd000)
                cpu.emu_start(0x800e65b8 if web == 6 else 0x800e6f78, 0x801fd000, count=2000)
                if cpu.reg_read(UC_MIPS_REG_PC) != 0x801fd000:
                    raise ValueError('PlayStation web callback did not return.')
                result = cpu.mem_read(entity, 256)
                vector = struct.unpack_from('<3I', result, 0x58)
                headings = struct.unpack_from('<2H', result, 0x64)
                speed, = struct.unpack_from('<H', result, 0xc2)
                yield (player, web, ordinal, result[2], result[0xd8], *vector, *headings, speed)


def main():
    cli = argparse.ArgumentParser(description=__doc__)
    cli.add_argument('disc', type=Path)
    cli.add_argument('binaries', type=Path, nargs='+', help='Built terra_check_oubu executables')
    args = cli.parse_args()
    _, _, ps = ship_assets(args.disc)
    expected = [row for switched in (False, True) for row in original(ps, switched)]
    with TemporaryDirectory() as work:
        tables = Path(work) / 'webs.bin'
        tables.write_bytes(web_projectiles(ps))
        for binary in args.binaries:
            lines = subprocess.check_output([binary, tables], text=True).splitlines()
            observed = [tuple(int(word, 10 if i < 5 else 16) for i, word in enumerate(line.split()[1:]))
                        for line in lines if line.startswith('web ')]
            if observed != expected:
                raise ValueError(f'{binary}: {next(((a, b) for a,b in zip(expected, observed) if a != b), "missing rows")}')
            print(f'{binary}: {len(observed)} web initializations match the PlayStation, including mid-release web changes.')


if __name__ == '__main__':
    main()
