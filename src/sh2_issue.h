#pragma once

#include "combat_timing.h"

struct State;

namespace sh2_issue {

// A delayed branch and its slot retire together before the next device poll.
void step(SH2Context& cpu, uint16_t opcode, uint32_t fetch_pc, uint32_t target);
void commit(SH2Context& cpu);
void reset();
uint64_t& pending_peripheral_write();
void begin_slave_sort();
void finish_slave_sort();
void save_shared_bus(State& state);
// Arcade peripheral time in nanoseconds. An SCU register write completes on the bus.
uint64_t peripheral_time(bool bus_write = false);
bool slave_ready();
bool retiring();
uint32_t exception_address();

class Interrupt {
    uint32_t saved_return_pc;

  public:
    Interrupt(const SH2Context& cpu, uint32_t vector, uint32_t handler);
    ~Interrupt();
};
uint32_t interrupt_return_pc();

struct TimingState {
    uint64_t clock{}, memory{}, write_end{}, bus{}, writeback[16]{}, sdram{}, multiply{}, divide{};
    uint64_t last_bus = UINT64_MAX;
    uint32_t last_address{};
    bool last_read{};
    uint32_t tags[64][4]{};
    uint64_t committed{};
    unsigned fraction{};
    uint32_t next_pc{}, return_pc{};
    bool inhibit_interrupt{};

    // The arcade format stores a bus remainder before the interrupt flag.
    // Both save formats use this same ordering for the pipeline itself.
    template<class State> void serialize_pipeline(State& state) {
        state(clock), state(memory), state(write_end), state(bus), state(writeback);
        state(sdram), state(multiply), state(divide), state(last_bus), state(last_address), state(last_read);
        state(tags), state(committed), state(fraction), state(next_pc), state(return_pc);
    }
};

TimingState& timing_state();

} // namespace sh2_issue
