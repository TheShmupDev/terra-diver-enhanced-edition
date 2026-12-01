"""Emit data-cache timing for Rev A's unrolled sprite decoder."""
import re


def sprite_issue(instructions):
    code = []
    delay_fetch = None
    for ins in instructions:
        if ins.op in ('rts', 'bra', 'braf'):
            if ins.op == 'rts':
                target = 'c.pr'
            elif ins.op == 'braf':
                target = f'(0x{ins.pc + 4:08X}u + c.r[{ins.n}])'
            else:
                target = f'0x{ins.target:08X}u'
            code.extend(['++clock.issue;', f'clock.fetch({target}, true);'])
            delay_fetch = f'{target} + 2'
            continue
        code.append(f'clock.fetch({delay_fetch or f"0x{ins.pc + 4:08X}u"});')
        if ins.op in ('mov.b', 'mov.w', 'mov.l'):
            width = {'b': 1, 'w': 2, 'l': 4}[ins.op[-1]]
            if ins.target is not None:
                code.append(f'clock.access(0x{ins.target:08X}u, {width}, false, {ins.n});')
            elif ins.fmt.split()[1].startswith('@'):
                code.append(f'clock.access(c.r[{ins.m}], {width}, false, {ins.n});')
            else:
                offset = f' + {ins.disp}' if ins.disp else ''
                code.append(f'clock.access(c.r[{ins.n}]{offset}, {width}, true);')
        elif ins.op in ('bt', 'bf'):
            condition = 'c.t' if ins.op == 'bt' else '!c.t'
            code.append(f'if ({condition}) {{ clock.fetch(0x{ins.target:08X}u, true); '
                        f'clock.fetch(0x{ins.target + 2:08X}u); }}')
        else:
            reads = {int(reg) for reg in re.findall(r'\br(\d+)\b', ins.text)}
            if reads:
                code.append(f'clock.wait_registers({sum(1 << reg for reg in reads)});')
    return ' '.join(code)
