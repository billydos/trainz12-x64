"""JFP2.3: Win32 static RTTI and entry adjustments, not live layout or dispatch.

RTTI keys are the complete decorated type plus COL offset. Export labels are a
separate view, including tables with no detected COL. Neither labels nor slot
observations count distinct bodies. Compare ordered flattened base arrays, not
pointer identity or the optional nested hierarchy links. All addresses are RVAs.
"""
from collections import Counter
import csv
from functools import cache, partial
from struct import calcsize, unpack_from

from compare_vtables import PE
from jfp_dispatch import _tables
from jfp_inventory import BUILD, DATA, LAB, MODULES, RETAIL, digest, require, rows

OUT = LAB.parent / 'jfp2'
HEADER = 'type offset cdOffset chd_signature chd_attributes base_count'.split()
BASE = 'type contained mdisp pdisp vdisp attributes'.split()
TABLE = ['table', 'slots', 'col', 'chd', *HEADER]
ENTRY = 'target operand fixed_term tail bytes'.split()


def raw(pe, rva):
    for _, size, va, length, start in pe.secs:
        if va <= rva < va + min(size, length):
            return start + rva - va, start + min(size, length)
    raise ValueError(f'No file data at RVA {rva:#x}')


def read(pe, va, fmt):
    pos, end = raw(pe, va - pe.base)
    require(pos + calcsize(fmt) <= end, f'Truncated descriptor at {va:#x}')
    return unpack_from(fmt, pe.d, pos)


def type_name(pe, va):
    pos, end = raw(pe, va + 8 - pe.base)
    stop = pe.d.find(b'\0', pos, end)
    require(stop > pos and pe.d.startswith(b'.?A', pos), f'Invalid TypeDescriptor at {va:#x}')
    return pe.d[pos:stop].decode('latin1')


def hierarchy(pe, module, side, table, label, bases_out):
    col, = read(pe, pe.base + table - 4, '<I')
    signature, offset, cd, td, chd = read(pe, col, '<IIIII')
    name = type_name(pe, td)
    require(signature == 0 and label == f'{name}@{offset:x}', (label, hex(table)))
    sig, attrs, count, array = read(pe, chd, '<IIII')
    require(0 < count <= len(pe.d) // 4, (label, count))
    bases = []
    for index, bcd in enumerate(read(pe, array, f'<{count}I')):
        desc, contained, m, p, v, flags = read(pe, bcd, '<IIiiiI')
        base = (type_name(pe, desc), contained, m, p, v, hex(flags))
        bases.append(base)
        bases_out.writerow((module, side, hex(table), label, index, hex(bcd - pe.base), *base))
    require(bases[0][0] == name, f'Unexpected root for {label}')
    return (hex(col - pe.base), hex(chd - pe.base), name, offset, cd, sig, hex(attrs), count), bases


def changes(left, right):
    # Pointer RVAs are evidence, not fields of the comparison.
    a, b = left[0][2:], right[0][2:]
    result = [field for field, x, y in zip(HEADER, a, b) if x != y]
    for index, (old, new) in enumerate(zip(left[1], right[1])):
        result.extend(f'{index}.{field}' for field, x, y in zip(BASE, old, new) if x != y)
    return ','.join(result)


def adjustor(pe, target):
    """Only a contiguous adjustment followed by an immediate or known IAT jump.

    Report the operand actually modified; [esp+4] need not be this. A subtract
    through [ecx-4] adds a runtime term, never a known total displacement.
    """
    pos, end = raw(pe, target)
    if pe.d[pos] not in (0x8b, 0x2b, 0x81, 0x83, 0x8d):
        return None
    code = pe.d[pos:min(end, pos + 24)]
    stack = code.startswith(b'\x8b\x4c\x24\x04')  # mov ecx,[esp+4]
    operand = '[esp+4]' if stack else 'ecx'
    i = 4 if stack else 0
    dynamic = code.startswith(b'\x2b\x49\xfc', i)
    if dynamic:
        i += 3
    delta = 0
    if code.startswith((b'\x83', b'\x81', b'\x8d'), i):
        op = code[i:i + 2]
        if op in (b'\x83\x44', b'\x83\x6c', b'\x81\x44', b'\x81\x6c'):
            if stack or dynamic or code[i + 2:i + 4] != b'\x24\x04':
                return None
            operand = '[esp+4]'
            i += 2
        elif op not in (b'\x83\xc1', b'\x83\xe9', b'\x81\xc1', b'\x81\xe9', b'\x8d\x49', b'\x8d\x89'):
            return None
        width = 1 if op[0] == 0x83 or op == b'\x8d\x49' else 4
        i += 2 + width
        delta = int.from_bytes(code[i - width:i], 'little', signed=True)
        if op[1] in (0xe9, 0x6c):
            delta = -delta
    elif not dynamic:
        return None
    if stack:
        if not code.startswith(b'\x89\x4c\x24\x04', i):
            return None
        i += 4
    if dynamic:
        operand += '-[value-4]'
    if code.startswith(b'\xff\x25', i) and len(code) >= i + 6:
        slot, = unpack_from('<I', code, i + 2)
        if slot not in pe.imports:
            return None
        tail = f'iat:{slot - pe.base:#x}'
        i += 6
    elif code.startswith((b'\xe9', b'\xeb'), i):
        width = 4 if code[i] == 0xe9 else 1
        i += 1 + width
        dest = target + i + int.from_bytes(code[i - width:i], 'little', signed=True)
        if len(code) < i or not pe.is_code(dest):
            return None
        tail = hex(dest)
    else:
        return None
    return operand, delta, tail, code[:i].hex()


def adjustment(left, right):
    if not left or not right:
        return 'retail-only' if left else 'local-only' if right else 'unobserved'
    if left[0] != right[0]:
        return 'different-operand'
    kind = 'dynamic-form' if left[0].endswith('-[value-4]') else 'fixed'
    return kind + ('-equal' if left[1] == right[1] else '-different')


def evidence(module, side, path, sha, bases_out):
    require(digest(path) == sha, path)
    pe = PE(path)
    tables = _tables(pe)
    trees = {rva: hierarchy(pe, module, side, rva, label, bases_out)
             for label, entries in tables.items() if label.startswith('.?A')
             for rva, _, _ in entries}
    return tables, trees, cache(partial(adjustor, pe))


def table_fields(table, tree):
    if not table:
        return ('',) * len(TABLE)
    return (hex(table[0]), len(table[1]), *(tree[0] if tree else ('',) * (len(TABLE) - 2)))


def entry_fields(target, thunk):
    return (hex(target), *(thunk or ('',) * (len(ENTRY) - 1)))


def scan(module, original, rebuilt, tables_out, bases_out, slots_out, counts):
    dll = module + '.dll'
    old, trees, retail_thunk = evidence(module, 'retail', RETAIL / dll, original, bases_out)
    new, peers, local_thunk = evidence(module, 'local', BUILD / dll, rebuilt, bases_out)
    for label in sorted(old.keys() | new.keys()):
        kind = 'rtti' if label.startswith('.?A') else 'export'
        a, b = old.get(label, ()), new.get(label, ())
        duplicate = len(a) > 1 or len(b) > 1
        if duplicate:
            pairs = [(t, None) for t in a] + [(None, t) for t in b]
        else:
            pairs = [(a[0] if a else None, b[0] if b else None)]
        for left, right in pairs:
            x, y = left and trees.get(left[0]), right and peers.get(right[0])
            diff = ''
            if duplicate:
                result = 'duplicate-label'
            elif not left or not right:
                result = 'retail-only' if left else 'local-only'
            elif not x or not y:
                result = 'no-local-col' if x else 'no-retail-col' if y else 'no-col'
            else:
                diff = changes(x, y)
                result = 'different' if diff else 'equal'
            tables_out.writerow((module, kind, label, result, diff, len(a), len(b),
                                 *table_fields(left, x), *table_fields(right, y)))
            if left and right:
                for index, (r, s) in enumerate(zip(left[1], right[1])):
                    u, v = retail_thunk(r), local_thunk(s)
                    status = adjustment(u, v)
                    counts['slots'][status] += 1
                    slots_out.writerow((module, kind, label, index, status, *entry_fields(r, u), *entry_fields(s, v)))
        counts[kind][result] += 1


def writer(stream, fields, paired=()):
    out = csv.writer(stream, delimiter='\t', lineterminator='\n')
    out.writerow(fields.split() + [f'{side}_{key}' for side in ('retail', 'local') for key in paired])
    return out


def main():
    originals = {row['path']: row['sha256'] for row in rows(DATA / 'originals.tsv')}
    builds = {row['module']: row['dll_sha256'] for row in rows(LAB / 'scans/abi.tsv')}
    counts = {key: Counter() for key in ('rtti', 'export', 'slots')}
    OUT.mkdir(exist_ok=True)
    with ((OUT / 'rtti.tsv').open('w', encoding='utf-8', newline='') as tables,
          (OUT / 'rtti-bases.tsv').open('w', encoding='utf-8', newline='') as bases,
          (OUT / 'adjustors.tsv').open('w', encoding='utf-8', newline='') as slots):
        tables_out = writer(tables, 'module kind label result differences retail_count local_count', TABLE)
        bases_out = writer(bases, 'module side table label index bcd ' + ' '.join(BASE))
        slots_out = writer(slots, 'module kind label index result', ENTRY)
        for module in sorted(MODULES):
            scan(module, originals[f'bin/{module}.dll'], builds[module], tables_out, bases_out, slots_out, counts)
    for kind, results in counts.items():
        print(kind, results.total(), dict(results))


if __name__ == '__main__':
    main()
