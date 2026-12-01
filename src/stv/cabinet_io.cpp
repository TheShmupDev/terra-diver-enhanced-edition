#include "board.h"
#include "state.h"
#include "host.h"
#include "saturn.h"
#include <array>
#include <optional>

namespace {
std::array<uint8_t, 8> output_latches;
uint8_t port_direction;

// Z is the desktop autofire binding. Pulse the cabinet shot switch for two
// fields on and two off, starting at each player's press. Multiple I/O reads
// in one field see the same pulse, and holding A still gives a steady lock-on.
std::array<std::optional<uint64_t>, 2> autofire_start{};

uint8_t player_switches(unsigned player, uint16_t pad) {
    auto& start = autofire_start[player];
    if (pad & B_Z) {
        const auto field = sat_vblanks();
        if (!start || field < *start)
            start = field;
        if ((field - *start) % 4 < 2)
            pad |= B_A;
    } else {
        start.reset();
    }
    uint8_t pressed = 0;
    if (pad & B_A)
        pressed |= 0x01;
    if (pad & B_B)
        pressed |= 0x02;
    if (pad & B_C)
        pressed |= 0x04;
    if (pad & B_DOWN)
        pressed |= 0x10;
    if (pad & B_UP)
        pressed |= 0x20;
    if (pad & B_RIGHT)
        pressed |= 0x40;
    if (pad & B_LEFT)
        pressed |= 0x80;
    return uint8_t(~pressed);
}

uint8_t operator_panel(const std::array<uint16_t, 2>& held) {
    uint8_t switches = 0xff;
    const bool test = held[0] & B_L;
    const bool service = held[0] & B_R;
    if (test && service)
        switches &= ~0x80;
    else if (test)
        switches &= ~0x04;
    else if (service)
        switches &= ~0x08;
    for (unsigned player = 0; player < held.size(); ++player) {
        if (held[player] & B_START)
            switches &= ~(0x10 << player);
        if (held[player] & B_X)
            switches &= ~(1 << player); // Coin slot.
    }
    return switches;
}

uint8_t read_port(unsigned port, const std::array<uint16_t, 2>& held) {
    if (port == 8)
        return port_direction;
    port &= 7;
    uint8_t pins = 0xff;
    if (port < 2)
        pins = player_switches(port, held[port]);
    else if (port == 2)
        pins = operator_panel(held);
    else if (port == 3)
        pins = 0; // Unconnected output port, pulled low.
    if (!(port_direction & (1 << port)))
        pins &= output_latches[port];
    return pins;
}
} // namespace

void stv_reset_io() {
    autofire_start = {};
    port_direction = 0xff;
    output_latches.fill(0xff);
}

uint32_t stv_io_read(uint32_t address, int size) {
    std::array<uint16_t, 2> held{};
    smpc_local_pads(held.data(), held.size());
    uint32_t result = 0;
    for (int index = 0; index < size; ++index, ++address) {
        // The cabinet connects the I/O chip to the odd byte lane.
        const uint8_t value = (address & 1) ? read_port((address >> 1) & 63, held) : 0xff;
        result = (result << 8) | value;
    }
    return result;
}

void stv_io_write(uint32_t address, uint32_t value, int size) {
    for (int i = 0; i < size; ++i, ++address) {
        if (!(address & 1))
            continue;
        unsigned port = (address >> 1) & 63;
        uint8_t byte = uint8_t(value >> (8 * (size - 1 - i)));
        if (port < 8)
            output_latches[port] = byte;
        if (port == 8)
            port_direction = byte;
    }
}

void stv_io_state(State& state) {
    state(output_latches), state(port_direction);
    for (auto& start : autofire_start) {
        auto field = start.value_or(UINT64_MAX);
        state(field);
        if (state.loading) start = field == UINT64_MAX ? std::nullopt : std::optional(field);
    }
}
