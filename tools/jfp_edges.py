"""Static transfer sites in the mapped Win32 retail functions, not a runtime call graph.

Walk fallthrough and direct branches only, assuming calls return. The map gives a
byte count, not body ranges: spend it on reachable instructions, never crossing
another entry or the file-backed executable section. This misses detached blocks,
exception paths and switch targets. A jump to an entry may be a tail call or a
thunk; do not collapse either. Indirect transfers do not imply virtual dispatch.
"""
from bisect import bisect_left
from struct import unpack_from

from capstone import Cs, CS_ARCH_X86, CS_MODE_32


def edges(image, functions, branch_entries=None):
    """Yield owner RVA, site RVA, kind, target RVA or None, import symbol or ''.

    *_iat targets are slot RVAs, not callee addresses. *_unmapped preserves a
    direct destination without a matching entry outside the local branch walk.
    """
    base = image.OPTIONAL_HEADER.ImageBase
    imports = {}
    for table in ('DIRECTORY_ENTRY_IMPORT', 'DIRECTORY_ENTRY_DELAY_IMPORT'):
        for entry in getattr(image, table, ()):
            dll = entry.dll.decode('ascii')
            for item in entry.imports:
                name = item.name.decode('ascii') if item.name else f'#{item.ordinal}'
                imports[item.address] = f'{dll}!{name}'

    decoder = Cs(CS_ARCH_X86, CS_MODE_32)
    entries = sorted(functions)
    for section in image.sections:
        if not section.IMAGE_SCN_MEM_EXECUTE:
            continue
        start = section.VirtualAddress
        code = section.get_data(length=min(section.Misc_VirtualSize, section.SizeOfRawData))
        end = start + len(code)
        for i in range(bisect_left(entries, start), bisect_left(entries, end)):
            owner = entries[i]
            limit = min(end, entries[i + 1]) if i + 1 < len(entries) else end
            count = int(functions[owner]['size'])
            for site, kind, target in _walk(decoder, code, base, start, owner, limit, count, branch_entries):
                if target is not None:
                    if target not in functions:
                        kind += '_unmapped'
                    yield owner, site, kind, target, ''
                    continue
                # Only unprefixed FF 15 / FF 25 identify an absolute slot here.
                offset = site - start
                if code.startswith((b'\xff\x15', b'\xff\x25'), offset):
                    slot = unpack_from('<I', code, offset + 2)[0]
                    if slot in imports:
                        yield owner, site, kind + '_iat', slot - base, imports[slot]
                        continue
                yield owner, site, kind + '_indirect', None, ''


def _walk(decoder, code, base, start, owner, limit, remaining, branch_entries=None):
    pending = [owner]
    seen = set()
    while pending and remaining:
        pos = pending.pop()
        if pos in seen:
            continue
        # Capstone decodes the whole slice eagerly. Bound speculative work
        # even for large functions with many short basic blocks.
        end = min(limit, pos + remaining)
        stop = min(end, pos + 128)
        block = code[pos - start:stop - start]
        resume = pos
        for va, size, op, operand in decoder.disasm_lite(block, base + pos):
            site = va - base
            if site in seen:
                break
            seen.add(site)
            remaining -= size
            resume = site + size
            if ' ' in op:
                op = op.rsplit(' ', 1)[-1]  # e.g. rep ret
            if op in ('ret', 'retf', 'iret', 'iretd', 'int3', 'ud2', 'hlt', 'ljmp', 'lcall'):
                break
            if op == 'call':
                kind = 'call'
            elif op == 'jmp':
                kind = 'jump'
            elif op.startswith(('j', 'loop')):
                kind = 'conditional'
            else:
                continue

            # Capstone's Intel syntax prints near relative operands as absolute VAs.
            target = int(operand, 0) - base if operand[0].isdigit() else None
            if op != 'call' and target is not None and owner <= target < limit:
                # Some MSVC registration prologues start only on a taken path.
                if branch_entries is not None and code.startswith(b'\x6a\xff\x68', target - start):
                    branch_entries.setdefault(owner, set()).add(target)
                if target not in seen:
                    pending.append(target)
            else:
                yield site, kind, target
            if op == 'jmp':
                break
        else:
            # Resume on a window split, never skip bytes after a decode failure.
            if stop < end and resume > pos:
                pending.append(resume)
