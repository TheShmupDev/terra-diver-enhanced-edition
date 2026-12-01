"""Native lock banks for the optional Ōbu conversion of the two Sega programs."""
from saturnrecomp.recomp import emit


class ShipBody(emit.Body):
    # Instructions forming the player stride (player << 6), in target acquisition,
    # release, rendering, cleanup and enemy destruction. Slot indices still use
    # the original 8-byte target and 96-byte marker records.
    wide_shifts = {
        "saturn": {0x0601acf8, 0x0601ad14, 0x0601e1c2, 0x0601e30c, 0x0601e31e,
                   0x0601e41c, 0x0601e452, 0x0601e954, 0x0601e9a2, 0x0601e9bc,
                   0x0601e9d4, 0x0601f3b6, 0x0601f374, 0x0601f3e2, 0x0601f458},
        "stv": {0x0601887a, 0x06018896, 0x0601b6ca, 0x0601b7f2, 0x0601b804,
                0x0601b904, 0x0601b93c, 0x0601be14, 0x0601be62, 0x0601be7c,
                0x0601be94, 0x0601c322, 0x0601c2e0, 0x0601c34e, 0x0601c3c4},
    }

    def _call(self, target):
        original = super()._call(target)
        arcade = self.ship_platform == "stv"
        hosen = 0x0601d4fc if arcade else 0x060205bc
        tracking = 0x0601c85c if arcade else 0x0601f91c
        if self.img.base == 0x06004000 and self.f.entry == hosen and target == tracking:
            cap = 0x06063ff4 if arcade else 0x0606d104
            return (f"if (ld16(0x{cap:x}) == 9 && ld16(c.r[4] + 0x78) == 2) "
                    f"terra_oubu_homing(c, {emit.fname(target)}); else {{ {original} }}")
        return original

    def _stmt(self, ins):
        original = super()._stmt(ins)
        if self.img.base != 0x06004000:
            return original
        arcade = self.ship_platform == "stv"
        records = 0x060c10ac if arcade else 0x060c8c30
        cap = 0x06063ff4 if arcade else 0x0606d104
        enabled = f"(ld16(0x{cap:08x}u) == 9)"
        reg = f"c.r[{ins.n}]"
        value = self._literal(ins)
        # The PS primary shot increments its local counter before alternating
        # bounds checks and collision registration (AC.BIN at 800D6560).
        # This word is unused by the Sega primary-shot routine. Mark the
        # projectile at spawn because the active pilot can change in co-op.
        phase = "c.r[14] + 0x7c"
        if ins.pc == (0x060167a2 if arcade else 0x06018a96):
            assert ins.text == "mov.w r0,@(20,r14)"
            ship = 0x060bda24 if arcade else 0x060c55a8
            # Special Mode adds one to the template damage (800D6334).
            return (f"{original} if {enabled} {{ bool oubu = ld32(0x{ship:x}) == 2; "
                    f"st16({phase}, oubu ? 0x8000 : 0); "
                    f"if (oubu) st8(c.r[14] + 0x98, ld8(c.r[14] + 0x98) + 1); }}")
        register_hit = 0x06016fbe if arcade else 0x060193a4
        draw = 0x06016fc6 if arcade else 0x060193ac
        if ins.pc == (0x06016fb0 if arcade else 0x0601935a):
            return (f"if ({enabled} && (ld16({phase}) & 0x8000)) {{ "
                    f"auto next = ld16({phase}) ^ 1; st16({phase}, next); "
                    f"if (!(next & 1)) {{ c.r[4] = c.r[14]; goto L_{register_hit:08X}; }} }} {original}")
        if ins.pc == register_hit:
            return f"if ({enabled} && ld16({phase}) == 0x8001) goto L_{draw:08X}; {original}"
        if value == records or value == records + 128:
            bank = 0x41000000 if value == records else 0x41000200
            return f"{reg} = {enabled} ? 0x{bank:08x}u : 0x{value:08x}u;"
        if ins.pc in self.wide_shifts[self.ship_platform]:
            assert ins.op == "shll2"
            return f"{reg} <<= 2 + int{enabled};"
        if ins.pc == (0x0601b94a if arcade else 0x0601e460):
            assert ins.op == "shll8"
            return f"{reg} <<= 8 + int{enabled};"
        if ins.pc in ((0x0601bdbe, 0x0601e466) if arcade else (0x0601e8fe, 0x06021526)):
            assert ins.op == "add" and ins.imm == 64
            return f"{reg} += {enabled} ? 128 : 64;"
        if ins.pc == (0x0601c326 if arcade else 0x0601f3ba):
            # The original clears two adjacent entries per loop. Clear just the
            # added ninth record before leaving the original eight-entry loop intact.
            assert ins.text == "mov #8,r4"
            return f"if {enabled} st8(c.r[5] + 64, 0); {original}"
        live = 0x060c1076 if arcade else 0x060c8bfa
        release_player = "ld32(c.r[14])"
        owner = "ld16(c.r[14] + 0x74)"
        geometry = f"ld16(0x{live - 32:x} + 2 * {owner})"
        converted = f"({enabled} && ld16(0x{live:x} + 2 * {release_player}) == 9)"
        projectile = f"({enabled} && ld16(0x{live:x} + 2 * {owner}) == 9)"
        subtype_two = f"({enabled} && ld16(c.r[14] + 0x78) == 2)"
        # Keep the original geometry for acquisition. The PlayStation dispatches
        # HO-SEN (6) to the homing projectile and OUKA (7) to the beam.
        if ins.pc == (0x0601b6fc if arcade else 0x0601e1f0):
            assert ins.text == "extu.w r0,r0"
            return (f"{original} if {converted} {{ c.r[7] = c.r[9]; "
                    f"c.r[0] = (c.r[0] == 1 ? 2u : 1u); }}")
        if ins.pc == (0x0601b7d2 if arcade else 0x0601e2ea):
            assert ins.text == "mov #124,r0"
            return (f"if {converted} st16(c.r[4] + 0x78, "
                    f"ld16(c.r[11] + 2 * {release_player}) == 1 ? 2 : 0); {original}")
        if ins.pc == (0x0601d612 if arcade else 0x060206d2):
            # The PS1 lock validator also drops a target at Y >= 384. At this
            # instruction the original Sega routine has already checked its owner.
            assert ins.text == "cmp/eq #-1,r0"
            return (f"if (c.r[0] == 0 && {subtype_two} && "
                    f"(int32_t)ld32(ld32(c.r[14] + 12) + 0x38) >= 0x01800000) "
                    f"c.r[0] = 0xffffffffu; {original}")
        # SLPS-01172 supplies an extra row of trail colours and eight homing
        # launch vectors. Lock ordinal eight reads three further donor words.
        trail = 0x06064294 if arcade else 0x0606d460
        homing_start = 0x0601d4fc if arcade else 0x060205bc
        if homing_start <= ins.pc < homing_start + 0x950 and value in (trail, trail + 2):
            offset = 144 - 2 * 16 + value - trail
            return f"{reg} = {subtype_two} ? 0x{0x41001000 + offset:x}u : 0x{value:x}u;"
        if ins.pc == (0x0601d59c if arcade else 0x0602065c):
            return f"{reg} = {subtype_two} ? 0x41001000u : 0x{value:x}u;"
        if ins.pc == (0x0601d584 if arcade else 0x06020644):
            assert ins.text == "mov.b @(r0,r2),r3"
            return f"if ({enabled} && c.r[2] == 2) c.r[3] = {geometry} == 1 ? 6 : 8; else {{ {original} }}"
        if ins.pc == (0x0601d59e if arcade else 0x0602065e):
            assert ins.text == "mov.w @(r0,r3),r2"
            return f"if ({enabled} && c.r[3] == 4) c.r[2] = 7; else {{ {original} }}"
        # OUKA's headings repeat modulo nine and its base hit deals five.
        if ins.pc == (0x0601c596 if arcade else 0x0601f656):
            assert ins.text == "mov #2,r3"
            return f"c.r[3] = {projectile} ? ({geometry} == 2 ? 5u : 3u) : 2u;"
        if ins.pc == (0x0601c5b0 if arcade else 0x0601f670):
            assert ins.text == "and r0,r4"
            return f"if {projectile} c.r[4] = (c.r[0] & 0xffffu) % 9; else {{ {original} }}"
        if ins.pc == (0x0601c5b4 if arcade else 0x0601f674):
            return f"{reg} = {projectile} ? 0x4100106cu : 0x{value:x}u;"
        return original
