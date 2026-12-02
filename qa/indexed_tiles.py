"""Check VDP2 indexed tile scanlines against a generated pixel reference, without game media."""
import argparse
from pathlib import Path
import struct
import subprocess


def compare(binary, case):
    mode = case % 4
    width = (320, 352, 640, 704)[mode]
    height = 448 if case & 4 else 224
    bits = 8 if case & 1 else 4
    cell = 16 if case & 2 else 8
    opaque = bool(case & 8)
    # Cover all eight alignments and cross from plane A to B mid-screen.
    scroll_x, scroll_y = 504 + (case % 8), 509
    sprites = bytes(512 * 256 * 2)
    vram = bytearray(0x80000)
    cram = bytearray(0x1000)
    regs = bytearray(0x200)

    def word(buf, addr, value):
        struct.pack_into('>H', buf, addr, value)

    word(regs, 0x00, 0x8000 | mode | (0xc0 if height == 448 else 0))
    word(regs, 0x0e, 0x1000)  # 2048 palette entries
    word(regs, 0x20, 0x0101 if opaque else 1)
    word(regs, 0x28, (16 if bits == 8 else 0) | (1 if cell == 16 else 0))
    word(regs, 0x70, scroll_x)
    word(regs, 0x72, 0xb000)
    word(regs, 0x74, scroll_y)
    word(regs, 0x78, 1)
    word(regs, 0x7c, 1)
    word(regs, 0xf8, 1)
    word(regs, 0xe4, 7)
    word(regs, 0xac, 3)
    word(regs, 0xae, 0x8000)
    word(vram, 0x70000, 0x7c1f)
    backdrop = bytes((248, 0, 248))
    colours = []
    for i in range(2048):
        r, g, b = (i ^ (i >> 5)) & 31, (i >> 3) & 31, (i >> 6) & 31
        word(cram, 2 * i, r | g << 5 | b << 10)
        colours.append(bytes((r << 3, g << 3, b << 3)))

    def ink(x, y):
        return (3 * x + 17 * y) % (1 << bits)

    # One pattern contains four different 8x8 subtiles in 16x16 cell mode.
    for y in range(cell):
        for x in range(cell):
            tile = (y // 8) * (cell // 8) + x // 8
            dot = 64 * tile + 8 * (y % 8) + x % 8
            if bits == 8:
                vram[0x20000 + dot] = ink(x, y)
            else:
                vram[0x20000 + dot // 2] |= ink(x, y) << (0 if dot % 2 else 4)
    palette = 0x71
    for row in range(512 // cell):
        for col in range(512 // cell):
            address = 4 * (row * (512 // cell) + col)
            word(vram, address, palette | ((col % 2) << 14) | ((row % 2) << 15))
            word(vram, address + 2, 0x20000 // 32)

    result = subprocess.run([binary], input=b''.join((sprites, vram, cram, regs)),
                            stdout=subprocess.PIPE, check=True)
    expected = bytearray(f'P6\n{width} {height}\n255\n'.encode())
    palette_start = 7 * 256 + (palette if bits == 4 else palette & 0x70) * 16
    for y in range(scroll_y, scroll_y + height):
        py = cell - 1 - y % cell if y // cell % 2 else y % cell
        for x in range(scroll_x, scroll_x + width):
            px = cell - 1 - x % cell if x // cell % 2 else x % cell
            index = ink(px, py)
            expected.extend(colours[(palette_start + index) % 2048] if opaque or index else backdrop)
    if result.stdout != expected:
        raise RuntimeError(f'Pixel mismatch in case {case} ({width}x{height}, {bits} bpp, {cell}x{cell})')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('binary', type=Path, help='terra_compare_layers executable')
    args = parser.parse_args()
    for case in range(16):
        compare(args.binary.resolve(), case)
    print('All 16 indexed tile pictures matched the generated pixel reference.')
