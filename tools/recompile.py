"""Game-specific control-flow information for the pinned Saturn static recompiler."""
from pathlib import Path
from unittest.mock import patch

from saturnrecomp import build
from saturnrecomp.recomp import discover, emit
from saturnrecomp.recomp.__main__ import generate
from .ship_codegen import ShipBody
from .saturn_symbols import function_name


class TerraProgram(discover.Program):
    def _switch(self, address):
        # The Rev A graphics decoder branches into unrolled byte-copy loops.
        # Its register contains 6 * (127 - length). Each copy spans three SH-2
        # instructions. A zero-length copy lands on the instruction after the loop.
        if self.img.base == 0x06004000 and address in (0x06004726, 0x06004A3C, 0x06004DBC, 0x06005108):
            first = address + 4
            return list(range(first, first + 6 * 128, 6)), 0, 0
        return super()._switch(address)


CONTROL_TRANSFERS = {
    "bra", "bsr", "rts", "jmp", "jsr", "braf", "bsrf", "rte", "bf", "bt", "bf/s", "bt/s",
}


def issue_cost(instruction):
    """Work per instruction for the master SH-2 scheduling estimate."""
    op = instruction.op
    if op in CONTROL_TRANSFERS:
        return 2
    if op.startswith(("dmul", "mulu", "muls", "mul.", "mac.")):
        return 3
    if "@" in instruction.text and (op.startswith("mov.") or op in ("sts.l", "lds.l", "stc.l", "ldc.l")):
        return 3
    return 2 if op in ("ldc", "stc", "tas.b") else 1


class TerraBody(ShipBody):
    ship_platform = "saturn"

    def _stmt(self, ins):
        if self.img.base == 0x06004000 and ins.pc == 0x06005624:
            # The Rev A peripheral reader has already identified the device.
            # r0 points to its eight-byte record and r14 is the port offset.
            assert ins.text == "mov.w @(2,r0),r0"
            return ("{ extern uint16_t read_pad_packet(uint32_t, unsigned); "
                    "c.r[0] = (uint32_t)(int16_t)read_pad_packet(c.r[0], c.r[14] >> 3); }")
        return super()._stmt(ins)

    def emit(self):
        lines = self._graphics_body()
        # A label, a delay-slot branch, or a translated tail can end a block.
        # Keep each instruction's original map index for the trace debugger.
        block_start = previous_line = None
        block_units = 0
        for address, index, kind in self.locations:
            if kind != "insn":
                continue
            if previous_line is None or index != previous_line + 1:
                if block_units:
                    lines[block_start] = f"    terra_timing::advance(c, {block_units}); " + lines[block_start].lstrip()
                block_start, block_units = index, 0
            instruction = self.ops[address]
            block_units += issue_cost(instruction)
            if instruction.delay:
                block_units += issue_cost(self.img.insn(address + 2))
            lines[index] = lines[index].replace("SH2_POLL(c);", "terra_timing::branch_poll(c);")
            previous_line = index
            if instruction.op in CONTROL_TRANSFERS or index - block_start >= 11:
                lines[block_start] = f"    terra_timing::advance(c, {block_units}); " + lines[block_start].lstrip()
                previous_line, block_units = None, 0
        if block_units:
            lines[block_start] = f"    terra_timing::advance(c, {block_units}); " + lines[block_start].lstrip()
        if self.img.base == 0x06004000 and self.f.entry == 0x06056D2C:
            # The byte-copy routine streams into the same VDP1 texture RAM
            # that the drawing processor is reading. Account for bus access
            # before the store in both the forward and backward copy loops.
            for address, index, kind in self.locations:
                if kind == "insn" and address in (0x06056D44, 0x06056D66):
                    assert "st8(" in lines[index]
                    lines[index] = "    terra_timing::advance(c, texture_wait); " + lines[index].lstrip()
            lines.insert(1, "    const unsigned texture_wait = (c.r[4] & 0x1FF80000u) == 0x05C00000u ? 13 : 0;")
            self.locations = [(a, i + 1, k) for a, i, k in self.locations]
        if self.img.base == 0x06004000 and self.f.entry == 0x06013FC8:
            # The dispatcher uses state 2 for combat. Other states handle disc
            # loads, game over and initials and have their own transfer timing.
            index = next(i for a, i, kind in self.locations if a == 0x06014070 and kind == "insn")
            lines[index] = "    combat.select(c, c.r[0] == 2); " + lines[index].lstrip()
            lines.insert(1, "    terra_timing::CombatLoop combat;")
            self.locations = [(a, i + 1, k) for a, i, k in self.locations]
        return lines

    def _graphics_body(self):
        lines = super().emit()
        if self.img.base != 0x06004000 or self.f.entry not in (0x06004704, 0x06004D54):
            return lines

        decoder = "sprite_transfer" if self.f.entry == 0x06004704 else "tile_transfer"
        setup = [f"    auto transfer = terra_timing::{decoder}(c);"]
        # The ordinary back-edge poll bills a 127-byte unrolled copy like a
        # single branch. Count executed instructions, delay slots and RAM
        # transfers in quarter clocks. One runtime poll represents about eleven SH-2 clocks.
        branches = {'bra', 'braf', 'bsr', 'jmp', 'jsr', 'rts', 'bt/s', 'bf/s', 'bt', 'bf'}

        def instruction_clocks(instruction):
            if instruction.op in branches:
                return '8'
            if instruction.op.startswith('mov.') and '@' in instruction.text:
                # R5 advances through the compressed input in low work RAM.
                if instruction.text.startswith('mov.b @r5+,'):
                    return 'transfer.input_clocks'
                return 'transfer.memory_clocks'
            return '4'

        for address, index, kind in self.locations:
            if kind != 'insn':
                continue
            instruction = self.ops[address]
            executed = [instruction]
            if instruction.delay:
                executed.append(self.img.insn(address + 2))
            clocks = ' + '.join(instruction_clocks(op) for op in executed)
            code = lines[index].lstrip().replace('SH2_POLL(c);', 'if (!transfer.timed) { SH2_POLL(c); }')
            lines[index] = f'    transfer.advance(c, {clocks}); {code}'
        lines[1:1] = setup
        self.locations = [(a, i + len(setup), kind) for a, i, kind in self.locations]
        return lines


# The vendor emitter checks this budget after each complete routine, so a large
# routine stays in one file and the debugger retains its original entry point.
INSTRUCTIONS_PER_FILE = 512


def generate_native(game, destination):
    # Module discovery is selected at construction in this toolkit revision.
    with (patch.object(discover, "Program", TerraProgram),
          patch.object(emit, "Body", TerraBody),
          patch.object(emit, "fname", function_name)):
        generate(build.specs(game), str(destination), per_file=INSTRUCTIONS_PER_FILE, title=game.name,
                 hooks={"SOQ": (0x06007834, 0x060091AC, 0x0603A15C)},
                 callable_entries={module.name for module in game.modules if module.callable_entry})
        for header in Path(destination).glob("p_*_funcs.h"):
            contents = header.read_text()
            header.write_text(contents.replace('#include "saturn/sh2.h"',
                                               '#include "saturn/sh2.h"\n#include "combat_timing.h"\n#include "graphics_transfer_timing.h"', 1))
