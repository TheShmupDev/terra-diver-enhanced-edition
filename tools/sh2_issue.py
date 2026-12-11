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


def time_body(body, lines, *, saturn=False):
    charges = ("terra_timing::advance(c,", "terra_timing::byte_copy_wait(c,") if saturn else (
        "terra_timing::advance(c,", "stv_timing::advance(c,", "SH2_POLL(c);")

    launch_loop = not saturn and body.img.base == 0x06004000 and body.f.entry == 0x0604CCD0
    credits_loop = not saturn and body.img.base == 0x06004000 and body.f.entry == 0x060513FC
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
        code = lines[i].lstrip()
        # Outside combat the existing boot, menu and transfer timings apply.
        for charge in charges:
            code = code.replace(charge, "if (!count_cycles) " + charge)
        clock = "if (count_cycles) { " + " ".join(calls) + " sh2_issue::commit(c); } "
        if launch_loop and pc in (0x0604CD5A, 0x0604D8BC):
            # The JUET launch loop prepares a picture, then calls the display wait.
            # Its animation phase can change between passes through this same function.
            active = "ld16(0x0608DA80u) == 0x0402" if pc == 0x0604CD5A else "false"
            clock = (f"flight.select(c, {active}); "
                     "count_cycles = terra_timing::combat_active && !c.cpu; " + clock)
        if credits_loop and pc == 0x06051412:
            # The same dispatcher loads the ending, draws successive pages and exits.
            # A page can cross VBlank while it uploads a backdrop and builds the sprite list.
            clock = ("credits.select(c, stv_timing::credits_page()); "
                     "count_cycles = terra_timing::combat_active && !c.cpu; " + clock)
        lines[i] = "    " + clock + code
    setup = []
    if saturn:
        if body.img.base == 0x06004000:
            # Older tapes only timed the object update, geometry and sprite submission.
            if body.f.entry in (0x06007F28, 0x060107F4, 0x0605C0FC):
                setup.append("    terra_timing::SaturnCombatWork work(c, true);")
            elif body.f.entry == 0x0606116E:
                # The display wait polls two RAM flags. Its loads and interrupt
                # handlers run on the same SH-2 clock as the work that preceded it.
                setup.append("    terra_timing::SaturnCombatWork work(c, !terra_timing::legacy_saturn_replay);")
        if body.img.base == 0x06004000 and body.f.entry == 0x06013FC8:
            # The dispatcher runs across scene changes. Latch its clock after it
            # selects gameplay each pass, including after a practice restore.
            setup += ["    terra_timing::SaturnCombatWork work(c, !terra_timing::legacy_saturn_replay);",
                      "    bool count_cycles = false;"]
            i = next(i for pc, i, kind in body.locations if pc == 0x06014070 and kind == "insn")
            select = "combat.select_gameplay(c, c.r[0] == 2);"
            assert select in lines[i]
            lines[i] = lines[i].replace(select, select + " count_cycles = terra_timing::saturn_combat_issue(c);")
        else:
            setup.append("    const bool count_cycles = terra_timing::saturn_combat_issue(c);")
    else:
        if body.img.base == 0x06004000 and body.f.entry in (0x0605929C, 0x0605EFD0):
            setup.append("    const bool count_cycles = terra_timing::combat_active;")
        elif launch_loop or credits_loop:
            scope = "flight" if launch_loop else "credits"
            setup.append(f"    terra_timing::CombatLoop {scope};")
            setup.append("    bool count_cycles = terra_timing::combat_active && !c.cpu;")
        elif body.img.base == 0x06004000 and body.f.entry in (0x06012206, 0x0605EE9A):
            setup.append("    bool count_cycles = terra_timing::combat_active && !c.cpu;")
        else:
            setup.append("    const bool count_cycles = terra_timing::combat_active && !c.cpu;")
    lines[1:1] = setup
    body.locations = [(pc, i + len(setup), kind) for pc, i, kind in body.locations]
