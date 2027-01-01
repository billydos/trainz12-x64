"""JFP2.1: python -B tools/jfp_signatures.py [module_7c] after jfp_map.py.

One row per executable export, not per body. Declarations are ABI hints, not
observed register usage. Compare reachable near-RET immediates (decimal bytes),
not net ESP changes. Follow both conditional edges and direct tails in file-backed
code; assume calls return, omit EH, stop on indirect jumps, traps and limits.
A matching immediate cannot verify argument order, return precision or ownership.
"""
from collections import Counter, defaultdict
import ctypes
import re
import sys
from typing import NamedTuple

from capstone import Cs, CS_ARCH_X86, CS_MODE_32
import pefile

from jfp_inventory import BUILD, DATA, LAB, MODULES, RETAIL, digest, require, rows
from jfp_map import OUT as JFP1, write

OUT = LAB.parent / 'jfp2'
LIMIT = 4096  # distinct instruction starts per exported RVA
CONVENTION = re.compile(r'__(cdecl|thiscall|stdcall|fastcall|vectorcall) ')
SCALAR = re.compile(r'(?:(?:un)?signed )?(bool|char|short|int|long|__int64|wchar_t|float|double|long double)$')
STACK_LOAD = {f'eax, dword ptr [esp + {n}]': n for n in (4, 8)}


class Signature(NamedTuple):
    scope: str
    owner: str
    convention: str
    return_type: str
    return_kind: str
    explicit_bytes: int | None

    @property
    def this_hint(self):
        if self.scope in ('free', 'static'):
            return ''
        if self.convention in ('thiscall', 'fastcall'):
            return 'ecx'
        return 'esp+4' if self.convention in ('cdecl', 'stdcall') else 'unknown'

    @property
    def buffer_if_present(self):
        if self.return_kind != 'udt-value':
            return ''
        if self.convention not in ('thiscall', 'cdecl', 'stdcall'):
            return 'unknown'
        return 'esp+8' if self.this_hint == 'esp+4' else 'esp+4'


def alias_declaration(symbol):
    # The TSV describes the public name, not a private .def adapter's signature.
    if not symbol.startswith('?'):
        return ''
    buf = ctypes.create_string_buffer(8192)
    n = ctypes.windll.dbghelp.UnDecorateSymbolName(symbol.encode('ascii'), buf, len(buf), 0x800)
    return buf.value.decode('ascii').strip() if 0 < n < len(buf) - 1 else ''


def kind(t):
    t = re.sub(r'\b(?:const|volatile)\b', '', t).strip()
    if t.endswith('&'):
        return 'reference'
    if t.endswith('*') or re.search(r'\(__\w+\*\)', t):
        return 'pointer'
    if t.startswith(('struct ', 'class ', 'union ')):
        return 'udt-value'
    if t.startswith('enum '):
        return 'enum'
    if t in ('float', 'double', 'long double'):
        return 'x87-' + t
    if t.endswith('__int64'):
        return 'integer64'
    if SCALAR.fullmatch(t):
        return 'integer'
    return 'void' if t == 'void' else 'unknown'


def arg_bytes(args):
    # Only ordinary explicit arguments. Never size a by-value aggregate, a
    # member pointer, a vararg list or an unrecognised declarator by counting commas.
    if args == 'void':
        return 0
    size = depth = start = 0
    for i, char in enumerate(args + ','):
        if char in '<(':
            depth += 1
        elif char in '>)':
            depth -= 1
        elif char == ',' and depth == 0:
            arg = args[start:i].strip()
            k = kind(arg)
            if '::*' in arg or k in ('udt-value', 'void', 'unknown'):
                return None
            size += 8 if k in ('integer64', 'x87-double', 'x87-long double') else 4
            start = i + 1
    return size if depth == 0 else None


def signature(text, role=''):
    match = CONVENTION.search(text)
    if not match:
        return Signature('unknown', '', 'unknown', '', 'unknown', None)
    prefix = text[:match.start()]
    access = re.match(r'(public|protected|private): (static |virtual )?', prefix)
    scope = 'free'
    if access:
        scope = {'static ': 'static', 'virtual ': 'virtual', None: 'member'}[access[2]]
        prefix = prefix[access.end():]
    # operator() and conversion operators have non-ordinary return spelling.
    name, _, tail = text[match.end():].replace('operator()', 'operator[]').partition('(')
    owner, _, method = name.partition('::operator ')
    if method and not prefix.strip():  # not operator new/delete
        prefix = method
    else:
        owner = name.rpartition('::')[0]
    if scope == 'free':
        owner = ''
    result = prefix.strip()
    if re.search(r'\(__\w+\*$', result):  # function-pointer result
        result += ')'
        tail = tail.partition(')(')[0]
    category = role if not result and role in ('constructor', 'destructor') else kind(result)
    args, sep, _ = tail.rpartition(')')
    return Signature(scope, owner, match[1], result, category, arg_bytes(args) if sep else None)


def walk(decoder, code, base, start, entry, exports, imports):
    pending = [entry]
    seen, returns, gaps, jumps = set(), {}, [], []
    # Two narrow machine witnesses, not data-flow proofs for arbitrary bodies:
    # x87 op immediately before a RET; simple leaf load of a stack pointer into
    # EAX, store through it, and RET with EAX unchanged and no stack adjustment.
    x87 = leaf = ''
    load = store = ''
    straight = True
    while pending:
        pos = pending.pop()
        if pos in seen:
            continue
        if not start <= pos < start + len(code):
            gaps.append(f'outside-section@{pos:#x}')
            continue
        resume = pos
        prev = ''
        offset = pos - start
        for va, size, op, operand in decoder.disasm_lite(code[offset:offset + 128], base + pos):
            site = va - base
            if site in seen:
                break
            if len(seen) == LIMIT:
                gaps.append(f'limit@{site:#x}')
                pending.clear()
                break
            if site != pos and site in exports:
                gaps.append(f'fallthrough-export@{site:#x}')
                break
            seen.add(site)
            resume = site + size
            op = op.rsplit(' ', 1)[-1]
            if op == 'ret':
                returns[site] = int(operand or '0', 0)
                if prev and not x87:
                    x87 = prev
                if straight and store:
                    leaf = load + '->' + store + f'->ret@{site:#x}'
                break
            prev = f'{site:#x}:{op} {operand}'.rstrip() if op.startswith('f') else ''
            if straight:
                dest = operand.partition(',')[0]
                if op == 'mov' and operand in STACK_LOAD:
                    load, store = f'esp+{STACK_LOAD[operand]}@{site:#x}', ''
                elif op not in ('mov', 'movss', 'movsd', 'movups', 'movq', 'fld', 'fstp') or dest in ('eax', 'ax', 'al', 'ah', 'esp', 'sp'):
                    straight = False
                elif load and '[eax]' in dest and not store and op != 'fld':
                    store = f'{op}@{site:#x}'
            if op in ('retf', 'iret', 'iretd', 'int', 'int3', 'ud2', 'hlt', 'ljmp', 'lcall'):
                gaps.append(f'{op}@{site:#x}')
                break
            if op.startswith(('j', 'loop')):
                if not operand[0].isdigit():
                    slot = imports.get(operand)
                    gaps.append(f'iat@{site:#x}->{slot}' if slot else f'indirect@{site:#x}:{operand}')
                    break
                target = int(operand, 0) - base
                pending.append(target)
                if op == 'jmp' or site == entry or target in exports:
                    jumps.append(f'{op}@{site:#x}->{target:#x}')
                if op == 'jmp':
                    break
        else:
            if resume == pos:
                gaps.append(f'undecodable@{pos:#x}')
            elif resume in exports:
                gaps.append(f'fallthrough-export@{resume:#x}')
            else:
                pending.append(resume)
    values = set(returns.values())
    if len(values) != 1:
        gaps.append('multiple-pops' if values else 'no-ret')
    pop = None if gaps else next(iter(values))
    sites = ' '.join(f'{r:#x}:{n}' for r, n in sorted(returns.items()))
    return pop, sites, ' | '.join(gaps), ' '.join(jumps), x87, leaf


def scan(path, records, side, expected_hash):
    require(digest(path) == expected_hash, path)
    decoder = Cs(CS_ARCH_X86, CS_MODE_32)
    with pefile.PE(str(path), fast_load=True) as image:
        image.parse_data_directories(directories=[0, 1, 13])
        base = image.OPTIONAL_HEADER.ImageBase
        imports = {}
        for table in ('DIRECTORY_ENTRY_IMPORT', 'DIRECTORY_ENTRY_DELAY_IMPORT'):
            for entry in getattr(image, table, ()):
                dll = entry.dll.decode('ascii')
                for item in entry.imports:
                    name = item.name.decode('ascii') if item.name else f'#{item.ordinal}'
                    imports[f'dword ptr [{item.address:#x}]'] = f'{item.address - base:#x}:{dll}!{name}'
        exports = {(s.ordinal, s.name.decode('ascii')): s.address for s in image.DIRECTORY_ENTRY_EXPORT.symbols}
        require(image.FILE_HEADER.Machine == 0x14c and len(records) == len(exports), path)
        starts = set()
        for row in records:
            rva = exports.pop((int(row['ordinal']), row['name']))
            require(rva == int(row[side], 16), (path, row['name']))
            if image.get_section_by_rva(rva).IMAGE_SCN_MEM_EXECUTE:
                starts.add(rva)
        result = {}
        for sec in image.sections:
            if not sec.IMAGE_SCN_MEM_EXECUTE:
                continue
            start = sec.VirtualAddress
            code = sec.get_data(length=min(sec.Misc_VirtualSize, sec.SizeOfRawData))
            for entry in sorted(starts):
                if start <= entry < start + len(code):
                    result[entry] = walk(decoder, code, base, start, entry, starts, imports)
        require(starts == result.keys(), path)
        return result


def grade(sig, evidence):
    scope, _, cc, _, result, size = sig
    member = scope in ('member', 'virtual')
    pop, _, _, _, _, leaf = evidence
    if pop is None:
        return 'unknown-pop'
    if cc == 'cdecl':
        if pop:
            return 'unexpected-pop'
        if result == 'udt-value':
            return 'buffer-store' if leaf.startswith(sig.buffer_if_present + '@') else 'caller-pop-candidate'
        return 'caller-pop'
    if cc not in ('thiscall', 'stdcall') or size is None:
        return 'unknown-size'
    extra = pop - size - (4 if member and cc == 'stdcall' else 0)
    if result == 'udt-value':
        if extra == 4:
            return 'buffer-word-candidate'
        if not extra:
            return 'no-extra-word'
    if result == 'constructor' and extra == 4:
        return 'ctor-extra-word'
    return 'unexpected-pop' if extra else 'explicit-pop'


def analyze(module, retail_hash, abi, counts):
    records = list(rows(JFP1 / module / 'exports.tsv'))
    signatures = {r['mangled']: r for r in rows(LAB / 'exports' / (module + '.tsv'))}
    retail = scan(RETAIL / (module + '.dll'), records, 'retail', retail_hash)
    local = scan(BUILD / (module + '.dll'), records, 'local', abi['dll_sha256'])
    require(digest(BUILD / (module + '.map')) == abi['link_map_sha256'], module)
    merged = defaultdict(set)
    for r in records:
        merged[r['local']].add(r['retail'])
    for r in records:
        name, symbol = r['name'], r['map_symbol']
        orig, new = int(r['retail'], 16), int(r['local'], 16)
        decl = signatures.pop(name)
        require(decl['ordinal'] == r['ordinal'] and int(decl['rva'], 16) == orig and
                (orig in retail) == (new in local), (module, name))
        if orig not in retail:
            continue
        text = decl['demangled'].strip()
        sig = signature(text, r['role'])
        a, b = retail[orig], local[new]
        comparison = 'unknown' if None in (a[0], b[0]) else 'same-pop' if a[0] == b[0] else 'different-pop'
        ga, gb = grade(sig, a), grade(sig, b)
        flags = []
        alias = ''
        alias_cc = alias_return = ''
        if symbol not in (name, '_' + name):
            flags.append('alias')
            alias = alias_declaration(symbol)
            adapter = signature(alias)
            alias_cc, alias_return = adapter.convention, adapter.return_kind
            if 'unknown' in (alias_cc, alias_return, sig.convention, sig.return_kind):
                flags.append('alias-unknown')
            else:
                if adapter.this_hint != sig.this_hint:
                    flags.append('alias-this')
                if alias_cc != sig.convention:
                    flags.append('alias-convention')
                if adapter.return_type != sig.return_type:
                    flags.append('alias-return')
        if int(r['local_targets']) > 1:
            flags.append('split')
        if len(merged[r['local']]) > 1:
            flags.append('merge')
        if 'unknown' in (sig.convention, sig.return_kind):
            flags.append('unknown-signature')
        if 'unexpected-pop' in (ga, gb):
            flags.append('unexpected-pop')
        counts.update([comparison, 'return:' + sig.return_kind, *flags])
        yield (module, r['ordinal'], name, r['role'], r['retail'], r['local'], r['retail_names'], r['local_names'],
               r['local_targets'], len(merged[r['local']]), symbol, r['source'], text, *sig,
               sig.this_hint, sig.buffer_if_present, alias, alias_cc, alias_return, comparison,
               ' '.join(flags), ga, gb, *a, *b)
    require(not signatures, module)


def main():
    modules = sys.argv[1:] or sorted(MODULES)
    require(len(sys.argv) <= 2 and set(modules) <= MODULES, __doc__)
    hashes = {r['path']: r['sha256'] for r in rows(DATA / 'originals.tsv')}
    abi = {r['module']: r for r in rows(LAB / 'scans/abi.tsv')}
    OUT.mkdir(exist_ok=True, parents=True)
    path = OUT / (f'{modules[0]}.signatures.tsv' if len(modules) == 1 else 'signatures.tsv')
    counts = Counter()
    fields = ('module ordinal name role retail local retail_names local_names local_targets retail_targets '
              'map_symbol source declaration scope owner convention return_type return_kind explicit_bytes '
              'this_hint buffer_if_present alias_declaration alias_convention alias_return comparison flags retail_grade local_grade')
    evidence = ' '.join(f'{side}_{key}' for side in ('retail', 'local')
                        for key in ('pop', 'returns', 'gaps', 'jumps', 'x87_before_ret', 'leaf_store'))
    write(path, fields + ' ' + evidence, (row for m in modules for row in analyze(m, hashes[f'bin/{m}.dll'], abi[m], counts)))
    print(path, dict(counts))


if __name__ == '__main__':
    main()
