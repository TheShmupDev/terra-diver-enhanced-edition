"""Game-specific control-flow information for the pinned Saturn static recompiler."""
from pathlib import Path

from saturnrecomp import build
from saturnrecomp.recomp import discover, emit
from saturnrecomp.recomp.__main__ import generate
from .ship_codegen import ShipBody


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
        first = previous = None
        total = 0
        for address, index, kind in self.locations:
            if kind != "insn":
                continue
            if previous is None or index != previous + 1:
                if total:
                    lines[first] = f"    terra_timing::advance(c, {total}); " + lines[first].lstrip()
                first, total = index, 0
            instruction = self.ops[address]
            total += issue_cost(instruction)
            if instruction.delay:
                total += issue_cost(self.img.insn(address + 2))
            lines[index] = lines[index].replace("SH2_POLL(c);", "terra_timing::branch_poll(c);")
            previous = index
            if instruction.op in CONTROL_TRANSFERS or index - first >= 11:
                lines[first] = f"    terra_timing::advance(c, {total}); " + lines[first].lstrip()
                previous, total = None, 0
        if total:
            lines[first] = f"    terra_timing::advance(c, {total}); " + lines[first].lstrip()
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

        # The menu, training and ending share STG_E. Combat overlays occupy
        # the same address and reuse the same resident graphics routines.
        setup = [
            "    extern bool saturn_load_timing;",
            "    auto menu_overlay = [] {",
            "        return ld32(0x060E0000u) == 0x2FE62FD6u && ld32(0x060E0004u) == 0x2FC62FB6u;",
            "    };",
        ]
        if self.f.entry == 0x06004704:
            # The sprite list walker calls the format dispatcher with its return
            # address at SP+8. The same decoder streams individual sprites during
            # combat. Only preloaded screen lists use these transfer timings.
            # The post-game initials use sprite list 73 while the combat bank
            # is still resident. Check its list walker and loader return PCs.
            setup += [
                "    const bool list_format = c.pr == 0x0600DB94u || c.pr == 0x0600DC10u ||",
                "                             c.pr == 0x0600DC3Au || c.pr == 0x0600DC60u;",
                "    const bool list = saturn_load_timing && list_format && ld32(c.r[15] + 8) == 0x0600DD78u;",
                # Continue-screen tiles go through the background loader while
                # the stage bank is still mapped. Its destination is work RAM.
                "    const bool continue_tiles = saturn_load_timing && c.pr == 0x060118ECu &&",
                "                                ld32(c.r[15] + 8) == 0x06023714u;",
                "    const bool timed = continue_tiles || (list && (menu_overlay() || (c.pr == 0x0600DC60u &&",
                "        ld32(c.r[15] + 40) == 0x0600DDC6u && ld32(c.r[15] + 64) == 0x06014872u)));",
                "    const unsigned memory_clocks = continue_tiles ? 8 : 16, input_clocks = 20;",
                "    constexpr unsigned poll_cost = 220;",
            ]
        else:
            # The blocking upload, sliced upload and menu tile loader share
            # this decoder. The ranking loader saves its caller at SP before
            # decoding its three resources. Preserve its measured transfer cost.
            setup += [
                "    const bool upload = saturn_load_timing &&",
                "        (c.pr == 0x060117EEu || c.pr == 0x060119FEu || c.pr == 0x06051A04u);",
                "    const uint32_t caller = upload && c.pr == 0x060117EEu ? ld32(c.r[15]) : 0;",
                "    const bool ranking = caller == 0x0600B34Cu || caller == 0x0600B350u || caller == 0x0600B35Cu;",
                # The title can be loaded directly on game over with a combat
                # bank still resident. Its background loader saved PR at SP+4.
                "    const bool title_image = upload && c.pr == 0x060119FEu && ld32(c.r[15] + 4) == 0x06008804u;",
                "    const bool timed = upload && (ranking || title_image || menu_overlay());",
                # The training map and credit slides use the same two-pass tile
                # upload. The original spends about two fields decoding each slide.
                # The first credit slide goes through the shared image dispatcher.
                # The slide sequencer's saved return PC distinguishes it from other callers.
                "    const bool first_slide = caller == 0x06024F42u && ld32(c.r[15] + 24) == 0x0605D6D2u;",
                "    const bool map = (first_slide || caller == 0x060E1532u || caller == 0x060E7F98u) && menu_overlay();",
                # A normal credit can enter ranking while its active stage is
                # still resident. Its low-RAM stream feeds the shared decoder
                # under the combat screen's transfer workload.
                # The unattended demo also leaves its combat bank resident.
                # Its ranking dispatcher saves a different return PC from a played credit.
                "    const bool attract = ranking && ld32(c.r[15] + 32) == 0x0600BFA8u;",
                "    const bool menu_tiles = map || attract || (ranking && menu_overlay());",
                "    const unsigned memory_clocks = menu_tiles ? 8 : (ranking ? 9 : 16);",
                "    const unsigned input_clocks = menu_tiles ? 12 : 20;",
                # Credit slides and their ranking upload retire about 11.2
                # guest clocks per poll. Carry the fraction across the tile stream.
                "    const unsigned poll_cost = first_slide || caller == 0x060E1532u ||",
                "                               (ranking && menu_overlay()) ? 224 : 220;",
            ]
        setup += [
            "    unsigned clocks = 0;",
            "    auto advance = [&](unsigned cost) {",
            "        if (!timed) return;",
            "        clocks += cost * 5;",
            "        while (clocks >= poll_cost) { clocks -= poll_cost; SH2_POLL(c); }",
            "    };",
        ]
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
                    return 'input_clocks'
                return 'memory_clocks'
            return '4'

        for address, index, kind in self.locations:
            if kind != 'insn':
                continue
            instruction = self.ops[address]
            executed = [instruction]
            if instruction.delay:
                executed.append(self.img.insn(address + 2))
            clocks = ' + '.join(instruction_clocks(op) for op in executed)
            code = lines[index].lstrip().replace('SH2_POLL(c);', 'if (!timed) { SH2_POLL(c); }')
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
                 hooks={"SOQ": (0x06007834, 0x060091AC, 0x0603A15C)},
                 callable_entries={module.name for module in game.modules if module.callable_entry})
        for header in Path(destination).glob("p_*_funcs.h"):
            contents = header.read_text()
            header.write_text(contents.replace('#include "saturn/sh2.h"',
                                               '#include "saturn/sh2.h"\n#include "combat_timing.h"', 1))
    finally:
        discover.Program = original
        emit.Body = original_body
