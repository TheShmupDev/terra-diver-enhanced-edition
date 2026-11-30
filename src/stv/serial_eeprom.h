#pragma once

#include <array>
#include <cstdint>

// The cabinet's Microwire 93C45 holds 64 big-endian words. Commands and
// data arrive most-significant bit first on the rising clock edge.
class SerialEeprom {
  public:
    std::array<uint8_t, 128> bytes{};
    bool output() const { return data_out; }

    // A successful write restarts the board's deferred save timer.
    bool drive(uint8_t pins) {
        const bool chip_selected = pins & 0x04;
        const bool clock = pins & 0x08;
        const bool data_in = pins & 0x10;
        const bool rising_edge = clock && !last_clock;
        last_clock = clock;

        if (!chip_selected) {
            bit_count = 0;
            shift_register = 0;
            mode = Mode::Command;
            data_out = true;
        } else if (rising_edge) {
            return clock_bit(data_in);
        }
        return false;
    }

  private:
    enum class Mode { Command, Read, Write, Complete };
    Mode mode = Mode::Command;
    uint32_t shift_register = 0;
    unsigned bit_count = 0, word_address = 0;
    bool last_clock = false, writes_enabled = false, write_all = false, data_out = true;

    bool store_word(uint16_t value) {
        if (!writes_enabled)
            return false;
        const unsigned first = write_all ? 0 : word_address;
        const unsigned end = write_all ? 64 : word_address + 1;
        for (unsigned word = first; word < end; ++word) {
            bytes[2 * word] = uint8_t(value >> 8);
            bytes[2 * word + 1] = uint8_t(value);
        }
        return true;
    }

    bool decode_command() {
        word_address = shift_register & 63;
        const unsigned opcode = (shift_register >> 6) & 3;
        shift_register = bit_count = 0;
        mode = Mode::Complete;
        write_all = false;
        switch (opcode) {
        case 1:
            mode = Mode::Write;
            return false;
        case 2:
            mode = Mode::Read;
            data_out = false;
            return false;
        case 3:
            return store_word(0xffff); // Erase a single word.
        }
        // Opcode zero uses the top two address bits for its subcommand.
        switch (word_address >> 4) {
        case 0:
            writes_enabled = false;
            break;
        case 1:
            write_all = true;
            mode = Mode::Write;
            break;
        case 2:
            write_all = true;
            return store_word(0xffff);
        case 3:
            writes_enabled = true;
            break;
        }
        return false;
    }

    bool clock_bit(bool data_in) {
        switch (mode) {
        case Mode::Read:
            data_out = (bytes[2 * word_address + bit_count / 8] >> (7 - bit_count % 8)) & 1;
            if (++bit_count == 16) {
                bit_count = 0;
                word_address = (word_address + 1) & 63;
            }
            break;
        case Mode::Write:
            shift_register = (shift_register << 1) | data_in;
            if (++bit_count == 16) {
                mode = Mode::Complete;
                return store_word(uint16_t(shift_register));
            }
            break;
        case Mode::Command:
            if (bit_count == 0 && !data_in)
                break; // Wait for the start bit.
            shift_register = (shift_register << 1) | data_in;
            if (++bit_count == 9)
                return decode_command();
            break;
        case Mode::Complete:
            break;
        }
        return false;
    }
};
