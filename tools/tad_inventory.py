"""Join local Ghidra 12.2 exports for the unmodified Win32 TADDaemon 61388."""

import argparse
import csv
import hashlib
import json
import re
from collections import Counter, defaultdict
from pathlib import Path


# Independent checks on sorted VA:size:thunk and U0 id:registration:handler rows.
MAP = '3ca555ba462d201c8c86a7aab15cb2186590acb1258444dd0f565ee1f3d88374'
RPC = '244c1651fc935696e8f24ce70fcf19932d4193ffa58c79d3dd60b2691a55845d'


def require(condition, message):
    if not condition:
        raise ValueError(message)


def rows(path):
    with path.open(encoding='utf-8-sig', newline='') as stream:
        yield from csv.DictReader(stream, delimiter='\t', quoting=csv.QUOTE_NONE)


def check_map(records, keys, expected):
    lines = sorted(':'.join(row[k] for k in keys) + '\n' for row in records)
    require(hashlib.sha256(''.join(lines).encode()).hexdigest() == expected,
            f'Unexpected 61388 map: {keys}')


def group(row):
    if row['thunk'] == 'true':
        return 'thunk'
    if re.match(r'(Unwind|Catch|Catch_All)@', row['name']):
        return 'eh'
    if '004e27f0' <= row['entry'] < '005422a6':
        return 'sqlite'
    if '005422a6' <= row['entry'] < '005437c0':
        return 'crt'
    return 'candidate'


def decompilation(folder, log, expected):
    selection = (folder / 'candidates.txt').read_text().splitlines()
    require(sorted(selection) == sorted(expected), 'Missing, duplicate or extra candidate')
    text = (folder / 'TADDaemon.exe.c').read_text(encoding='utf-8')
    headers = list(re.finditer(r'^// ==== ([0-9a-f]{8})  .*?, (\d+) bytes\]$', text, re.M))
    require(sorted(h[1] for h in headers) == sorted(expected), 'Unexpected decompiler VA list')
    issues = defaultdict(list)
    messages = log.read_text(encoding='utf-8', errors='replace')
    for va, message in re.findall(r'WARN\s+Decompiling (\w+): (.*)', messages):
        require(va in expected, f'Unknown decompiler diagnostic: {va}')
        issues[va].append(message.strip())
    failed = set()
    start = 1
    for i, header in enumerate(headers):
        va = header[1]
        require(header[2] == expected[va]['size'], f'Wrong function size at {va}')
        start += text.count('\n', headers[i - 1].start() if i else 0, header.start())
        body = text[header.end():headers[i + 1].start() if i + 1 < len(headers) else None].strip()
        if body.startswith('// DECOMPILE FAILED:'):
            failed.add(va)
            issues[va].append(body)
            status = 'failed'
        else:
            require('{' in body and body.endswith('}'), f'Incomplete body at {va}')
            issues[va].extend(re.findall(r'/\* WARNING.*?\*/|// DECOMPILE WARNING:[^\n]*', body, re.S))
            status = 'warnings' if issues[va] else 'clean'
        expected[va].update(status=status, c_line=start, diagnostics=issues[va])
    summary = f'DECOMP TADDaemon.exe ok={len(expected) - len(failed)} failed={len(failed)} '
    require(summary in messages and not re.search(r'^ERROR\s', messages, re.M), 'Check headless log')
    flow = defaultdict(set)
    for row in rows(folder / 'failed-flow.tsv'):
        flow[row['entry']].add(row['site'])
    require(flow.keys() == failed, 'Failure and fallback VA lists differ')
    return flow


def inventory(folder, log, shared):
    stats = list(rows(folder / 'TADDaemon.exe.functions.tsv'))
    check_map(stats, ('entry', 'size', 'thunk'), MAP)
    entries = {r['entry']: dict(r, group=group(r), status='not-requested', roles=[], slots=[],
                               callees=set()) for r in stats}
    candidates = {va: r for va, r in entries.items() if r['group'] == 'candidate'}
    flow = decompilation(folder, log, candidates)
    for r in rows(folder / 'types.tsv'):
        require(entries[r['entry']]['name'] == r['name'] and '.conflict' not in r['prototype'],
                f'Inconsistent annotation at {r["entry"]}; use a fresh project')
        entries[r['entry']]['prototype'] = r['prototype']
    handlers = list(rows(folder / 'handlers.tsv'))
    check_map(handlers, ('id', 'registration', 'handler'), RPC)
    for r in handlers:
        handler = candidates[r['handler']]
        require(handler['prototype'].startswith('bool __cdecl rpc_' + r['id'] + '_'), 'Wrong handler ABI')
        handler['rpc'] = int(r['id'])
    slots = list(rows(folder / 'slots.tsv'))
    require(len({(r['vftable'], r['slot']) for r in slots}) == len(slots) == 1261, 'Invalid slot map')
    for r in slots:
        entries[r['entry']]['slots'].append({k: r[k] for k in ('owner', 'vftable', 'offset', 'slot')})
    roots = list(rows(folder / 'roots.tsv'))
    require(Counter(r['role'] for r in roots) == dict(init=614, exit=640, table=10, immediate=379,
                                                       jump=117, **{'jump-call': 338}), 'Incomplete roots')
    dispatch = {line[:8] for line in (folder / 'dispatch.asm').read_text().splitlines()}
    for r in roots:
        va, role = r['entry'], r['role']
        if role == 'jump':
            require(va in dispatch or va in entries, f'Missing dispatch block {va}')
        elif role not in entries[va]['roles']:
            entries[va]['roles'].append(role)
    entries['005194ad']['continuation_of'] = '005194a0'
    entries['00528d90']['api'] = 'sqlite3_open_v2'
    for va in ('004015d0', '0059e314', '0059e320'):
        entries[va]['roles'].append('compiler-support')
    if shared:
        for r in rows(shared):
            entries[r['TAD']]['shared_hint'] = {k: r[k] for k in ('trainz', 'ContentManager', 'exact')}
    for r in rows(folder / 'calls.tsv'):
        if r['kind'] in ('call', 'tail'):
            require(r['callee'] in entries, f'Unmapped edge {r}')
        entries[r['caller']]['callees'].add((r['kind'], r['callee']))
    starts = set()
    with (folder / 'tad_asm.txt').open(encoding='utf-8') as asm:
        for line_num, line in enumerate(asm, 1):
            if line.startswith('; ==== '):
                va = line[7:15]
                entries[va]['asm_line'] = line_num
                starts.add(va)
            elif line[:8] and line[8:10] == '  ':
                if va in flow:
                    flow[va].remove(line[:8])
                if line[31:38] == 'CALL 0x':
                    require(line[38:46] in entries, f'Unmapped call: {line[:46]}')
    require(starts == {va for va, r in entries.items() if r['group'] != 'thunk'} and not any(flow.values()),
            'Assembly or fallback coverage mismatch')
    with (folder / 'inventory.jsonl').open('w', encoding='utf-8') as out:
        for entry in entries.values():
            entry['callees'] = sorted(entry['callees'])
            print(json.dumps(entry, separators=(',', ':')), file=out)
    for field in ('group', 'status'):
        print(field, dict(Counter(r[field] for r in entries.values())))


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('folder', type=Path)
    parser.add_argument('log', type=Path, help='Headless log for this decompilation')
    parser.add_argument('--shared', type=Path, help='Optional U0 SharedCode/triple.tsv')
    args = parser.parse_args()
    inventory(args.folder, args.log, args.shared)
