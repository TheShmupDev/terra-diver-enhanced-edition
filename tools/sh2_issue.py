"""Emit master SH-2 instruction and bus timing for the two Sega releases."""
import re

from saturnrecomp.sh2 import decode

from .combat_codegen import CONTROL_TRANSFERS


def operand_info(ins):
    """Decode the dependencies and bus operation once, when building the port."""
    no_register, gbr = 16, 17
    base = index = dest = no_register
    width = offset = write = literal = reads = 0
    op = ins.op
    if op in ("mov.b", "mov.w", "mov.l", "sts.l", "stc.l", "lds.l", "ldc.l"):
        width = {"b": 1, "w": 2, "l": 4}[op[-1]]
        operands = ins.fmt.split(" ", 1)[1]
        write = int(not operands.startswith("@"))
        if ins.target is not None:
            literal, offset = 1, ins.target - (ins.pc + 4)
        else:
            address = operands.split(",@", 1)[-1] if write else operands.rsplit(",", 1)[0]
            base = gbr if "gbr" in address else ins.n if "Rn" in address else ins.m
            if "r0," in address:
                index = 0
            offset = -width if "@-" in ins.fmt else (ins.disp or 0)
        if not write:
            reg = operands.rsplit(",", 1)[1]
            dest = ins.n if reg == "Rn" else 0 if reg == "r0" else no_register
    elif op == "mova":
        reads = 1
    elif op not in CONTROL_TRANSFERS | {"stc", "ldc", "sts", "lds", "mul.l", "muls.w", "mulu.w",
                                         "dmuls.l", "dmulu.l", "div0u", "clrmac", "nop", "sett", "clrt", ".word"}:
        for reg in re.findall(r"\br(\d+)\b", ins.text):
            reads |= 1 << int(reg)
    kind = "issue"
    if op in ("bra", "bsr", "braf", "bsrf", "jmp", "jsr", "rts"):
        kind = "jump"
    elif op in ("bt", "bf", "bt/s", "bf/s"):
        kind = "conditional_delay" if ins.delay else "conditional"
    elif op in ("mul.l", "dmuls.l", "dmulu.l"):
        kind = "long_multiply"
    elif op in ("muls.w", "mulu.w"):
        kind = "word_multiply"
    elif op in ("sts.l", "stc.l", "lds.l", "ldc.l"):
        kind = "control_memory"
    return f"{{Op::{kind},{reads},{base},{index},{dest},{offset},{width},{write},{literal}}}"


def decode_table():
    return ("\n".join(operand_info(decode(word, 0x10000)) + "," for word in range(65536)) + "\n").encode()


def target(ins):
    if ins.op in CONTROL_TRANSFERS and ins.target is not None:
        return f"0x{ins.target:08X}u"
    if ins.op in ("jsr", "jmp"):
        return f"c.r[{ins.n}]"
    if ins.op in ("bsrf", "braf"):
        return f"(0x{ins.pc + 4:08X}u + c.r[{ins.n}])"
    if ins.op == "rte":
        return "sh2_issue::interrupt_return_pc()"
    return "c.pr" if ins.op == "rts" else "0"


def time_body(body, lines, *, saturn=False, live_issue_pcs=()):
    charges = ("terra_timing::advance(c,", "terra_timing::byte_copy_wait(c,") if saturn else (
        "terra_timing::advance(c,", "stv_timing::advance(c,", "SH2_POLL(c);")

    for pc, i, kind in body.locations:
        if kind != "insn":
            continue
        ins = body.ops[pc]
        dest = "ld32(c.r[15])" if saturn and ins.op == "rte" else target(ins)
        prefetch = f"0x{pc + 4:08X}u"
        calls = [f"sh2_issue::step(c, 0x{ins.word:04X}, {prefetch}, {dest});"]
        if ins.delay:
            taken = f"({dest} + 2)"
            if ins.op in ("bt/s", "bf/s"):
                test = "c.t" if ins.op == "bt/s" else "!c.t"
                taken = f"({test} ? {taken} : 0x{pc + 6:08X}u)"
            slot = body.img.insn(pc + 2)
            calls.append(f"sh2_issue::step(c, 0x{slot.word:04X}, {taken}, 0);")
        enabled = "(terra_timing::combat_active && !c.cpu)" if pc in live_issue_pcs else "count_cycles"
        code = lines[i].lstrip()
        # Outside combat the existing boot, menu and transfer timings apply.
        for charge in charges:
            code = code.replace(charge, f"if (!{enabled}) " + charge)
        lines[i] = f"    if ({enabled}) {{ " + " ".join(calls) + " sh2_issue::commit(c); } " + code
    setup = []
    if saturn:
        if body.img.base == 0x06004000:
            # Update objects, transform geometry, submit sprites, wait for display.
            work = {0x06007F28: True, 0x060107F4: True, 0x0605C0FC: True, 0x0606116E: False}
            if body.f.entry in work:
                active = "true" if work[body.f.entry] else "false"
                setup.append(f"    terra_timing::SaturnCombatWork work(c, {active});")
        setup.append("    const bool count_cycles = terra_timing::saturn_combat_issue(c);")
    else:
        setup.append("    const bool count_cycles = terra_timing::combat_active && !c.cpu;")
    lines[1:1] = setup
    body.locations = [(pc, i + len(setup), kind) for pc, i, kind in body.locations]
