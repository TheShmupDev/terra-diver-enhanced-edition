"""Identified resident routines in the Japanese Rev A program. Overlays have separate namespaces."""

# Keep the instruction address in the C++ name so it can be found in a disc trace.
ROUTINES = {
    0x06004704: "decode_sprite_graphics",
    0x06004D54: "decode_tile_graphics",
    0x06005520: "read_peripheral_buttons",
    0x0600562A: "sample_controller_edges",
    0x06007E30: "allocate_object_slot",
    0x06013FC8: "dispatch_game_state",
    0x0601BA40: "update_player_input",
    0x0601EA7E: "reset_web_locks",
    0x0601F3CE: "allocate_web_lock",
    0x0601F442: "count_web_locks",
    0x060214E0: "find_enemy_web_lock",
    0x06056D2C: "copy_bytes",
}


def function_name(address):
    name = ROUTINES.get(address, "f")
    return f"{name}_{address:08X}"
