"""Read the seven stage images described by the JUET resident program."""
import struct


def stage_images(program):
    # The odd-lane program ROM occupies two cartridge addresses per byte.
    rom_base = 0x22000000
    source, resident_base, count, entry = struct.unpack_from(">4I", program, 0xf10)
    if (source, resident_base, count, entry) != (0x22002000, 0x06004000, 0x38000, 0x06004000):
        raise ValueError("Unexpected ST-V cartridge bootstrap.")
    table = (source - rom_base) // 2 + 0x0605f93c - resident_base
    for index in range(7):
        address, _, length, destination = struct.unpack_from(">4I", program, table + 16 * index)
        start = (address - rom_base) // 2
        if destination != 0x060e0000 or start < 0 or not 0 < length <= 0x20000 or start + length > len(program):
            raise ValueError("Unexpected ST-V stage descriptor.")
        yield destination, program[start:start + length]
