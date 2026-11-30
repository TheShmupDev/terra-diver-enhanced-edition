"""Game-specific control-flow information for the pinned Saturn static recompiler."""
from saturnrecomp import build
from saturnrecomp.recomp import discover, emit
from saturnrecomp.recomp.__main__ import generate


class TerraProgram(discover.Program):
    def _switch(self, address):
        # The Rev A graphics decoder branches into unrolled byte-copy loops.
        # Its register contains 6 * (127 - length). Each copy spans three SH-2
        # instructions. A zero-length copy lands on the instruction after the loop.
        if self.img.base == 0x06004000 and address in (0x06004726, 0x06004A3C, 0x06004DBC, 0x06005108):
            first = address + 4
            return list(range(first, first + 6 * 128, 6)), 0, 0
        return super()._switch(address)


class TerraBody(emit.Body):
    def emit(self):
        lines = super().emit()
        if self.img.base != 0x06004000 or self.f.entry != 0x06004D54:
            return lines

        # These three call sites load the ranking screen's graphics resources.
        # Its wrapper saves the caller's PR on top of the guest stack before it
        # invokes the decoder. Observe that call chain before the decoder prologue.
        setup = [
            "    extern bool saturn_load_timing;",
            "    const uint32_t caller = saturn_load_timing && c.pr == 0x060117EEu ? ld32(c.r[15]) : 0;",
            "    const bool ranking = caller == 0x0600B34Cu || caller == 0x0600B350u || caller == 0x0600B35Cu;",
            "    unsigned clocks = 0;",
            "    auto advance = [&](unsigned cost) {",
            "        if (!ranking) return;",
            "        clocks += cost;",
            "        while (clocks >= 11) { clocks -= 11; SH2_POLL(c); }",
            "    };",
        ]
        # The ordinary back-edge poll bills a 127-byte unrolled copy like a
        # single branch. Count executed instructions, delay slots and RAM
        # transfers. One runtime poll represents about eleven SH-2 clocks.
        branches = {'bra', 'braf', 'bsr', 'jmp', 'jsr', 'rts', 'bt/s', 'bf/s', 'bt', 'bf'}

        def instruction_clocks(instruction):
            if instruction.op in branches:
                return 2
            if instruction.op.startswith('mov.') and '@' in instruction.text:
                return 3
            return 1

        for address, index, kind in self.locations:
            if kind != 'insn':
                continue
            instruction = self.ops[address]
            executed = [instruction]
            if instruction.delay:
                executed.append(self.img.insn(address + 2))
            clocks = sum(instruction_clocks(op) for op in executed)
            code = lines[index].lstrip().replace('SH2_POLL(c);', 'if (!ranking) { SH2_POLL(c); }')
            lines[index] = f'    advance({clocks}); {code}'
        lines[1:1] = setup
        self.locations = [(a, i + len(setup), kind) for a, i, kind in self.locations]
        return lines


def generate_native(game, destination):
    # Module discovery is selected at construction in this toolkit revision.
    original = discover.Program
    original_body = emit.Body
    discover.Program = TerraProgram
    emit.Body = TerraBody
    try:
        generate(build.specs(game), str(destination), title=game.name,
                 callable_entries={module.name for module in game.modules if module.callable_entry})
    finally:
        discover.Program = original
        emit.Body = original_body
