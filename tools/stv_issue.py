"""Emit timing for the master SH-2 during JUET combat."""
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
        return "stv_issue::interrupt_return_pc()"
    return "c.pr" if ins.op == "rts" else "0"


def time_body(body, lines):
    for pc, i, kind in body.locations:
        if kind != "insn":
            continue
        ins = body.ops[pc]
        dest = target(ins)
        prefetch = f"0x{pc + 4:08X}u"
        calls = [f"stv_issue::step(c, 0x{ins.word:04X}, {prefetch}, {dest});"]
        if ins.delay:
            taken = f"({dest} + 2)"
            if ins.op in ("bt/s", "bf/s"):
                test = "c.t" if ins.op == "bt/s" else "!c.t"
                taken = f"({test} ? {taken} : 0x{pc + 6:08X}u)"
            slot = body.img.insn(pc + 2)
            calls.append(f"stv_issue::step(c, 0x{slot.word:04X}, {taken}, 0);")
        code = lines[i].lstrip()
        # Outside combat the existing boot, menu and transfer timings apply.
        for charge in ("terra_timing::advance(c,", "stv_timing::advance(c,", "SH2_POLL(c);"):
            code = code.replace(charge, "if (!count_cycles) " + charge)
        lines[i] = "    if (count_cycles) { " + " ".join(calls) + " stv_issue::commit(c); } " + code
    lines.insert(1, "    const bool count_cycles = terra_timing::combat_active && !c.cpu;")
    body.locations = [(pc, i + 1, kind) for pc, i, kind in body.locations]
