#include "sh2_issue.h"

#include <algorithm>
#include <bit>

#include "division.h"

#ifdef TERRA_SATURN_COMBAT
#include "saturn_combat.h"
void saturn_check_combat_interrupt(SH2Context& cpu);
bool saturn_chained_dma();
#else
void stv_check_interrupt(SH2Context& cpu);
#endif

namespace sh2_issue {

enum class Op : uint8_t {
    issue, jump, conditional, conditional_delay, long_multiply, word_multiply, control_memory
};

// Translate the generated read mask once. SH-2 instructions in this table
// have at most two register dependencies, including read/modify/write forms.
struct RegisterInputs {
    uint8_t first, second;
    constexpr RegisterInputs(unsigned mask)
        : first(mask ? std::countr_zero(mask) : 16),
          second((mask & (mask - 1)) ? std::bit_width(mask) - 1 : 16) {
        if (second < 16 && (mask & (mask - 1)) != (1u << second)) throw "unexpected SH-2 register dependency count";
    }
};

struct Instruction {
    Op op;
    RegisterInputs inputs;
    uint8_t base, index, destination;
    int16_t displacement;
    uint8_t width;
    bool write, literal;
};

static constexpr Instruction instructions[] = {
#include "sh2-issue-table.inc"
};
static_assert(sizeof(instructions) / sizeof(*instructions) == 65536);

// Times are master SH-2 clocks. Fetch, write completion, the multiplier and
// register writeback overlap. Each access waits only on the resource it uses.
static uint64_t peripheral_write_finish;
#ifdef TERRA_SATURN_COMBAT
static bool legacy_timing() { return terra_timing::legacy_saturn_replay(); }
uint64_t& pending_peripheral_write() { return peripheral_write_finish; }
#else
static constexpr bool legacy_timing() { return false; }
#endif

struct Pipeline : TimingState {
    bool cache_miss(uint32_t address, bool write) {
        auto& ways = tags[(address >> 4) & 63];
        const uint32_t tag = (address >> 10) + 1;
        // The most recently used way stays in place on a hit. A hit in a
        // later way shifts only the newer tags. Write misses never allocate.
        if (ways[0] == tag) return false;
        bool miss = false;
        if (ways[1] != tag) {
            if (ways[2] != tag) {
                miss = ways[3] != tag;
                if (miss && write) return true;
                ways[3] = ways[2];
            }
            ways[2] = ways[1];
        }
        ways[1] = ways[0];
        ways[0] = tag;
        return miss;
    }

    void transfer(uint32_t address, unsigned size, bool write, bool fill) {
        const uint32_t physical = address & 0x07ffffff;
        bus = std::max(bus, clock);
        if (bus == last_bus && (write ? last_read : ((last_address ^ physical) & 0x06000000) != 0))
            ++bus;
        const unsigned halves = fill ? 8 : size == 4 ? 2 : 1;
        if (physical >= 0x06000000) {
            bus = std::max(bus, sdram) + (write ? 2 : 7);
            if (write) sdram = bus + 2;
        } else if (physical < 0x00100000) {
            bus += 8 * halves;
        } else if (physical < 0x00200000) {
            bus += 8;
        } else if (physical < 0x00400000) {
            bus += 7 * halves;
        } else if (physical >= 0x02000000 && physical < 0x05000000) {
            // A cartridge read fetches both halves, even for a byte read.
            bus += write ? 8 * halves : 16 * (fill ? 4 : 1);
#ifdef TERRA_SATURN_COMBAT
        } else if ((physical & 0x07f00000u) == 0x05800000u && terra_timing::disc_timing()) {
            // GFS also streams sectors while the stage is running. The SCU
            // fetches both 16-bit halves of a CD read, including FIFO reads.
            // The following work RAM store waits on this same bus.
            bus += write ? 8 * halves : 16 * (fill ? 4 : 1);
#endif
        } else if (physical >= 0x05a00000 && physical < 0x05fc0000) {
            unsigned read_clocks = physical < 0x05c00000 ? 24 : physical < 0x05e00000 ? 14 : 20;
            if (legacy_timing()) {
                bus += write ? (size == 4 ? 4 : 2) : (fill ? 8 : 2) * read_clocks;
            } else {
                bus = std::max(bus, peripheral_write_finish);
                if (write) {
                    // The bridge acknowledges a posted write after two CPU clocks.
                    // The target holds the 16-bit bus until both halves have cleared.
                    const bool sound = physical < 0x05c00000;
                    const bool sprite = !sound && physical < 0x05d80000;
                    const unsigned first = sound ? 17 : sprite ? 9 : 3;
                    const unsigned second = sound ? 13 : sprite && (physical & 0x100000) ? 0 : 1;
                    bus += 2;
                    peripheral_write_finish = bus + first + (size == 4 ? second : 0);
                } else
                    bus += (fill ? 8 : 2) * read_clocks;
            }
        } else if ((physical & 0xffff0000) == 0x05fe0000) {
            bus += write ? 4 : 8;
        } else {
            bus += 4;
        }
        last_bus = bus;
        last_address = physical;
        last_read = !write;
    }

    void fetch(uint32_t pc, bool refill = false) {
        if (refill || !(pc & 2)) {
            clock = std::max(clock, memory);
            // The Rev A disc recordings use SH-2 data-cache timing. The
            // JUET reference also incurs instruction fetch cache misses.
#ifndef TERRA_SATURN_COMBAT
            if (cache_miss(pc & ~3u, false)) {
                transfer(pc, 4, false, true);
                clock = bus;
            }
#endif
        }
        ++clock;
    }

    void access(uint32_t address, unsigned width, bool write, unsigned destination) {
        memory = std::max(memory, clock + 1);
        const unsigned region = address >> 29;
        if (region <= 1) {
            if (write) {
                memory = std::max(memory, write_end + 1);
                if (!region) cache_miss(address, true);
            }
            if (write || region || cache_miss(address, false)) {
                transfer(address, width, write, !region && !write);
                if (write) write_end = bus;
                else memory = std::max(memory, bus + 1);
            }
        } else if (region == 7) {
            if ((address & 0xffffffc0u) == 0xffffff00u) {
                const unsigned offset = address & 0x1f;
                if (legacy_timing()) {
                    memory = std::max(memory, divide);
                    if (write && (offset == 4 || offset == 0x14)) divide = memory + 40;
                } else {
                    // Reads wait for the current division. A register write can start a
                    // new operation while the preceding result is still pending.
                    if (!write) memory = std::max(memory + 1, divide);
                    if (write && (offset == 4 || offset == 0x14))
                        divide = terra_divide_ready(clock, memory, offset == 0x14, false);
                }
            } else {
                ++memory;
            }
        }
        if (!write && destination < 16) writeback[destination] = memory + 1;
    }
};

static Pipeline master;
static bool in_group, inhibit_after_group;
static uint32_t exception_pc;

bool retiring() { return in_group; }
uint32_t exception_address() { return exception_pc; }

#ifdef TERRA_SATURN_COMBAT
// Effective Japanese BIOS dispatch costs, in master SH-2 clocks. These
// account for work omitted by HLE, separate from exception entry and the
// translated callback. During the ending, the VBlank, INTBACK and DMA
// handlers can all run before the same row of the picture is latched.
static unsigned saturn_dispatch_clocks(uint32_t vector) {
    if (!terra_timing::disc_timing()) return 78 + 30;  // v6 BIOS entry and return
    const auto scene = ld16(0x0608ffb8u);
    if (terra_timing::ending_page(scene) || terra_timing::rankings_page(scene)) {
        switch (vector) {
            case 0x40: return 72;   // VBlank-IN
            case 0x41: return terra_timing::ending_page(scene) ? 224 : 175;  // VBlank-OUT
            case 0x47: return 72;   // SMPC
            // An already pending DMA completion shares the first interrupt's
            // dispatch and mask setup. Only the follow-on vector remains.
            case 0x4b: return saturn_chained_dma() ? 16 : 105;
        }
    }
    return 175;
}
#endif

Interrupt::Interrupt(const SH2Context& cpu, uint32_t vector, uint32_t handler)
    : saved_return_pc(master.return_pc) {
    if (cpu.cpu || !terra_timing::combat_active) return;
#ifdef TERRA_SATURN_COMBAT
    if (legacy_timing() || !terra_timing::saturn_combat_issue(cpu)) return;
#endif
    // Exception entry pushes SR and PC, reads the vector, then fills the
    // pipeline from the handler. Charge the elapsed clocks on its first step.
    master.return_pc = master.next_pc;
    master.clock = std::max(master.clock + 2, master.memory);
    master.access(cpu.r[15] - 4, 4, true, 16);
    ++master.clock;
    master.access(cpu.r[15] - 8, 4, true, 16);
    master.clock += 2;
    master.access(cpu.vbr + vector * 4, 4, false, 16);
    ++master.clock;
    master.fetch(handler, true);
    master.fetch(handler + 2);
#ifdef TERRA_SATURN_COMBAT
    if (vector >= 0x40 && vector < 0x60) master.clock += saturn_dispatch_clocks(vector);
#endif
}

Interrupt::~Interrupt() { master.return_pc = saved_return_pc; }
uint32_t interrupt_return_pc() { return master.return_pc; }

void step(SH2Context& cpu, uint16_t opcode, uint32_t pc, uint32_t target) {
    // The fetch PC is two instructions ahead in a straight-line block.
    // For a delay slot the generator passes the fetch address at the branch target.
    if (!in_group) {
        const bool inhibited = master.inhibit_interrupt;
        master.inhibit_interrupt = false;
        master.next_pc = pc - 4;
        const uint32_t previous_pc = exception_pc;
        exception_pc = master.next_pc;
#ifdef TERRA_SATURN_COMBAT
        if (!inhibited) saturn_check_combat_interrupt(cpu);
#else
        if (!inhibited) stv_check_interrupt(cpu);
#endif
        exception_pc = previous_pc;
        in_group = true;
    }
    // A change to SR defers interrupt recognition until the following instruction retires.
    inhibit_after_group |= (opcode & 0xf0ff) == 0x400e || (opcode & 0xf0ff) == 0x4007 || opcode == 0x002b;
    master.next_pc = pc - 2;
    if (opcode == 0x002b) {  // RTE reloads PC and SR from the exception stack.
        master.fetch(pc);
        master.access(cpu.r[15], 4, false, 16);
        master.access(cpu.r[15] + 4, 4, false, 16);
        ++master.clock;
        master.fetch(target, true);
        return;
    }
#ifdef TERRA_SATURN_COMBAT
    if ((opcode & 0xb00f) == 0x000f) {  // MAC.L / MAC.W read both post-increment operands.
        const unsigned width = opcode & 0x4000 ? 2 : 4;
        const unsigned m = (opcode >> 4) & 15, n = (opcode >> 8) & 15;
        master.fetch(pc);
        master.access(cpu.r[m], width, false, 16);
        master.access(cpu.r[n] + (m == n ? width : 0), width, false, 16);
        ++master.clock;
        return;
    }
#endif
    const Instruction& ins = instructions[opcode];
    const auto reg = [&](unsigned index) { return index < 16 ? cpu.r[index] : index == 17 ? cpu.gbr : 0u; };
    const auto operand = [&] {
        const uint32_t base = ins.literal ? (ins.width == 4 ? pc & ~3u : pc) : reg(ins.base) + reg(ins.index);
        master.access(base + ins.displacement, ins.width, ins.write, ins.destination);
    };

    if (ins.op == Op::jump) {
        ++master.clock;
        master.fetch(target, true);
        return;
    }
    if (ins.op == Op::long_multiply) {
        ++master.clock;
        master.memory = std::max({master.memory, master.multiply, master.clock + 1});
        master.multiply = master.memory + 4;
    }
    if (ins.op == Op::control_memory) {
        if ((opcode & 0xf0ff) == 0x4007) ++master.clock;
        operand();
        if ((opcode & 0xf00f) == 0x4003 || (opcode & 0xf00f) == 0x4007) ++master.clock;
    }
    master.fetch(pc);
    if (ins.op == Op::conditional || ins.op == Op::conditional_delay) {
        if (bool(cpu.t) == !(opcode & 0x0200)) {
            master.next_pc = target;
            master.fetch(target, true);
            if (ins.op == Op::conditional) master.fetch(target + 2);
        }
        return;
    }
    if (ins.op == Op::word_multiply) {
        master.memory = std::max({master.memory, master.multiply, master.clock + 1});
        master.multiply = master.memory + 2;
    }
    if (ins.inputs.first < 16) {
        master.clock = std::max(master.clock, master.writeback[ins.inputs.first]);
        if (ins.inputs.second < 16)
            master.clock = std::max(master.clock, master.writeback[ins.inputs.second]);
    }
    if (ins.width && ins.op != Op::control_memory) operand();
}

// The scheduler advances a slice by its declared number of 400 ns slots.
static void advance_clocked_master(SH2Context& cpu, unsigned units) {
    const unsigned total = terra_timing::pending_issue_units + units;
    terra_timing::pending_issue_units = total % terra_timing::units_per_slot;
    unsigned slots = total / terra_timing::units_per_slot;
    while (slots) {
        const unsigned available = unsigned(std::max(cpu.budget, 0));
        if (slots < available) {
            cpu.budget -= int(slots);
            return;
        }
        slots -= available;
        cpu.budget = -1;
        sh2_poll(cpu);
    }
}

void commit(SH2Context& cpu) {
    // Both games use 352-dot NTSC video during combat. At 315/11 MHz one SH-2
    // clock is 55/42 of the scheduler’s 15 issue units per 400 ns.
    const uint64_t units = (master.clock - master.committed) * 55 + master.fraction;
    master.committed = master.clock;
    master.fraction = unsigned(units % 42);
    if (legacy_timing()) terra_timing::advance(cpu, unsigned(units / 42));
    else advance_clocked_master(cpu, unsigned(units / 42));
    in_group = false;
    master.inhibit_interrupt = inhibit_after_group;
    inhibit_after_group = false;
}

void reset() {
    peripheral_write_finish = 0;
    master = {};
    in_group = inhibit_after_group = false;
    exception_pc = 0;
}

TimingState& timing_state() { return master; }

} // namespace sh2_issue
