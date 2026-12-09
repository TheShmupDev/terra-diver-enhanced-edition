"""Account for the SH-2 instructions executed between scheduler polls during combat."""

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


def charge_combat_blocks(body, lines, timed_byte_reads=(), *, display_waits=()):
    # A label, a delay-slot branch, or a translated tail can end a block.
    # Keep each instruction's original map index for the trace debugger.
    block_start = previous_line = None
    block_units = 0
    for address, index, kind in body.locations:
        if kind != "insn":
            continue
        if previous_line is None or index != previous_line + 1:
            if block_units:
                lines[block_start] = f"    terra_timing::advance(c, {block_units}); " + lines[block_start].lstrip()
            block_start, block_units = index, 0
        instruction = body.ops[address]
        if address in timed_byte_reads:
            # The transfer clock already accounts for this bus access. The
            # SH-2 still issues the load and increments its source pointer.
            assert instruction.op == "mov.b" and instruction.text.startswith("mov.b @r5+,")
            block_units += 1
        else:
            block_units += issue_cost(instruction)
        if instruction.delay:
            block_units += issue_cost(body.img.insn(address + 2))
        poll = "wait_poll" if body.img.base == 0x06004000 and address in display_waits else "branch_poll"
        lines[index] = lines[index].replace("SH2_POLL(c);", f"terra_timing::{poll}(c);")
        previous_line = index
        if instruction.op in CONTROL_TRANSFERS or index - block_start >= 11:
            lines[block_start] = f"    terra_timing::advance(c, {block_units}); " + lines[block_start].lstrip()
            previous_line, block_units = None, 0
    if block_units:
        lines[block_start] = f"    terra_timing::advance(c, {block_units}); " + lines[block_start].lstrip()


# The point, radius and table-driven collision entry points use the same
# calling convention in both games. The observer reads by value before any
# instruction of the original collision pass.
collision_entries = {
    True: {0x06024CD8: "Pickup", 0x06024BDA: "Point", 0x06024D50: "Width", 0x06025092: "Table",
           0x0602535C: "Table", 0x06025110: (0x060251C2, "SweptPoint")},
    False: {0x06027FDA: "Pickup", 0x06027F00: "Point", 0x0602806C: "Width", 0x060283A2: "Table",
            0x0602865A: "Table", 0x06028404: (0x060284D0, "SweptPoint")},
}


def add_collision_observation(body, lines, arcade):
    if body.img.base != 0x06004000:
        return
    entry = body.f.entry
    if spec := collision_entries[arcade].get(entry):
        pc, probe = spec if isinstance(spec, tuple) else (entry, spec)
        at = next(i for addr, i, kind in body.locations if addr == pc and kind == "insn")
        layout = "arcade" if arcade else "saturn"
        lines[at] = (f"    terra_collision::capture(c, terra_collision::{layout}, "
                     f"terra_collision::Probe::{probe}); " + lines[at].lstrip())


def add_points_observation(body, lines, arcade):
    # Observe only these original score-store instructions inside the common
    # actor scoring routine, not the separate damage hit/pickup score paths.
    if body.img.base != 0x06004000:
        return
    entry, stores, layout = ((0x06026F26, (0x06026FB0, 0x06026FF6), "arcade") if arcade else
                             (0x0602A246, (0x0602A2D0, 0x0602A316), "saturn"))
    if body.f.entry != entry:
        return
    for pc in stores:
        at = next(i for addr, i, kind in body.locations if addr == pc and kind == "insn")
        assert body.ops[pc].text == "mov.l r3,@r4"
        lines[at] = (f"    {{ auto point_award = terra_points::before_store(c, terra_collision::{layout}); "
                     + lines[at].lstrip().split(" // ", 1)[0]
                     + f" terra_points::after_store(point_award, terra_collision::{layout}); }}  // {pc:08X} mov.l r3,@r4")


def add_state_continuations(body, lines, arcade):
    """Resume the gameplay loop and its caller with an already-restored SH-2 stack."""
    if body.img.base != 0x06004000:
        return
    # Read the original target selector before the briefing renderer reuses
    # it as a text cursor. Selector 1 announces the actual stage boss.
    briefing = 0x06033B10 if arcade else 0x060372B4
    if body.f.entry == briefing:
        at = next(i for addr, i, kind in body.locations if addr == briefing and kind == "insn")
        lines[at] = ("    if (practise::phase == practise::Phase::SeekingBoss && "
                     "ld8(c.r[4] + 2) <= 1 && ld16(c.r[4] + 0x70) == 1) "
                     "practise::boss_announced = true; " + lines[at].lstrip())
        return
    scene, combat, loop, after = ((0x06005B2C, 0x06012206, 0x0601226C, 0x06005BFA) if arcade else
                                  (0x06007A84, 0x06013FC8, 0x0601406C, 0x06007B58))
    if body.f.entry not in (scene, combat):
        return
    def instruction(pc):
        return next(i for addr, i, kind in body.locations if addr == pc and kind == "insn")
    if body.f.entry == scene:
        target = f"f_{combat:08X}" if arcade else f"dispatch_game_state_{combat:08X}"
        i = instruction(after)
        lines[i] = f"resume_scene_return: {lines[i].lstrip()}"
        code = f"if (player_state::resume_scene) {{ player_state::resume_scene = false; {target}(c); terra_timing::combat_active = false; goto resume_scene_return; }}"
        at = instruction(scene)
    else:
        i = instruction(loop)
        capture = "if (player_state::capture) player_state::capture(); "
        if arcade:
            # A loaded slot restores the saved combat clock at this boundary,
            # before the dispatcher's first instruction or next scene selection.
            capture = ("if (player_state::capture) { player_state::capture(); "
                       "count_cycles = terra_timing::combat_active && !c.cpu; } ")
        lines[i] = "    " + capture + lines[i].lstrip()
        code = f"if (player_state::resume_combat) {{ player_state::resume_combat = false; goto L_{loop:08X}; }}"
        at = instruction(combat)
    lines[at] = "    " + code + " " + lines[at].lstrip()
