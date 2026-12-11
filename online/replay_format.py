"""Validate desktop replay formats and their recorded rule profiles before queueing playback."""
import struct

ARCADE = 0x01
LEGACY_OUBU = 0x02
ENHANCED = 0x40
ASSISTED_INPUT = 0x80
START = 0x0800
CONFIRM = 0x0400
ARCADE_OPERATOR = 0x0088
# Directions, fire, bomb, web and each edition's autofire button.
PLAY_CONTROLS = 0xF700


def controls_mask(arcade):
    return PLAY_CONTROLS | (0x0010 if arcade else 0x0008)


def changes(data):
    header_size = 10 if data[4] == 1 else 12 if data[4] >= 5 else 11
    return struct.iter_unpack("<IHHB", memoryview(data)[header_size:-4])


MAX_FIELDS = 6 * 60 * 60 * 60
MAX_BYTES = 16 + 9 * (MAX_FIELDS + 1)


def validate_replay(data):
    if len(data) < 14 or data[:4] != b"TDRP" or data[4] not in (1, 2, 3, 4, 5, 6, 7):
        raise ValueError("Choose a supported Terra Diver replay.")
    version = data[4]
    header_size = 10 if version == 1 else 12 if version >= 5 else 11
    if len(data) < header_size + 4 or (len(data) - header_size - 4) % 9:
        raise ValueError("Invalid replay length.")
    flags, fields = struct.unpack_from("<BI", data, 5)
    if flags & ASSISTED_INPUT:
        raise ValueError("Automated recordings are for local playback only.")
    if version == 2:
        edition_mask = ARCADE | LEGACY_OUBU | ENHANCED
        valid_options = (flags & edition_mask) == (ARCADE | ENHANCED) and data[10] <= 31
    elif version == 3:
        valid_options = (flags & (ARCADE | ENHANCED)) == ARCADE and data[10] in (8, 16, 24)
    elif version == 4:
        valid_options = not (flags & (ARCADE | ENHANCED)) and data[10] == 7
    elif version in (6, 7):
        valid_options = not (flags & (ARCADE | ENHANCED)) and data[10] in (0, 7) and 1 <= data[11] <= 8
    elif version == 5:
        arcade = bool(flags & ARCADE)
        enhanced = bool(flags & ENHANCED)
        valid_options = 1 <= data[11] <= 8 and (
            arcade and not (flags & LEGACY_OUBU) and data[10] <= 31 if enhanced else
            data[10] in ((0, 8, 16, 24) if arcade else (0, 7)))
    else:
        valid_options = not (flags & ENHANCED)
    if not valid_options or not 1 <= fields <= MAX_FIELDS:
        raise ValueError("Invalid replay options or duration.")
    if (len(data) - header_size - 4) // 9 > fields + 1:
        raise ValueError("Too many controller changes for this recording.")
    view = memoryview(data)
    checksum = 2166136261
    for byte in view[:-4]:
        checksum = ((checksum ^ byte) * 16777619) & 0xffffffff
    if checksum != int.from_bytes(data[-4:], "little"):
        raise ValueError("This replay is incomplete or damaged.")
    previous_field = -1
    previous_pads = (0, 0, 0)
    started = played = False
    arcade = bool(flags & ARCADE)
    start_mask = START if arcade else START | CONFIRM
    play_mask = controls_mask(arcade)
    for field, player_one, player_two, connected in changes(data):
        if not previous_field < field <= fields or (player_one | player_two) & 7 or connected > 1:
            raise ValueError("Invalid controller data.")
        pads = (player_one, player_two, connected)
        if pads == previous_pads:
            raise ValueError("Replay contains a redundant controller change.")
        if arcade and player_one & ARCADE_OPERATOR:
            raise ValueError("Cabinet service and test sessions cannot be uploaded.")
        active = player_one | (player_two if connected else 0)
        started |= bool(active & start_mask)
        played |= bool(active & play_mask)
        previous_field, previous_pads = field, pads
    if not (started and played):
        raise ValueError("Record a game with player input before uploading.")
    return flags, fields
