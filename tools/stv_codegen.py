"""ST-V instruction translation, including cabinet transfer timing and gameplay hooks."""
from .combat_codegen import add_state_continuations, charge_combat_blocks
from .ship_codegen import ShipBody
from .sh2_issue import time_body


class FirmwareBody(ShipBody):
    ship_platform = "stv"

    # Attract and pilot selection upload artwork in blocking batches. During
    # gameplay the cartridge streams the same formats alongside the rest of the frame.
    artwork_transfer_costs = {0x0600474c: 140, 0x06004760: 600, 0x0600476a: 520,
                             0x06004800: 900, 0x06004856: 1410}

    # JUET reads a cartridge token, then emits one or more tile bytes.
    # Charge the token once regardless of the length of the run.
    stage_ring_costs = {0x06004800: 724, 0x06004856: 892}
    stage_token_costs = {0x0600487e: 1187, 0x060047ca: 1397}

    # Extra ns per operation, above the translator's normal loop/call polls.
    # Estimated from the SH-2 PCs and transfer pointers on successive VBlanks.
    # Generic copies are charged only when accessing the measured memory banks.
    transfer_costs = {
        0x00000d16: ("mov.l", 490),   # relocate BIOS from ROM to work RAM
        0x00001768: ("mov.b", 370),   # unpack the BIOS sound program, literal
        0x000017b2: ("mov.b", 2150),  # read back from sound RAM and copy
        0x00002cba: ("mov.b", 263),   # clear sound memory
        0x00003f4c: ("mov.l", 1030),  # upload BIOS sound tables
        0x00003f60: ("mov.l", 1030),
        0x00003f74: ("mov.l", 1030),
        0x0000401c: ("mov.w", 265),   # fill sound RAM with 16-bit words
        0x00004538: ("mov.w", 2890),  # firmware copies two odd-lane ROM bytes
        0x000046f4: ("mov.w", 1190),  # one odd-lane cartridge byte
        0x060040a2: ("mov.b", 1350),  # bootstrap copies odd-lane ROM bytes
        0x060040c4: ("mov.b", 1350),
        0x06004112: ("mov.w", 445),   # stage overlay copy
        0x0600474c: ("mov.b", 165),   # direct graphics decoder, repeated byte
        0x06004760: ("mov.b", 780),   # literal byte
        0x0600476a: ("mov.b", 630),   # next token
        0x06004800: ("mov.b", 1050),  # ring-buffer decoder, back reference
        0x06004856: ("mov.b", 1640),  # literal byte
        # Each transformed tile is written to both tilemaps. The JUET trace places
        # the opening HUD write on scanline 4 with this transfer time.
        0x06024472: ("mov.w", 3264),
        0x06053790: ("mov.b", 456),   # copy cartridge samples into sound RAM
        0x060537b0: ("mov.b", 456),
    }

    def emit(self):
        lines = super().emit()
        if self.img.base in (0x200, 0x06000c00):
            time_body(self, lines)
            return lines
        if self.img.base not in (0x06004000, 0x060E0000):
            return lines
        if self.img.base == 0x06004000 and self.f.entry in (0x0600472c, 0x06004790):
            lines[1:1] = ["    const auto scene = ld8(0x0608DA80u);",
                          "    const bool loading_artwork = scene == 7 || scene == 10 || scene == 12 || scene == 14;"]
            self.locations = [(address, line + 2, kind) for address, line, kind in self.locations]
        # The direct decoder charges cartridge time per literal and per token.
        # Its back-references read the output buffer in work RAM.
        direct_decoder = self.img.base == 0x06004000 and self.f.entry == 0x0600472c
        charge_combat_blocks(self, lines, (0x0600475c, 0x0600476a) if direct_decoder else (),
                             display_waits=(0x0605D9DE, 0x0605D9E6))
        live_issue_pcs = ()
        if self.img.base == 0x06004000 and self.f.entry == 0x06012206:
            # JUET uses the same dispatcher for the introduction and live play.
            # The stage counter becomes nonzero when the first update finishes.
            index = next(line for address, line, kind in self.locations if address == 0x06012270 and kind == "insn")
            lines[index] = ("    combat.select_gameplay(c, c.r[0] == 2 && ld8(0x0608DA80) == 6"
                            " && ld32(0x060BD9A8) != 0); " + lines[index].lstrip())
            lines.insert(1, "    terra_timing::CombatLoop combat;")
            self.locations = [(address, line + 1, kind) for address, line, kind in self.locations]
            # The dispatcher entered before combat. Sample the live SH-2 clock
            # for its scene-number bounds check and its per-frame scene flags.
            live_issue_pcs = {*range(0x06012272, 0x0601227A, 2), *range(0x06012544, 0x0601257E, 2)}
        time_body(self, lines, live_issue_pcs=live_issue_pcs)
        if self.img.base == 0x06004000 and self.f.entry == 0x0605349C:
            # This general byte-copy loop runs from work RAM while the SCU streams
            # cartridge data to video RAM. Retire due DMA before its next group of
            # four loads so the translated SH-2 can take the interrupt mid-copy.
            loop = next(i for pc, i, kind in self.locations if pc == 0x060534AA and kind == "insn")
            lines[loop] = "    if (count_cycles) stv_timing::poll_copy_dma(); " + lines[loop].lstrip()
        if self.img.base == 0x06004000 and self.f.entry in (0x0600472C, 0x06004790, 0x0600D9BC):
            # Pilot selection blocks on both decoders. The ending also streams
            # backdrops through the ring decoder between displayed credit pages.
            precise_load = {
                0x0600472C: "ld16(0x0608da80u) == 0x0a00",
                0x06004790: "ld8(0x0608da80u) == 5 || ld16(0x0608da80u) == 0x0a00 || stv_timing::stage_loading()",
                0x0600D9BC: "stv_timing::stage_loading()",
            }[self.f.entry]
            lines[1:1] = ["    terra_timing::CombatLoop loading;",
                          f"    if (!terra_timing::combat_active && ({precise_load})) loading.select(c, true);"]
            self.locations = [(address, line + 2, kind) for address, line, kind in self.locations]
        if self.img.base == 0x06004000 and self.f.entry == 0x0605EE9A:
            for pc, i, kind in self.locations:
                if kind != "insn":
                    continue
                if pc == 0x0605EEC0:
                    lines[i] = "    if (c.cpu) { sh2_issue::finish_slave_sort(); count_cycles = false; } " + lines[i].lstrip()
                elif pc == 0x0605EECA:
                    lines[i] = ("    if (c.cpu && terra_timing::combat_active && ld32(0x260788dcu) == 0x0605929cu) "
                                "{ count_cycles = true; sh2_issue::begin_slave_sort(); } " + lines[i].lstrip())
        if self.img.base == 0x06004000 and self.f.entry == 0x0605EEFE:
            # The master waits in a separate translated function from the worker.
            # Its status read can complete only after the secondary retires the sort.
            i = next(i for pc, i, kind in self.locations if pc == 0x0605EF04 and kind == "insn")
            lines[i] = ("    if (count_cycles && (c.r[2] & 0x80) && !sh2_issue::slave_ready()) "
                        "c.r[2] &= ~0x80u; " + lines[i].lstrip())
        if self.img.base == 0x06004000 and self.f.entry == 0x0605377C:
            for pc, i, kind in self.locations:
                if kind != "insn":
                    continue
                if pc == 0x0605377C:
                    lines[i] = ("    const bool sample = !count_cycles && !c.cpu && !terra_timing::fast_combat && "
                                "stv_timing::sound_ram(c.r[4]) && (c.r[5] & 0xfe000000u) == 0x22000000u; "
                                "const uint64_t period = sample ? onchip_phi_ns(24ull << 16) : 0; " + lines[i].lstrip())
                elif pc in (0x06053790, 0x060537B0):
                    lines[i] = lines[i].replace("if (stv_timing::cartridge_to_sound_ram(c))",
                                                "if (sample) retire_sample(c,period); else if (stv_timing::cartridge_to_sound_ram(c))")
                elif pc in (0x06053798, 0x060537B6):
                    lines[i] = lines[i].replace("terra_timing::branch_poll(c);", "if (!sample) terra_timing::branch_poll(c);")
        add_state_continuations(self, lines, True)
        return lines

    def _stmt(self, ins):
        original = super()._stmt(ins)
        if self.img.base == 0x06004000:
            # JUET: full-stock pickup, two bomb firing paths and respawn.
            if ins.pc == 0x06015b76:
                assert ins.text == "extu.b r5,r5"
                return original + " c.r[5] = enhanced::bonus_index(c.r[5]);"
            if ins.pc == 0x06015b86:
                assert ins.text == "mov #6,r4"
                return "c.r[4] = enhanced::cap_bonus ? 5 : 6;"
            if ins.pc == 0x06015b98:
                assert ins.text == "add #1,r2"
                return "if (!enhanced::single_step) { " + original + " }"
            if ins.pc == 0x06015ba6:
                assert ins.text == "mov.b r3,@r2"
                return "c.r[3] = enhanced::bonus_index(c.r[3]); " + original
            if ins.pc == 0x06015b6a:
                return ("if (enhanced::extend_stock) enhanced_collect_bomb(c); " + original)
            if ins.pc in (0x0601880c, 0x0601896c):
                assert ins.text == "add #-1,r1"
                return ("if (!enhanced::extend_stock || !enhanced_spend_reserve(c.r[10])) { " + original + " }")
            if ins.pc in (0x060197e4, 0x060197fa):
                return ("if (enhanced::extend_stock) enhanced::reserve[c.r[2] - enhanced::stock_address] = 0; " + original)
        if self.img.base == 0x06010000:
            if ins.pc == 0x06012e26:
                # The cabinet BIOS reads the 4 KiB odd-lane cartridge header.
                # Successive reads are 61 SH-2 clocks apart, including the loop.
                assert ins.text == "mov.w @r2,r1"
                return ("if ((c.r[2] & 0x1e000000u) == 0x02000000u) "
                        "stv_timing::advance(c, 1730); " + original)
            if ins.pc == 0x06024a04:
                # JUET fills two VRAM longwords in 12 SH-2 clocks at master/61.
                # The loop poll accounts for 400 ns of that 419 ns interval.
                assert ins.op == "mov.l"
                return "stv_timing::advance(c, 19); " + original
            if ins.pc in (0x06025716, 0x06025762):
                assert ins.text == "mov.b r1,@r5"
                back_reference = "true" if ins.pc == 0x06025762 else "false"
                return f"stv_timing::advance(c, stv_timing::bios_unpack_ns(c.r[5], {back_reference})); " + original
        if self.img.base == 0x2f000 and ins.pc in (0x2f500, 0x2f612):
            # The BIOS computes the next pattern once per tested byte or word.
            # The two 512 KiB low RAM chips each take about 1,380 video fields.
            assert ins.text == "mov r12,r10"
            return "stv_timing::advance(c, 1410); " + original
        if self.img.base == 0x06004000 and ins.pc in self.stage_token_costs:
            return f"if (scene == 6) stv_timing::advance(c, {self.stage_token_costs[ins.pc]}); " + original
        if self.img.base not in (0x200, 0x06004000) or ins.pc not in self.transfer_costs:
            return original
        opcode, ns = self.transfer_costs[ins.pc]
        assert ins.op == opcode
        if ins.pc == 0x06004112:
            ns = f"stv_timing::stage_overlay_copy(c) ? 438 : {ns}"
        if ins.pc in self.artwork_transfer_costs:
            if ins.pc in self.stage_ring_costs:
                ns = f"(scene == 6 ? {self.stage_ring_costs[ins.pc]} : {ns})"
            ns = f"loading_artwork ? {self.artwork_transfer_costs[ins.pc]} : {ns}"
        if ins.pc == 0x06024472:
            # Each transformed tile already incurs 60 issue units (1,600 ns)
            # in the timed combat loop. JUET writes successive map words about
            # 3.84 us apart. Charging the full transfer again gives 5.52 us.
            ns = f"terra_timing::combat_active && !c.cpu ? 1600 : {ns}"
        charge = f"stv_timing::advance(c, {ns});"
        if ins.pc in (0x06053790, 0x060537b0):
            charge = f"if (stv_timing::cartridge_to_sound_ram(c)) {charge}"
        elif ins.pc == 0x00002cba:
            charge = f"if (stv_timing::sound_ram(c.r[4])) {charge}"
        elif ins.pc in (0x00001768, 0x000017b2):
            charge = f"if (stv_timing::sound_ram(c.r[5])) {charge}"
        return f"{charge} {original}"

    def _insn(self, pc):
        code, label = super()._insn(pc)
        if self.img.base == 0x200 and pc in (0x4f1e, 0x4f32):
            # These short DT/BF loops set the high and low EEPROM clock widths.
            assert self.img.insn(pc).op == "bf" and "SH2_POLL(c);" in code
            code = code.replace("SH2_POLL(c);", "stv_timing::advance(c, 125);")
        if self.img.base == 0x200 and pc == 0xd08:
            # One poll per longword would give both work RAM banks the same speed.
            assert self.img.insn(pc).op == "bf/s" and "SH2_POLL(c);" in code
            code = code.replace("SH2_POLL(c);", "stv_timing::ram_fill(c, c.r[3]);")
        # During the high RAM test, the original firmware moves both SP and
        # the return PC to low RAM, then moves them back after restoring RAM.
        if self.img.base == 0x06010000:
            if pc == 0x0601c8b0:
                code = code.replace("SH2_RET(c, 0x0601C8B4u)", "SH2_RET(c, 0x0021C8B4u)")
            elif pc == 0x0601c8b8:
                code = code.replace("0x0601C8BCu", "0x0021C8BCu")
            elif pc == 0x0601c8be:
                code = code.replace("c.pr = 0x0601C8C2u", "c.pr = 0x0021C8C2u")
        # The reset vector enters through the cache-through alias. The two
        # register-relative jumps in its prologue switch to cached addresses.
        if self.img.base == 0x200 and pc in (0x21c, 0x23c):
            value = pc + 4
            code = code.replace(f"0x{value:X}u +", f"0x{0x20000000 + value:X}u +")
        return code, label
