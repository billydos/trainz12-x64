"""JFP1: generate a private, retail-addressed crosswalk. No row implies behavioral parity."""
from collections import Counter, defaultdict, deque
import csv
from pathlib import Path
import re

import pefile

from jfp_dispatch import slots
from jfp_edges import edges
from jfp_inventory import BUILD, DATA, LAB, MODULES, RETAIL, digest, originals, progress, require, rows
from jfp_lifetime import lifetime

OUT = LAB.parent / 'jfp1'
SRC = progress.ROOT / 'src/jet'
MAP_LINE = re.compile(r'^\s*[\da-fA-F]{4}:[\da-fA-F]{8}\s+(\S+)\s+([0-9a-fA-F]{8})\s+(?:f\s+)?(?:i\s+)?(\S+)\s*$')
ADDRESS = re.compile(r'\b(?:0x([\da-fA-F]{4,8})|(10[\da-fA-F]{6}))\b')
EH = ('Unwind@', 'Catch@', 'Catch_All@')


def write(path, fields, records):
    with path.open('w', encoding='utf-8', newline='') as stream:
        writer = csv.writer(stream, delimiter='\t', lineterminator='\n')
        writer.writerow(fields.split())
        writer.writerows(records)


def join(items):
    return ' | '.join(sorted(set(items)))


def hx(rva):
    return '' if rva is None else hex(rva)


def source_index():
    # A basename can occur in several projects. Only resolve within the actual compile target.
    objects = defaultdict(dict)
    pattern = re.compile(r'^build CMakeFiles/([^/]+)\.dir/(.+?\.(?:cpp|asm))\.obj:')
    with (BUILD / 'build.ninja').open(encoding='utf-8') as stream:
        for line in stream:
            match = pattern.match(line.replace('\\', '/'))
            if not match:
                continue
            owner, source = match.groups()
            if owner == 'ui_control_layout':
                owner = 'InterfaceSystem_7c'
            if owner not in MODULES or source == owner + '_forwards.cpp':
                continue
            obj = Path(source).name + '.obj'
            require((SRC / source).is_file() and obj not in objects[owner], (owner, source))
            objects[owner][obj] = source
    return objects


def link_symbols(module, base, sources):
    linked = defaultdict(list)
    with (BUILD / (module + '.map')).open(encoding='ascii', errors='replace') as stream:
        for line in stream:
            match = MAP_LINE.match(line)
            if match:
                symbol, va, obj = match.groups()
                if obj in sources:
                    linked[int(va, 16) - base].append((symbol, sources[obj]))
    return linked


def annotations(module, base, functions):
    # Address mentions are review hints only. A comment can cite another DLL or a constant.
    folder = SRC / progress.FOLDER[module] / module
    found = defaultdict(list)
    for path in sorted(folder.rglob('*')):
        if path.suffix not in ('.cpp', '.h', '.inl', '.asm'):
            continue
        delimiter = ';' if path.suffix == '.asm' else '//'
        for num, line in enumerate(path.read_text(encoding='utf-8-sig', errors='replace').splitlines(), 1):
            comment = line.partition(delimiter)[2]
            for full, bare in ADDRESS.findall(comment):
                value = int(full or bare, 16)
                rva = value - base if value >= base else value
                if rva in functions:
                    found[rva].append(f'{path.relative_to(SRC).as_posix()}:{num}')
    return found


def export_role(name, code):
    if not code:
        return {'??_7': 'vftable', '??_8': 'vbtable', '??_B': 'guard'}.get(name[:4], 'data')
    if name.startswith(('??0', '??_F')):
        return 'constructor'
    if name.startswith(('??1', '??_D', '??_E', '??_G')):
        return 'destructor'
    if name.startswith('JetGetPlugins'):
        return 'plugin-registration'
    if name.startswith(('?CreateInstance@', '?CreatePlugin@', '?CreateResource@')):
        return 'factory'
    return 'code'


def exports(module, original, local, linked, functions, folder, consumers):
    aliases = {}
    with (BUILD / (module + '.def')).open(encoding='ascii') as stream:
        for line in stream:
            if '=' in line:
                name, target = line.split()[0].split('=', 1)
                aliases[name] = target
    rebuilt = {(s.ordinal, s.name): s.address for s in local.DIRECTORY_ENTRY_EXPORT.symbols}
    mapped = defaultdict(set)
    lines = []
    for s in original.DIRECTORY_ENTRY_EXPORT.symbols:
        name = s.name.decode('ascii')
        target = aliases.get(name, name)
        addr = rebuilt.pop((s.ordinal, s.name))
        owners = [(k, path) for k, path in linked[addr] if k in (target, '_' + target)]
        require(len(owners) == 1, (module, name, addr, owners))
        symbol, path = owners[0]
        code = original.get_section_by_rva(s.address).IMAGE_SCN_MEM_EXECUTE
        require(code == local.get_section_by_rva(addr).IMAGE_SCN_MEM_EXECUTE, name)
        require(code == (s.address in functions), (module, name, s.address))
        role = export_role(name, code)
        mapped[s.address].add(addr)
        imports = consumers.get(name, set()) | consumers.get('#' + str(s.ordinal), set())
        lines.append((s.ordinal, name, role, s.address, addr, symbol, path, join(imports)))
    require(not rebuilt, module)
    multiplicity = Counter(row[3] for row in lines)
    peers = Counter(row[4] for row in lines)
    write(folder / 'exports.tsv', 'ordinal name role retail local map_symbol source imports_by retail_names local_names local_targets',
          ((i, n, role, hx(r), hx(a), sym, f, imp, multiplicity[r], peers[a], len(mapped[r]))
           for i, n, role, r, a, sym, f, imp in sorted(lines)))
    return lines, mapped


def importers():
    # Includes the external movie plugins and control processes. Importing is not calling.
    result = defaultdict(lambda: defaultdict(set))
    for row in rows(DATA / 'originals.tsv'):
        if row['group'] == 'dependency':
            continue
        path = RETAIL.parent / row['path']
        with pefile.PE(str(path), fast_load=True) as image:
            image.parse_data_directories(directories=[1, 13])
            for table in ('DIRECTORY_ENTRY_IMPORT', 'DIRECTORY_ENTRY_DELAY_IMPORT'):
                for entry in getattr(image, table, []):
                    for item in entry.imports:
                        key = item.name.decode() if item.name else '#' + str(item.ordinal)
                        result[entry.dll.decode().lower()][key].add(path.name)
    return result


def references(image, functions):
    """Absolute HIGHLOW references, not proof of callback registration."""
    refs = defaultdict(list)
    base = image.OPTIONAL_HEADER.ImageBase
    for block in getattr(image, 'DIRECTORY_ENTRY_BASERELOC', ()):
        for entry in block.entries:
            if entry.type != 3:
                continue
            target = image.get_dword_at_rva(entry.rva) - base
            if target in functions:
                refs[target].append(entry.rva)
    return refs


def routes(anchors, graph):
    """One shortest literal path from an export or static slot, excluding indirect edges."""
    queue = deque(sorted(anchors))
    paths = {r: hx(r) for r in queue}
    while queue:
        origin = queue.popleft()
        for target in sorted(graph.get(origin, ())):
            if target not in paths:
                paths[target] = paths[origin] + '>' + hx(target)
                queue.append(target)
    return paths


def effect(symbol):
    # Index literal API boundaries. A call may be conditional or fail; no effect is inferred.
    name = symbol.partition('!')[2].lstrip('?').partition('@')[0]
    for label, prefixes in (
        ('ownership', ('New', 'Delete', 'Alloc', 'Free', 'Release', 'AddRef', 'Destroy', 'malloc', 'free', 'realloc')),
        ('sync', ('EnterCriticalSection', 'LeaveCriticalSection', 'Wait', 'Signal', 'Lock', 'Unlock', 'CreateThread', 'SetEvent', 'ResetEvent')),
        ('files', ('CreateFile', 'ReadFile', 'WriteFile', 'DeleteFile', 'SetFile', 'CloseHandle', 'fopen', 'fread', 'fwrite')),
        ('loader', ('LoadLibrary', 'FreeLibrary', 'GetProcAddress', 'GetModuleHandle')),
        ('graphics', ('gl', 'wgl', 'Direct3D', 'D3D', 'Draw', 'SetTexture', 'SetRender')),
        ('notification', ('Notify', 'PostMessage', 'SendMessage', 'Broadcast')),
    ):
        if name.startswith(prefixes):
            return label
    return ''


def category(row, exported, dispatch, life, outgoing, refs):
    if row['thunk'] == 'true':
        return 'thunk'
    if exported:
        return 'export'
    if row['name'].startswith(EH):
        return 'eh'
    if life:
        return life[0]
    if dispatch:
        return 'factory-slot' if 'factory' in dispatch else 'virtual-slot'
    if row['source'] == 'IMPORTED' or row['name'] == '_DllMain@12':
        return 'entry'
    if row['source'] == 'ANALYSIS' and row['name'].startswith(('_', '`eh', 'FID_')):
        return 'runtime-hint'
    if refs:
        return 'address-taken'
    if outgoing:
        return 'internal-caller'
    return 'internal-unresolved'


def analyze(module, sources, consumers, contracts, abi):
    folder = OUT / module
    folder.mkdir(exist_ok=True, parents=True)
    original, local = (root / (module + '.dll') for root in (RETAIL, BUILD))
    require(digest(local) == abi['dll_sha256'] and digest(local.with_suffix('.map')) == abi['link_map_sha256'], module)
    with pefile.PE(str(original), fast_load=True) as image, pefile.PE(str(local), fast_load=True) as rebuilt:
        image.parse_data_directories(directories=[0, 1, 5, 13])
        rebuilt.parse_data_directories(directories=[0])
        base = image.OPTIONAL_HEADER.ImageBase
        records = list(rows(progress.map_path('jet', original.name)))
        functions = {int(r['entry'], 16) - base: r for r in records}
        require(len(functions) == len(records), module)
        linked = link_symbols(module, rebuilt.OPTIONAL_HEADER.ImageBase, sources)
        symbols, mapped = exports(module, image, rebuilt, linked, functions, folder, consumers)
        mentions = annotations(module, base, functions)
        branches = {}
        transfers = list(edges(image, functions, branches))
        refs = references(image, functions)
        life = lifetime(image, functions, branches)
    methods = defaultdict(set)
    candidates = defaultdict(set)
    labels = defaultdict(set)
    extra = defaultdict(set)
    for r in life.keys() - functions.keys():
        extra[r].add(life[r][0])
    for r in contracts.keys() - functions.keys():
        extra[r].add('reviewed-entry')
    for _, _, role, r, _, _, _, _ in symbols:
        labels[r].add(role)
    tables = list(slots(module, original, local, functions))
    for table, index, r, alt, evidence, role in tables:
        if r not in functions:
            extra[r].add('slot')
        methods[r].add(role)
        if alt is not None and evidence.startswith('static-candidate'):
            candidates[r].add(alt)
    write(folder / 'slots.tsv', 'table index retail local evidence role',
          ((table, i, hx(r), hx(alt), evidence, role) for table, i, r, alt, evidence, role in tables))
    graph, callers = defaultdict(set), defaultdict(set)
    indirect, outbound = Counter(), defaultdict(set)
    for owner, site, kind, target, symbol in transfers:
        if kind in ('call', 'jump', 'conditional'):
            graph[owner].add(target)
            callers[target].add(owner)
        elif kind.endswith('_unmapped'):
            extra[target].add(kind)
        elif symbol:
            outbound[owner].add(symbol)
        else:
            indirect[owner] += 1
    write(folder / 'edges.tsv', 'caller site transfer target symbol api_hint',
          ((hx(o), hx(s), k, hx(t), sym, effect(sym)) for o, s, k, t, sym in transfers))
    write(folder / 'outside-map.tsv', 'rva reason contract evidence',
          ((hx(r), join(why), join(contracts.get(r, ())), life[r][2] if r in life else '')
           for r, why in sorted(extra.items())))
    paths = routes((mapped.keys() | methods.keys()) & functions.keys(), graph)
    thunk_targets = {o: (hx(t), sym) for o, _, k, t, sym in transfers if k in ('jump', 'jump_iat')
                     and functions[o]['thunk'] == 'true'}
    require(len(thunk_targets) == sum(row['thunk'] == 'true' for row in records), module)
    result = []
    counts = Counter()
    for r, info in sorted(functions.items()):
        entry = life.get(r)
        role = category(info, r in mapped, methods.get(r), entry, graph.get(r) or outbound.get(r) or indirect[r], refs.get(r))
        targets = mapped.get(r) or candidates.get(r, set())
        if r in mapped:
            evidence = 'export'
        elif r in contracts:
            evidence = 'reviewed'
        elif targets:
            evidence = 'slot-candidate'
        else:
            evidence = 'mention' if r in mentions else 'unlinked'
        if role not in ('export', 'thunk', 'eh'):
            counts['internal'] += 1
            counts[evidence] += 1
        if role == 'eh' and entry and entry[1]:
            counts['eh_parent'] += 1
        counts[role] += 1
        result.append((hx(r), info['size'], info['namespace'], info['name'], info['source'], role,
                       join(labels.get(r, ())), join(methods.get(r, ())), entry[0] if entry else '',
                       join(map(hx, entry[1])) if entry else '', entry[2] if entry else '',
                       evidence, join(map(hx, targets)), join(f for a in targets for _, f in linked.get(a, ())),
                       join(mentions.get(r, ())), join(contracts.get(r, ())), paths.get(r, ''),
                       join(map(hx, callers.get(r, ()))), join(map(hx, refs.get(r, ()))), indirect[r],
                       *thunk_targets.get(r, ('', ''))))
    write(folder / 'functions.tsv', 'rva bytes namespace name origin category exports slots lifetime parents life_basis '
          'link local_rvas local_objects mentions contracts example_path callers address_refs indirect_sites '
          'thunk_target thunk_import', result)
    write(folder / 'symbols.tsv', 'local map_symbol source',
          ((hx(a), s, f) for a, syms in sorted(linked.items()) for s, f in syms))
    require(len(functions) == counts['internal'] + counts['export'] + counts['thunk'] + counts['eh'], module)
    require(counts['internal'] == sum(counts[k] for k in ('reviewed', 'slot-candidate', 'mention', 'unlinked')), module)
    require(counts['eh_parent'] == counts['eh'], f'{module}: unresolved EH registrations')
    return (module, len(functions), counts['thunk'], len(symbols), len(mapped), counts['export'], counts['eh'],
            counts['eh_parent'], counts['internal'], counts['reviewed'], counts['slot-candidate'], counts['mention'],
            counts['unlinked'], len(tables), len(transfers), len(extra))


def boundaries():
    """Resolve Jet IAT references by the actual importing DLL, spelling and ordinal."""
    targets = defaultdict(dict)
    for module in sorted(MODULES):
        table = targets[module.lower() + '.dll']
        for row in rows(OUT / module / 'exports.tsv'):
            table[row['name']] = table['#' + row['ordinal']] = row
    for module in sorted(MODULES):
        for row in rows(OUT / module / 'edges.tsv'):
            dll, _, key = row['symbol'].partition('!')
            if dll.lower() not in targets:
                continue
            export = targets[dll.lower()][key]
            yield (module, row['caller'], row['site'], row['transfer'], row['target'], dll, key,
                   export['retail'], export['local'], export['source'], row['api_hint'])


def main():
    originals()
    abi = {r['module']: r for r in rows(LAB / 'scans/abi.tsv')}
    require(abi.keys() == MODULES, 'Run jfp_inventory.py first')
    contracts = defaultdict(lambda: defaultdict(set))
    for row in rows(DATA / 'correspondence.tsv'):
        contracts[row['module'] + '_7c'][int(row['original_rva'], 16)].add(row['contract_id'])
    sources, consumers = source_index(), importers()
    results = [analyze(m, sources[m], consumers[m.lower() + '.dll'], contracts[m], abi[m]) for m in sorted(MODULES)]
    headings = 'module entries thunks names addresses exported_bodies eh eh_parent internal reviewed slot_candidate mention unlinked slot_rows transfers outside_map'
    write(OUT / 'summary.tsv', headings, results)
    write(OUT / 'boundaries.tsv', 'module caller site transfer iat dll symbol retail local source api_hint',
          boundaries())
    print(dict(zip(headings.split()[1:], map(sum, list(zip(*results))[1:]))))
    print(f'Private JFP1 evidence: {OUT}')


if __name__ == '__main__':
    main()
