"""Validate the original and Enhanced desktop replay formats before queueing playback."""
import struct

ARCADE = 0x01
LEGACY_OUBU = 0x02
ENHANCED = 0x40
RESERVED = 0x80

MAX_FIELDS = 6 * 60 * 60 * 60
MAX_BYTES = 15 + 9 * (MAX_FIELDS + 1)


def validate_replay(data):
    if len(data) < 14 or data[:4] != b"TDRP" or data[4] not in (1, 2):
        raise ValueError("Choose a supported Terra Diver replay.")
    enhanced = data[4] == 2
    header_size = 11 if enhanced else 10
    if len(data) < header_size + 4 or (len(data) - header_size - 4) % 9:
        raise ValueError("Invalid replay length.")
    flags, fields = struct.unpack_from("<BI", data, 5)
    if enhanced:
        edition_mask = ARCADE | LEGACY_OUBU | ENHANCED | RESERVED
        valid_options = (flags & edition_mask) == (ARCADE | ENHANCED) and data[10] <= 31
    else:
        valid_options = not (flags & (ENHANCED | RESERVED))
    if not valid_options or not 1 <= fields <= MAX_FIELDS:
        raise ValueError("Invalid replay options or duration.")
    view = memoryview(data)
    checksum = 2166136261
    for byte in view[:-4]:
        checksum = ((checksum ^ byte) * 16777619) & 0xffffffff
    if checksum != int.from_bytes(data[-4:], "little"):
        raise ValueError("This replay is incomplete or damaged.")
    previous_field = -1
    previous_pads = (0, 0, 0)
    for field, player_one, player_two, connected in struct.iter_unpack("<IHHB", view[header_size:-4]):
        if not previous_field < field <= fields or (player_one | player_two) & 7 or connected > 1:
            raise ValueError("Invalid controller data.")
        pads = (player_one, player_two, connected)
        if pads == previous_pads:
            raise ValueError("Replay contains a redundant controller change.")
        previous_field, previous_pads = field, pads
    return flags, fields
