"""Game-specific control-flow information for the pinned Saturn static recompiler."""
from pathlib import Path
from unittest.mock import patch

from saturnrecomp import build
from saturnrecomp.recomp import discover, emit
from saturnrecomp.recomp.__main__ import generate
from .combat_codegen import add_collision_observation, add_points_observation, add_state_continuations, charge_combat_blocks
from .sh2_issue import decode_table, time_body
from .ship_codegen import ShipBody
from .saturn_symbols import function_name
from .saturn_sprite import sprite_issue


class TerraProgram(discover.Program):
    def _switch(self, address):
        # The Rev A graphics decoder branches into unrolled byte-copy loops.
        # Its register contains 6 * (127 - length). Each copy spans three SH-2
        # instructions. A zero-length copy lands on the instruction after the loop.
        if self.img.base == 0x06004000 and address in (0x06004726, 0x06004A3C, 0x06004DBC, 0x06005108):
            first = address + 4
            return list(range(first, first + 6 * 128, 6)), 0, 0
        return super()._switch(address)


class TerraBody(ShipBody):
    ship_platform = "saturn"

    def _stmt(self, ins):
        if self.img.base == 0x06004000 and ins.pc == 0x06005624:
            # The Rev A peripheral reader has already identified the device.
            # r0 points to its eight-byte record and r14 is the port offset.
            assert ins.text == "mov.w @(2,r0),r0"
            return ("{ extern uint16_t read_pad_packet(uint32_t, unsigned); "
                    "c.r[0] = (uint32_t)(int16_t)read_pad_packet(c.r[0], c.r[14] >> 3); }")
        original = super()._stmt(ins)
        if self.img.base == 0x06004000:
            if ins.pc == 0x0606220E:
                # Before the game programs the SCU channel for a sprite upload.
                return "terra_timing::wait_for_sprite_dma(c); " + original
            # Rev A's extra-bomb pickup has separate normal and Special modes.
            # Keep the original task, SFX, award and HUD paths in both modes.
            if ins.pc == 0x06017C92:
                assert ins.text == "extu.b r5,r5"
                return original + " c.r[5] = enhanced::bonus_index(c.r[5]);"
            if ins.pc == 0x06017D0A:
                assert ins.text == "mov #6,r4"
                return "c.r[4] = enhanced::cap_bonus ? 5 : 6;"
            if ins.pc in (0x06017CB8, 0x06017D1C):
                assert ins.text == "add #1,r1"
                return "if (!enhanced::single_step) { " + original + " }"
            if ins.pc == 0x06017C6A:
                assert ins.text == "mov.l @(60,r14),r4"
                # The original full-pickup branch still gives its score
                # award. Give it a real bomb before that path clobbers r0.
                return ("if (enhanced::extend_stock) { auto address = saturn_bombs::stock_address + (ld32(c.r[13]) & 1); "
                        "uint32_t stock = ld8(address) + 1u; saturn_bombs::collect_surplus(address, stock); "
                        "st8(address, stock); } " + original)
            if ins.pc in (0x0601AC8A, 0x0601AE30):
                assert ins.text == "add #-1,r3"
                return "if (!saturn_bombs::spend_reserve(c.r[1])) { " + original + " }"
            if ins.pc in (0x0601AF22, 0x0601AF28):
                return "saturn_bombs::reset_reserve(c.r[4]); " + original
        return original

    def emit(self):
        lines = self._graphics_body()
        charge_combat_blocks(self, lines, display_waits=(0x06061182, 0x0606118A))
        if self.img.base == 0x06004000 and self.f.entry == 0x0600DD50:
            # SGL builds its texture catalog before the stage's combat counter starts.
            setup = ["    terra_timing::CombatLoop catalog;",
                     "    if (terra_timing::loading_combat_stage()) catalog.select(c, true);"]
            lines[1:1] = setup
            self.locations = [(a, i + len(setup), k) for a, i, k in self.locations]
        # These SGL/BIOS routines install and service DMA callbacks, change the SCU
        # mask and purge the cache. Completion can interrupt their next instruction.
        if self.img.base == 0x06004000 and self.f.entry in (
                0x0606220E, 0x0606232E, 0x06062408, 0x06064410,
                0x060649B0, 0x06064A5C, 0x06064ACC, 0x06064C82):
            for _, index, kind in self.locations:
                if kind == "insn":
                    lines[index] = ("    if (terra_timing::combat_active && !c.cpu && "
                                    "terra_timing::loading_combat_stage()) saturn_check_load_dma(c); "
                                    + lines[index].lstrip())
        # The resident Rev A CD library uses the master SH-2 while it sets
        # filters, drains sectors and polls the drive during a stage load.
        if self.img.base == 0x06004000 and 0x06063000 <= self.f.entry < 0x06067000:
            lines.insert(1, "    terra_timing::StageFileTiming file_timing(c);")
            self.locations = [(a, i + 1, k) for a, i, k in self.locations]
        if self.img.base == 0x06004000 and self.f.entry == 0x0604F438:
            # The sound driver scans SCSP RAM and polls its command mailbox
            # between CD reads. The last-life call loads the game-over bank
            # while the outer scene is still reporting combat.
            sound_timing = [
                "    terra_timing::CombatLoop sound_work;",
                "    if (terra_timing::loading_combat_stage()) sound_work.select(c, true);",
                "    terra_cd::TimedRequest sound_read(saturn_load_timing && !c.cpu && c.pr == 0x0601B91Au);",
            ]
            lines[1:1] = sound_timing
            self.locations = [(a, i + len(sound_timing), k) for a, i, k in self.locations]
        if self.img.base == 0x06004000 and self.f.entry == 0x06065B96:
            # GFS copies longwords from the fixed CD data port through R13
            # into the advancing R14 destination. Bill the complete loop body.
            address = 0x06065BB0
            index = next(i for a, i, kind in self.locations if a == address and kind == "insn")
            assert self.ops[address].text == "mov.l @r13,r2"
            fixed = "terra_timing::advance(c, 12);"
            assert fixed in lines[index]
            cost = "terra_timing::cd_fifo_copy_units(c.r[13], c.r[14], 12)"
            lines[index] = lines[index].replace(fixed, f"terra_timing::advance(c, {cost});", 1)
        if self.img.base == 0x06004000 and self.f.entry == 0x0601250E:
            # The stage loader selects /STG_L (directory 6) immediately before
            # arming the fade. Its SH-2 directory scan crosses VBlank on Rev A.
            # Charge the executed instructions, including calls into the ISO reader.
            setup = [
                "    terra_timing::CombatLoop directory_timing;",
                "    if (saturn_load_timing && c.pr == 0x06014C9Eu && (c.r[4] & 0xFFu) == 6)",
                "        directory_timing.select(c, true);",
            ]
            lines[1:1] = setup
            self.locations = [(a, i + len(setup), k) for a, i, k in self.locations]
        if self.img.base == 0x06004000 and self.f.entry == 0x06056D2C:
            # The byte-copy routine streams into the same VDP1 texture RAM
            # that the drawing processor is reading. Account for bus access
            # before the store in both the forward and backward copy loops.
            for address, index, kind in self.locations:
                if kind == "insn" and address in (0x06056D44, 0x06056D66):
                    assert "st8(" in lines[index]
                    lines[index] = "    terra_timing::advance(c, texture_wait); " + lines[index].lstrip()
            lines.insert(1, "    const unsigned texture_wait = (c.r[4] & 0x1FF80000u) == 0x05C00000u ? 10 : 0;")
            self.locations = [(a, i + 1, k) for a, i, k in self.locations]
        if self.img.base == 0x06004000 and self.f.entry == 0x06013FC8:
            # The dispatcher uses state 2 for combat. Other states handle disc
            # loads, game over and initials and have their own transfer timing.
            index = next(i for a, i, kind in self.locations if a == 0x06014070 and kind == "insn")
            lines[index] = "    combat.select_gameplay(c, c.r[0] == 2); " + lines[index].lstrip()
            lines.insert(1, "    terra_timing::CombatLoop combat;")
            self.locations = [(a, i + 1, k) for a, i, k in self.locations]
        add_state_continuations(self, lines, False)
        time_body(self, lines, saturn=True)
        add_collision_observation(self, lines, False)
        add_points_observation(self, lines, False)
        return lines

    def _graphics_body(self):
        lines = super().emit()
        if self.img.base != 0x06004000 or self.f.entry not in (0x06004704, 0x06004D54):
            return lines

        decoder = "sprite_transfer" if self.f.entry == 0x06004704 else "tile_transfer"
        setup = [f"    auto transfer = terra_timing::{decoder}(c);"]
        if decoder == "sprite_transfer":
            # The continue prompt runs inside the timed combat dispatcher.
            # Its reads and writes have already been charged by SH-2 issue.
            setup.extend(["    if (count_cycles && terra_timing::disc_timing()) transfer.timed = false;",
                          "    terra_timing::SpriteDecodeClock clock;",
                          "    terra_timing::CombatLoop outer_issue;",
                          "    if (transfer.stage_load) outer_issue.select(c, false);"])
        else:
            # Instruction issue already includes the tile reads and writes.
            # Retain the older transfer clock for menus and legacy replays.
            setup.append("    if (stage_upload) transfer.timed = false;")
        # The ordinary back-edge poll bills a 127-byte unrolled copy like a
        # single branch. Count executed instructions, delay slots and RAM
        # transfers in quarter clocks. One runtime poll represents about eleven SH-2 clocks.
        branches = {'bra', 'braf', 'bsr', 'jmp', 'jsr', 'rts', 'bt/s', 'bf/s', 'bt', 'bf'}

        def instruction_clocks(instruction):
            if instruction.op in ('bt', 'bf'):
                condition = 'c.t' if instruction.op == 'bt' else '!c.t'
                return f'transfer.branch_clocks({condition})'
            if instruction.op in branches:
                return '8'
            if instruction.op.startswith('mov.') and '@' in instruction.text:
                # R5 advances through the compressed input in low work RAM.
                if decoder == 'tile_transfer' and instruction.text == 'mov.b @r5+,r3':
                    return 'transfer.cached_read_clocks(c.r[5], transfer.input_clocks)'
                # Both decoders copy back-references through R2. Bytes from
                # the same work-RAM line reuse the first byte's cache fill.
                if instruction.text == 'mov.b @r2+,r3':
                    return 'transfer.cached_read_clocks(c.r[2], transfer.memory_clocks)'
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
            timing = f'transfer.advance(c, {clocks});'
            if decoder == 'sprite_transfer':
                timing = (f'if (transfer.stage_load) {{ const auto before = clock.issue; '
                          f'{sprite_issue(executed)} transfer.advance(c, (clock.issue - before) * 4); }} '
                          f'else {{ {timing} }}')
            lines[index] = f'    {timing} {code}'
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
                 hooks={"SOQ": (0x06007834, 0x06007AA0, 0x060091AC, 0x060141EA,
                                0x06037664, 0x0603A15C, 0x0603B1F0)},
                 callable_entries={module.name for module in game.modules if module.callable_entry})
        (Path(destination) / "sh2-issue-table.inc").write_bytes(decode_table())
        for header in Path(destination).glob("p_*_funcs.h"):
            contents = header.read_text()
            if header.name == "p_soq_funcs.h":
                contents = '#include "oubu_homing.h"\n#include "player_state.h"\n#include "collision_overlay.h"\n#include "point_awards.h"\n' + contents
            header.write_text(contents.replace('#include "saturn/sh2.h"',
                                               '#include "saturn/sh2.h"\n#include "combat_timing.h"\n#include "graphics_transfer_timing.h"\n#include "cd_copy_timing.h"\n#include "saturn_combat.h"\n#include "saturn_bomb_fixes.h"', 1))
