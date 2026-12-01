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


def charge_combat_blocks(body, lines, timed_byte_reads=()):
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
        lines[index] = lines[index].replace("SH2_POLL(c);", "terra_timing::branch_poll(c);")
        previous_line = index
        if instruction.op in CONTROL_TRANSFERS or index - block_start >= 11:
            lines[block_start] = f"    terra_timing::advance(c, {block_units}); " + lines[block_start].lstrip()
            previous_line, block_units = None, 0
    if block_units:
        lines[block_start] = f"    terra_timing::advance(c, {block_units}); " + lines[block_start].lstrip()
