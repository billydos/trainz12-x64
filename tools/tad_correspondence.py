"""Build the private FP1 work list from a validated TADDaemon FP0 inventory."""

import argparse
import csv
import hashlib
import json
import re
from collections import Counter, defaultdict, deque
from functools import cache
from itertools import chain
from pathlib import Path


# Sorted candidate VA:RPC rows, including the empty RPC field on non-handlers.
CANDIDATES = 'b7bc38b4334ed1abba35d40ff0bf0e76d9fd8f8510f9503884907c9cca24aeab'
# In VA order: entry followed by DumpAllAsm's instruction site and byte columns.
LISTING = 'd1a8f08d7146edc2ea77903900351e6362aa145ffd267551b46974d97d47b4e5'
# Sorted helper VAs in the reviewed catalogue, excluding RPCs and static pairs.
HELPERS = '6882cf36a8150478f4ecad4de908b0f25308fcd48b634cc5937dc408f406c378'

ROOT = Path(__file__).resolve().parents[1]

# A direct call from a handler to a helper that can append to its remote log.
# A branch may still return without a message. Do not count constructors as sends.
LOG_WRITERS = {
    6: '004bb9c0', 7: '004b7680', 30: '004bbf60', 33: '004b9dd0', 34: '004b8da0',
    36: '004b8630', 39: '00491120', 40: '00492c10', 48: '00493140', 49: '004be090',
    61: '00496170', 63: '00494c80', 64: '004a5490', 65: '00492550',
}

# Entry points in the store-backed server, not a second runtime command registry.
# Test families are navigation links, not assertions about per-command coverage.
ROUTES = [
    ((0, 22, 102, 190, 191, 198, 200, 201), 'RpcServer:Dispatch', 'rpc'),
    ((100, 104, 106), 'RpcServer:Dispatch', 'store'),
    ((2,), 'AssetFilter:FilterAssets', 'filters store'),
    ((3,), 'PackageTasks:PackageTasks::Dispatch PackageTasks:PackageTasks::Tick', 'tasks store', 'divergent',
     'Repair levels 20 and 50 skip the stock base and builtin passes. The request log is not retained.'),
    ((4,), 'PackageTasks:PackageTasks::Dispatch', 'tasks', 'divergent',
     'Reports two active phases and a pending-item fraction instead of the task phase and progress.'),
    ((30, 31, 32, 33, 34, 35, 36, 39, 40, 41, 49, 61, 62, 63, 64, 65),
     'PackageTasks:PackageTasks::Dispatch', 'tasks'),
    ((5, 8, 50, 51, 52, 53, 54, 55, 103, 105, 107), 'AssetUpdates:AssetStore::Update', 'store'),
    ((6, 7, 24, 25, 47, 58, 59, 73, 74, 90, 91, 94, 95, 101, 120, 121, 122, 123, 130, 134, 182, 183, 243, 244),
     'IndexTasks:IndexTasks::Dispatch', 'index_tasks'),
    ((131, 132, 133), 'IndexTasks:IndexTasks::Dispatch', '', 'intentionally-different',
     'Rejected at the offline boundary.'),
    ((20, 21, 23, 28, 29, 48, 70), 'InfoQueries:InfoQueries::Dispatch', 'info'),
    ((26, 27, 42, 43, 44, 45, 46, 60, 66, 71, 72, 75, 76), 'AssetState:DispatchAssetQuery', 'state'),
    ((37,), 'RpcServer:RpcServer::Validate PackageTasks:PackageTasks::ValidationPath', 'store tasks'),
    ((38,), 'RpcServer:RpcServer::Validate', 'rpc'),
    ((57, 135, 136, 150, 160, 161, 230, 231, 232, 235, 236, 240, 241, 245),
     'DownloadQueue:DownloadQueue::Dispatch', 'downloads'),
    ((140, 141), 'RpcServer:RpcServer::Process', 'rpc store'),
    ((195, 211), 'ArchiveTasks:ArchiveTasks::Dispatch ArchiveTasks:RunHost RpcServer:RpcServer::HostCall',
     'archives rpc', 'partial', 'Raw host result starts at zero; remote log reads a separate stream in stock.'),
    ((192, 193, 194, 196, 197, 199, 202, 203, 204, 205, 206, 207, 208, 209, 210),
     'ArchiveTasks:ArchiveTasks::Dispatch', 'archives'),
    ((220,), 'RpcServer:RpcServer::Process', 'store'),
    ((270,), 'RpcServer:RpcServer::Process RpcServer:RpcServer::Stopping', 'rpc store', 'divergent',
     'Stock broadcasts before replying and tests exactly one counted client while draining.'),
    ((280, 281, 290, 303, 304, 305, 306, 307, 308, 309, 310, 311),
     'ServiceTasks:ServiceTasks::Dispatch', 'services', 'partial', 'Offline branch only.'),
    ((250, 251, 252, 253, 254, 255, 256, 257, 282, 283),
     'ServiceTasks:ServiceTasks::Dispatch', 'services'),
    ((271,), 'RpcServer:RpcServer::Tasks::Run', 'store'),
]


def links():
    # RPC IDs are integers; helper keys are normalized VA strings.
    result = {}
    helpers = rows(Path(__file__).with_suffix('.tsv'))
    for keys, *details in chain(ROUTES, (row.values() for row in helpers)):
        if isinstance(keys, str):
            if not re.fullmatch(r'[45][0-9a-f]{5}( [45][0-9a-f]{5})*', keys):
                raise ValueError(f'Invalid helper address list: {keys}')
            if len(details) != 4 or details[2] not in ('identified', 'partial', 'divergent', 'intentionally-different'):
                raise ValueError(f'Invalid correspondence: {keys}')
            if not details[0] and not details[3]:
                raise ValueError(f'No symbol or role: {keys}')
            keys = ['00' + va for va in keys.split()]
        link = targets(*details)
        for key in keys:
            if key in result:
                raise ValueError(f'Duplicate correspondence {key}')
            result[key] = link
    return result


@cache
def targets(symbols, tests, state='identified', note=''):
    source = []
    for token in symbols.split():
        module, symbol = token.split(':', 1)
        path = module if '/' in module else 'taddaemon/' + module
        source.append('src/' + path + ('' if path.endswith('.h') else '.cpp') + '#' + symbol)
    files = []
    for test in tests.split():
        suite = 'common' if test in ('stream', 'transport') else 'jet' if test.startswith('ks_') else 'taddaemon'
        files.append(f'src/{suite}/tests/diff_{test}.cpp')
    for path in source + files:
        if not (ROOT / path.partition('#')[0]).is_file():
            raise ValueError(f'Missing source or test: {path}')
    return dict(state=state, source=source, related_tests=files, note=note)


def rows(path):
    with path.open(encoding='utf-8-sig', newline='') as stream:
        yield from csv.DictReader(stream, delimiter='\t', quoting=csv.QUOTE_NONE)


def static_strings(folder, candidates, remaining, refs):
    # 61388: ten-instruction initializer, two possible null-guarded destructors.
    # Match the IAT references, global storage AND the actual atexit registration.
    initializers = {r['entry'] for r in candidates if 'init' in r['roles'] and r['size'] == '38'}
    exits = {r['entry'] for r in candidates if 'exit' in r['roles'] and r['size'] in ('33', '34')}
    registered = {int(r['site'], 16): r['entry'] for r in rows(folder / 'roots.tsv') if r['role'] == 'exit'}
    cache = ('READ', '005ca614')
    create = targets('jet/include/jet/PString.h:PString::PString', 'ks_pstring')
    destroy = targets('jet/include/jet/PString.h:PString::~PString', 'ks_pstring')
    globals_seen = set()
    for va in initializers:
        end = registered.get(int(va, 16) + 0x1d)
        if end not in exits or len(refs[va]) != 4:
            raise ValueError(f'Missing static PString pair at {va}')
        load, literal, call, store = refs[va]
        slot = store[1]
        if (load != cache or literal[0] != 'DATA' or call != ('READ', '005ca618') or store[0] != 'WRITE'
                or refs[end] != [('READ', slot), cache, ('READ', '005ca610')]
                or slot in globals_seen or va in remaining or end in remaining):
            raise ValueError(f'Inconsistent static PString pair {va} -> {end}')
        globals_seen.add(slot)
        remaining[va] = dict(create, static_slot=slot, paired_va=end)
        remaining[end] = dict(destroy, static_slot=slot, paired_va=va)
    if len(globals_seen) != 435:
        raise ValueError('Incomplete 61388 static PString map')


# Match a named Jet dependency, not the implementation of the caller. Ghidra
# names do not distinguish overloads. Skip ambiguous or unnamed exports.
JET = {
    'Memory': ('alloc', 'Alloc PackedHeap PackedHeapMP ReferenceCount'),
    'AnsiString': ('string', 'String AnsiString'),
    'File': ('file', 'File'),
    'FileFind': ('file', 'File::Find'),
    'FilePath': ('file', 'File::Path'),
    'IOSlave': ('ioslave', 'IOSlave IOSlaveFile IOSlaveMemory IOSlaveReadCursor IOSlaveResource IOSlaveWriteCursor'),
    'Log': ('log', 'Log LogClient'),
    'PString': ('pstring', 'PString PStringCache'),
    'Platform': ('platform', 'SharedMemory DynamicLibrary'),
    'SmallTypes': ('small', 'Date ProtectedLong'),
    'Streams': ('dynbuf', 'DynamicBuffer'),
    'SyncObjects': ('sync', 'CriticalSection Mutex Semaphore SingleLock SyncObject WEvent'),
    'Thread': ('thread', 'Thread'),
    'Time': ('thread', 'Time'),
    'Exception': ('eh', 'Debugger Exception'),
    'ExceptionHandler': ('eh', 'ExceptionHandler'),
    'Math2': ('math2', 'Quaternion'),
    'Options': ('options', 'Options'),
    'Rand': ('rand', 'Rand'),
    'Window': ('window', 'OS'),
    'Bitmap': ('bitmap_draw', 'Bitmap'),
}
JET_CLASSES = {name: (module, test) for module, (test, names) in JET.items() for name in names.split()}


@cache
def imported_symbol(namespace, method):
    prefix = 'KERNELSTANDARD_7C.DLL::Jet::'
    owner = namespace.removeprefix(prefix)
    if not namespace.startswith(prefix) or owner not in JET_CLASSES or method == 'operator_char_const*':
        return None
    module, test = JET_CLASSES[owner]
    if owner == 'File':
        if method == 'GetStamp':
            return None
        if method in ('Exists', 'GetSubstBuildVersion', 'GetSubstProductCode', 'IsDirectory',
                      'Md', 'Prune', 'Rename', 'Subst', 'Unlink'):
            module, test = 'FileSub', 'filesub'
    if owner == 'Bitmap' and method == 'Load':
        module, test = 'BitmapIO', 'bitmap_io'
    return targets(f'jet/core/KernelStandard_7c/{module}:{owner}::{method}', 'ks_' + test)


def listing(folder, entries):
    # ClassGraph also reports inferred targets and JMPs as calls. Only literal
    # transfers qualify for the directional witnesses below.
    digest = hashlib.sha256()
    seen = set()
    current = None
    with (folder / 'tad_asm.txt').open(encoding='utf-8') as stream:
        for line_num, line in enumerate(stream, 1):
            if line.startswith('; ==== '):
                va = line[7:15]
                current = entries.get(va)
                if current is not None:
                    if current['asm_line'] != line_num or va in seen:
                        raise ValueError(f'Unexpected assembly header at {va}')
                    seen.add(va)
                    digest.update(va.encode())
                    current['ops'] = []
                    current['transfers'] = []
                    current['indirect'] = []
            elif current is not None and line[0].isdigit():
                digest.update(line[:30].rstrip().encode())
                op = line[31:].partition('   ;')[0].strip()
                current['ops'].append(op)
                jump = re.fullmatch(r'(CALL|JMP) 0x([0-9a-f]{8})', op)
                if jump and jump[2] in entries:
                    current['transfers'].append((line[:8], jump[1], jump[2]))
                elif not jump and op.startswith(('CALL ', 'JMP ')) and '[0x' not in op:
                    current['indirect'].append(line[:8])
    if seen != entries.keys() or digest.hexdigest() != LISTING:
        raise ValueError('Incomplete or inconsistent FP0 instruction listing')


def paths(anchors, graph):
    # A single deterministic shortest witness, not a transitive ownership claim.
    queue = deque(sorted(anchors))
    result = {va: [va] for va in queue}
    while queue:
        va = queue.popleft()
        for other in sorted(graph[va]):
            if other not in result:
                result[other] = result[va] + [other]
                queue.append(other)
    return result


def role(row):
    ops = row['ops']
    if row['slots']:
        return 'vtable', 'Virtual slot target; dispatch callers are not inferred from slot membership.'
    if 'init' in row['roles']:
        return 'initializer', 'Registered CRT initializer; not necessarily daemon logic.'
    if 'exit' in row['roles']:
        return 'cleanup', 'Registered exit callback; not necessarily daemon logic.'
    if 'table' in row['roles']:
        return 'callback', 'Indirect record-table callback at 56806D.'
    if 'jump-call' in row['roles']:
        return 'dispatch', 'Referenced from the separate 430441 dispatch listing.'
    if len(ops) == 1 and ops[0].startswith('RET'):
        return 'return', 'Return only; no result type inferred.'
    if len(ops) == 2 and ops[1].startswith('RET') and ops[0].startswith(('MOV ', 'LEA ', 'FLD ', 'XOR ')):
        return 'leaf', 'Single operation before return: ' + ops[0]
    if len(ops) == 2 and ops[1].startswith('JMP ') and ops[0].startswith(('ADD ECX,', 'SUB ECX,', 'MOV ECX,')):
        return 'adapter', 'Adjust or supply the receiver before a tail transfer.'
    if 'CALL dword ptr [0x005ca620]' in ops and any(op.startswith('TEST byte ptr [ESP + ') and
                                                    op.endswith(',0x1') for op in ops):
        return 'conditional-delete', 'Stack flag bit 0 test and imported Jet allocation release.'
    if ('CALL dword ptr [0x005ca204]' in ops and 'CALL dword ptr [0x005ca200]' in ops and
            any(op.startswith('ADD dword ptr [') and ' + 0x10],' in op for op in ops)):
        return 'cache-count', 'PStringCache lock and unlock with a node count adjustment at +10.'
    if 'CALL dword ptr [0x005ca1fc]' in ops and any(op.startswith('CMP byte ptr [') and
                                                    op.endswith('],0x0') for op in ops):
        return 'heap-release', 'Byte comparison and packed heap free; exact container type not inferred.'
    if 'CALL dword ptr [0x005ca1f4]' in ops and 'MOV ECX,dword ptr [0x005ca1f8]' in ops:
        return 'heap-allocation', 'Allocates via the Jet STL heap; element type not inferred.'
    if ('CALL dword ptr [0x005ca610]' in ops and not row['transfers'] and row['external'] and
            all(name == 'Destroy' for _, name in row['external'])):
        return 'cache-release', 'Releases interned storage via the cache; owning class not established.'
    if row['table_refs']:
        return 'table-reference', 'References RTTI table storage; constructor versus teardown unresolved.'
    if row['external']:
        return 'unknown', 'Imports constrain the implementation but do not identify its local contract.'
    if row['transfers']:
        return 'unknown', 'Callees known; caller contract unresolved.'
    if row['indirect']:
        return 'unknown', 'Indirect transfer with no literal candidate target.'
    return 'unknown', 'No outgoing candidate edge; field ownership and role unresolved.'


def evidence(folder, entries, results, refs):
    listing(folder, entries)
    roots = defaultdict(list)
    for r in rows(folder / 'roots.tsv'):
        if r['entry'] in entries and r['role'] != 'jump':
            roots[r['entry']].append((r['role'], r['site']))
    tables = {slot['vftable']: slot['owner'] for r in entries.values() for slot in r['slots']}
    external = defaultdict(dict)
    for r in rows(folder / 'calls.tsv'):
        if r['kind'] == 'call-ext' and r['caller'] in entries:
            external[r['caller']][r['callee']] = (r['callee_ns'], r['callee_name'])
    outgoing, incoming = defaultdict(set), defaultdict(set)
    anchors = {r['entry'] for r in results if r['source'] and 'paired_va' not in r}
    for va, r in entries.items():
        for _, _, target in r['transfers']:
            outgoing[va].add(target)
            incoming[target].add(va)
        if {role for role, _ in roots[va]} != set(r['roles']) - {'compiler-support'}:
            raise ValueError(f'Root evidence differs at {va}')
        if external[va].keys() != {address for kind, address in r['callees'] if kind == 'call-ext'}:
            raise ValueError(f'Import map differs at {va}')
    parents = paths(anchors, outgoing)
    children = paths(anchors, incoming)
    for record in results:
        va = record['entry']
        r = entries[va]
        r['external'] = sorted(set(external[va].values()))
        r['table_refs'] = sorted({tables[a] for _, a in refs[va] if a in tables})
        record.update(asm_line=r['asm_line'], c_line=r['c_line'], instructions=len(r['ops']),
                      transfers=r['transfers'], indirect_sites=r['indirect'], callers=sorted(incoming[va]),
                      slots=r['slots'], table_refs=r['table_refs'], roots=roots[va], imports=r['external'])
        if r['diagnostics']:
            record['diagnostics'] = r['diagnostics']
        if 'paired_va' in record:
            record['basis'] = 'static-string'
        elif record['state'] != 'decompiled':
            record['basis'] = 'reviewed'
        else:
            basis, note = role(r)
            record.update(basis=basis, note=note,
                          state='unknown' if basis in ('unknown', 'table-reference') else 'identified')
            if not (incoming[va] or outgoing[va] or roots[va] or r['external'] or r['slots'] or r['table_refs']):
                raise ValueError(f'No cross-reference evidence for unreviewed body {va}')
        if not record['source']:
            if va in parents:
                record['from_source'] = parents[va]
            if va in children:
                record['to_source'] = children[va][::-1]
            dependencies = [link for ns, name in r['external'] if (link := imported_symbol(ns, name))]
            if dependencies:
                record['jet_dependencies'] = [link['source'][0] for link in dependencies]
                record['jet_tests'] = sorted({link['related_tests'][0] for link in dependencies})
        if record['state'] == 'unknown':
            record['follow_up'] = ('resolve indirect transfers' if r['indirect'] else
                                   'recover receiver type' if r['table_refs'] else
                                   'compare state and error paths' if va in parents else
                                   'establish entry and ownership')
        if record['direct_rpc_callers'] and record['basis'] != 'reviewed':
            raise ValueError(f'Unreviewed immediate RPC helper: {va}')

    # Some components have no daemon counterpart. For an interior unknown,
    # retain a directed path to a real boundary instead of borrowing its status.
    boundaries = {r['entry'] for r in results if r['basis'] == 'reviewed' or r['roots']
                  or r['slots'] or r['imports'] or r['table_refs']}
    interior = [r for r in results if r['entry'] not in boundaries and r['state'] == 'unknown'
                and 'from_source' not in r and 'to_source' not in r]
    from_boundary = paths(boundaries, outgoing)
    to_boundary = paths(boundaries, incoming)
    for r in interior:
        va = r['entry']
        if va in from_boundary:
            r['from_boundary'] = from_boundary[va]
        elif va in to_boundary:
            r['to_boundary'] = to_boundary[va][::-1]
        else:
            raise ValueError(f'No reviewed, registration, import or RTTI boundary for {va}')


def build(folder):
    with (folder / 'inventory.jsonl').open(encoding='utf-8') as stream:
        candidates = [r for r in map(json.loads, stream) if r['group'] == 'candidate']
    keys = sorted(f"{r['entry']}:{r.get('rpc', '')}\n" for r in candidates)
    if hashlib.sha256(''.join(keys).encode()).hexdigest() != CANDIDATES:
        raise ValueError('Expected the complete FP0 candidate and RPC map for 61388')
    remaining = links()
    helper_keys = sorted(k for k in remaining if isinstance(k, str))
    if hashlib.sha256(''.join(helper_keys).encode()).hexdigest() != HELPERS:
        raise ValueError('Incomplete 61388 helper catalogue')
    entries = {r['entry']: r for r in candidates}
    refs = defaultdict(list)
    for row in rows(folder / 'datarefs.tsv'):
        if row['func'] in entries:
            refs[row['func']].append((row['type'], row['data_addr']))
    static_strings(folder, candidates, remaining, refs)
    parents = defaultdict(set)
    writers = set()
    for r in candidates:
        if 'rpc' in r:
            for kind, va in r['callees']:
                if kind in ('call', 'tail'):
                    parents[va].add(r['rpc'])
        if ['call', '0059ca50'] in r['callees']:
            writers.add(r['entry'])
    if parents['00444720'] != LOG_WRITERS.keys() | {3, 37, 38, 195, 211}:
        raise ValueError('Unexpected ResultsLogRemote constructor callers')
    for command, writer in LOG_WRITERS.items():
        if command not in parents[writer] or writer not in writers:
            raise ValueError(f'Missing diagnostic call path for RPC {command}')
        remaining[command] = dict(remaining[command], state='partial', log_writer=writer,
                                  note='Stock has a diagnostic append path; C++ does not forward notice 3 here.')
    results = []
    for r in candidates:
        va, command = r['entry'], r.get('rpc')
        link = remaining.pop(r.get('rpc', va), None)
        if link is None:
            if command is not None:
                raise ValueError(f'Unmapped RPC {command}')
            link = dict(state='decompiled', source=[], related_tests=[], note='')
        results.append(dict(entry=va, name=r['name'], rpc=command, decompilation=r['status'],
                            direct_rpc_callers=sorted(parents.get(va, ())), **link))
    if remaining:
        raise ValueError(f'Unused RPC or VA links: {list(remaining)}')
    evidence(folder, entries, results, refs)
    with (folder / 'correspondence.jsonl').open('w', encoding='utf-8') as stream:
        for row in results:
            print(json.dumps(row, separators=(',', ':')), file=stream)
    print('FP1', len(results), dict(Counter(r['state'] for r in results)))
    print('Basis', dict(Counter(r['basis'] for r in results)))


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('folder', type=Path, help='Local FP0 export directory')
    build(parser.parse_args().folder)
