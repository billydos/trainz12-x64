"""Retail x86 lifetime evidence. All addresses, including evidence sites, are RVAs.

Parent sets are C++ EH registrations, not call edges. A shared FuncInfo can
belong to several functions; a map label alone never establishes a parent.
"""
from collections import defaultdict
import re
from struct import calcsize, iter_unpack, unpack_from

from capstone import Cs, CS_ARCH_X86, CS_MODE_32


# Optional frame/alignment, push -1, push handler, mov eax, fs:[0], push eax.
_FRAME = re.compile(rb'(?:\x55(?:\x8b\xec(?:\x83\xe4.)?|\x8d\xac\x24....\x81\xec....|\x8d\x6c\x24.\x83\xec.))?'
                    rb'\x6a\xff\x68(....)\x64\xa1\0\0\0\0\x50', re.S)
_INIT = re.compile(rb'\x68(....)\x68(....)(?:\xc7\x05........)?\xe8', re.S)
_DELETE = re.compile(rb'\xf6(?:\xc3|\x44\x24.)\x01.{0,12}?\x74.(?:\x85.\x74.)?'
                     rb'[\x50-\x57](\xe8....|\xff\x15....)\x83\xc4\x04', re.S)
_EH = {'Unwind': 'eh_unwind', 'Catch': 'eh_catch', 'Catch_All': 'eh_catch_all'}
_NAMES = {
    "`vbase_destructor'": 'vbase_destructor',
    "`scalar_deleting_destructor'": 'scalar_deleting_destructor',
    "`vector_deleting_destructor'": 'vector_deleting_destructor',
    "`default_constructor_closure'": 'constructor_closure',
    "`eh_vector_constructor_iterator'": 'array_constructor',
    "`eh_vector_copy_constructor_iterator'": 'array_copy_constructor',
    "`eh_vector_destructor_iterator'": 'array_destructor',
    '__ArrayUnwind': 'array_unwind', '__SEH_prolog4': 'seh_prologue', '__SEH_epilog4': 'seh_epilogue',
    '__CRT_INIT@12': 'crt_init_teardown', '___DllMainCRTStartup': 'crt_startup',
    '_DllMain@12': 'dll_main', '___security_init_cookie': 'cookie_initializer',
    '_atexit': 'teardown_registration', '__onexit': 'teardown_registration',
}


def _named(row):
    name, scope = row['name'], row['namespace']
    special = name.removeprefix('FID_conflict:')
    if special in _NAMES:
        return _NAMES[special]
    if scope != 'Global' and (scope == name or scope.endswith('::' + name)):
        return 'constructor'
    if name.startswith('~') and (scope == name[1:] or scope.endswith('::' + name[1:])):
        return 'destructor'
    if scope == 'Jet::Thread':
        return {'Start': 'thread_entry', 'SafeStart': 'thread_start', 'Terminate': 'thread_teardown',
                'GlobalInit': 'thread_initializer'}.get(name)


def _records(image, va, count, fmt):
    length = calcsize(fmt) * count
    rva = va - image.OPTIONAL_HEADER.ImageBase
    section = image.get_section_by_rva(rva) if count else None
    if section and rva + length <= section.VirtualAddress + section.SizeOfRawData:
        data = image.get_data(rva, length)
        if len(data) == length:
            yield from iter_unpack(fmt, data)


def _handlers(image, info):
    base = image.OPTIONAL_HEADER.ImageBase
    data = image.get_data(info, 36)
    if len(data) != 36:
        return
    magic, states, unwind, tries, table = unpack_from('<5I', data)
    if magic != 0x19930522:
        return
    for _, action in _records(image, unwind, states, '<iI'):
        if action:
            yield action - base, 'eh_unwind'
    for _, _, _, count, handlers in _records(image, table, tries, '<iiiII'):
        for _, type_info, _, action in _records(image, handlers, count, '<IIiI'):
            yield action - base, 'eh_catch' if type_info else 'eh_catch_all'


def lifetime(image, functions, branch_entries):
    """Return RVA -> (role, EH parent RVAs, evidence), including unmapped callbacks."""
    base = image.OPTIONAL_HEADER.ImageBase
    iat = {i.address: i.name.decode('ascii') for d in image.DIRECTORY_ENTRY_IMPORT for i in d.imports if i.name}
    relocated = {x.rva for block in getattr(image, 'DIRECTORY_ENTRY_BASERELOC', ()) for x in block.entries if x.type == 3}
    decoder = Cs(CS_ARCH_X86, CS_MODE_32)
    result = {}
    entries = sorted(functions)
    frames = defaultdict(set)
    for rva, row in functions.items():
        if row['thunk'] == 'true':
            continue
        label, sep, _ = row['name'].partition('@')
        if sep and label in _EH:
            result[rva] = _EH[label], (), 'candidate: map label; unknown parent'
        elif role := _named(row):
            result[rva] = role, (), 'candidate: map name ' + row['name']

    for section in image.sections:
        if not section.IMAGE_SCN_MEM_EXECUTE:
            continue
        start = section.VirtualAddress
        code = section.get_data(length=min(section.Misc_VirtualSize, section.SizeOfRawData))
        end = start + len(code)

        def target(offset):
            # Resolve a direct transfer, a single import thunk or an IAT call/jump.
            if code[offset] in (0xe8, 0xe9):
                offset += 5 + unpack_from('<i', code, offset + 1)[0]
                if not 0 <= offset < len(code):
                    return None
                if not code.startswith(b'\xff\x25', offset):
                    row = functions.get(start + offset)
                    if row and row['namespace'] == 'Global':
                        return row['name']
                    return f"{row['namespace']}::{row['name']}" if row else None
            if code.startswith((b'\xff\x15', b'\xff\x25'), offset) and offset + 6 <= len(code):
                return iat.get(unpack_from('<I', code, offset + 2)[0])

        def frame_info(stub):
            # Walk cookie checks up to mov eax, FuncInfo; jmp __CxxFrameHandler3.
            if not 0 <= stub < len(code):
                return
            for pc, size, op, _ in decoder.disasm_lite(code[stub:stub + 64], stub):
                if op not in ('mov', 'lea', 'xor', 'call', 'add'):
                    break
                if code[pc] == 0xb8 and code.startswith(b'\xe9', pc + size) and pc + 10 <= len(code):
                    if start + pc + 1 in relocated and target(pc + size) == '__CxxFrameHandler3':
                        return unpack_from('<I', code, pc + 1)[0] - base
                    break

        entry = image.OPTIONAL_HEADER.AddressOfEntryPoint
        if start <= entry < end:
            result[entry] = 'dll_entry', (), 'verified: PE AddressOfEntryPoint'
        tls = image.OPTIONAL_HEADER.DATA_DIRECTORY[9]
        if tls.VirtualAddress and tls.Size >= 24:
            slot = image.get_dword_at_rva(tls.VirtualAddress + 12) - base
            while slot in relocated:
                addr = image.get_dword_at_rva(slot) - base
                if start <= addr < end:
                    result[addr] = 'tls_callback', (), f'verified: PE TLS callback slot {slot:x}'
                slot += 4

        for idx, owner in enumerate(entries):
            if not start <= owner < end:
                continue
            pos = owner - start
            limit = entries[idx + 1] if idx + 1 < len(entries) else end
            stop = min(limit, owner + int(functions[owner]['size']), owner + 192) - start
            for pc in (owner, *branch_entries.get(owner, ())):
                frame = _FRAME.match(code, pc - start, limit - start)
                if frame and start + frame.start(1) in relocated:
                    stub = unpack_from('<I', frame[1])[0] - base - start
                    info = frame_info(stub)
                    if info is not None:
                        frames[info].add(owner)
            if functions[owner]['thunk'] == 'true' or code.find(b'\xc2\x04\x00', pos, stop) < 0:
                continue
            match = _DELETE.search(code, pos, stop)
            if match and target(match.start(1)) in ('?Delete@Alloc@Jet@@SAXPAX@Z', 'Jet::Alloc::Delete', 'free'):
                vector = code.startswith(b'\x53\x8a\x5c\x24\x08\xf6\xc3\x02', pos)
                role = 'vector_deleting_destructor' if vector else 'deleting_destructor'
                result[owner] = role, (), f'candidate: flag-gated delete at {start + match.start(1):x}; ret 4'

        for m in _INIT.finditer(code):
            call = m.end() - 1
            if call + 5 > len(code) or target(call) not in ('_initterm', '_initterm_e'):
                continue
            if start + m.start(1) not in relocated or start + m.start(2) not in relocated:
                continue
            hi, lo = (unpack_from('<I', p)[0] - base for p in m.groups())
            if 0 < lo < hi < image.OPTIONAL_HEADER.SizeOfImage and (hi - lo) % 4 == 0:
                for slot in range(lo, hi, 4):
                    if slot in relocated:
                        addr = image.get_dword_at_rva(slot) - base
                        if start <= addr < end:
                            result[addr] = 'static_initializer', (), f'verified: CRT range at {start + call:x}; slot {slot:x}'

        for slot in sorted(relocated):
            off = slot - start
            if not 4 <= off <= len(code) - 4:
                continue
            if code[off - 1] != 0x68 and not code.startswith(b'\xc7\x04\x24', off - 3):
                continue
            addr = unpack_from('<I', code, off)[0] - base
            if not start <= addr < end:
                continue
            # Immediate callback argument. Allow only intervening stores and known stack pushes.
            depth = 0
            for pc, _, op, args in decoder.disasm_lite(code[off + 4:off + 68], off + 4):
                if op == 'push':
                    depth += 1
                elif op == 'mov' and 'esp' not in args:
                    continue
                elif op == 'call':
                    name = target(pc)
                    if depth == 0 and name in ('_atexit', '__onexit'):
                        result[addr] = 'static_teardown', (), f'candidate: {name} argument at {start + pc:x}'
                    elif depth == 2 and name in ('CreateThread', '_beginthreadex'):
                        result[addr] = 'thread_entry', (), f'candidate: {name} argument at {start + pc:x}'
                    break
                else:
                    break

    parents = defaultdict(set)
    evidence = defaultdict(set)
    for info, owners in frames.items():
        if not image.get_section_by_rva(info):
            continue
        for addr, role in _handlers(image, info):
            section = image.get_section_by_rva(addr)
            if section and section.IMAGE_SCN_MEM_EXECUTE:
                parents[addr].update(owners)
                evidence[addr].add((role, info))
    for addr, owners in parents.items():
        roles = '+'.join(sorted({role for role, _ in evidence[addr]}))
        sites = '; '.join(f'{role} FuncInfo {info:x}' for role, info in sorted(evidence[addr]))
        result[addr] = roles, tuple(sorted(owners)), 'verified: x86 registration; ' + sites
    return result
