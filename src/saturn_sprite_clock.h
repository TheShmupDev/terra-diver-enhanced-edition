#pragma once

#include <algorithm>
#include <bit>
#include <cstdint>
#include <iterator>

namespace terra_timing {

// The Saturn sprite decoder executes from high work RAM and reads compressed
// data from low work RAM. Data fills, write completion and register writeback
// overlap instruction fetch. The Rev A reference uses data-cache timing.
struct SpriteDecodeClock {
    unsigned issue{}, memory{}, write_end{}, bus{}, sdram{}, last_bus{}, last_address{};
    bool last_read{};
    unsigned writeback[16]{}, tags[64][4]{};

    void fetch(uint32_t pc, bool refill = false) {
        if (refill || !(pc & 2)) issue = std::max(issue, memory);
        ++issue;
    }

    void wait_registers(unsigned mask) {
        while (mask) {
            issue = std::max(issue, writeback[std::countr_zero(mask)]);
            mask &= mask - 1;
        }
    }

    bool cache_miss(uint32_t address, bool write) {
        auto& ways = tags[(address >> 4) & 63];
        const uint32_t tag = (address >> 10) + 1;
        auto hit = std::find(std::begin(ways), std::end(ways), tag);
        const bool miss = hit == std::end(ways);
        if (miss && write) return true;
        if (miss) --hit;
        std::move_backward(std::begin(ways), hit, hit + 1);
        ways[0] = tag;
        return miss;
    }

    void access(uint32_t address, unsigned width, bool write, unsigned dest = 16) {
        memory = std::max(memory, issue + 1);
        const unsigned region = address >> 29;
        if (write && region <= 1) memory = std::max(memory, write_end + 1);
        if (region <= 1 && (region == 1 || cache_miss(address, write) || write)) {
            const uint32_t physical = address & 0x07ffffff;
            const bool fill = region == 0 && !write;
            bus = std::max(bus, issue);
            if (bus == last_bus && (write ? last_read : ((physical ^ last_address) & 0x06000000) != 0)) ++bus;
            if (physical >= 0x06000000) {
                bus = std::max(bus, sdram) + (write ? 2 : 7);
                if (write) sdram = bus + 2;
            } else if (physical >= 0x00200000 && physical < 0x00400000) {
                bus += 7 * (fill ? 8 : width == 4 ? 2 : 1);
            } else {
                bus += 8 * (width == 4 ? 2 : 1);
            }
            last_bus = bus;
            last_address = physical;
            last_read = !write;
            if (write) write_end = bus;
            else memory = std::max(memory, bus + 1);
        }
        if (dest < 16) writeback[dest] = memory + 1;
    }
};

} // namespace terra_timing
