"""Reconcile the private 61388 FP0/FP1 exports, RPC ledger and closed-copy capture."""

import argparse
import csv
import json
import struct
from collections import Counter, defaultdict
from pathlib import Path


ROOT = Path(__file__).resolve().parents[1]
# Disposition of the specific FP1 discrepancy, not of every branch in the function.
DISCREPANCIES = {
    'corrected': '458120 4b5c30 481210 45e610 471e00 462280 465cd0',
    'asynchronous validation': '44b6a0 455520 4594b0 4656d0 465c40 4b0b80',
    'bounded repair': '45d6d0 460380 475be0 4a0a10 4a1870 4a2960 4a29a0',
    'preserve metadata': '46f650 46feb0 48c0e0 48c460 49dc30 49ea90 5754e0',
    'strict checks': '5744c0 590230',
    'localization': '4b5480',
}


def require(ok, message):
    if not ok:
        raise ValueError(message)


def rows(path):
    with path.open(encoding='utf-8-sig', newline='') as stream:
        yield from csv.DictReader(stream, delimiter='\t', quoting=csv.QUOTE_NONE)


def graph(folder, records):
    # Independently decode relative transfers, not the disassembler's target text
    # or ClassGraph's inferred edges. Keep multiplicity for the log append sites.
    edges = defaultdict(list)
    callers = defaultdict(set)
    with (folder / 'tad_asm.txt').open(encoding='utf-8') as stream:
        owner = None
        for line in stream:
            if line.startswith('; ==== '):
                owner = line[7:15]
            elif owner in records and line[10:12] in ('e8', 'e9', 'eb') and line[:8].isalnum():
                code = bytes.fromhex(line[10:30])
                target = int(line[:8], 16) + len(code) + int.from_bytes(code[1:], 'little', signed=True)
                dest = f'{target:08x}'
                if dest in records:
                    edges[owner].append([line[:8], 'CALL' if code[0] == 0xe8 else 'JMP', dest])
                    callers[dest].add(owner)
    for va, record in records.items():
        require(record['transfers'] == edges[va] and record['callers'] == sorted(callers[va]),
                f'Transfer mismatch at {va}')
        for field in ('from_source', 'to_source', 'from_boundary', 'to_boundary'):
            if field in record:
                path = record[field]
                require(path[-1 if field.startswith('from') else 0] == va and
                        all(a in callers[b] for a, b in zip(path, path[1:])), f'Invalid {field} at {va}')
    return edges


def capture_counts(path):
    counts = Counter()
    size = path.stat().st_size
    with path.open('rb') as stream:
        while header := stream.read(12):
            command, request, reply = struct.unpack('<III', header)
            require(stream.seek(request + reply, 1) <= size, f'Truncated capture for RPC {command}')
            counts[command] += 1
    return counts


def review(folder, capture):
    with (folder / 'correspondence.jsonl').open(encoding='utf-8') as stream:
        records = {r['entry']: r for r in map(json.loads, stream)}
    with (folder / 'inventory.jsonl').open(encoding='utf-8') as stream:
        inventory = {r['entry']: r for r in map(json.loads, stream)}
    groups = Counter(r['group'] for r in inventory.values())
    require(groups == {'candidate': 5691, 'eh': 7557, 'sqlite': 1074, 'thunk': 305, 'crt': 39},
            'Unexpected FP0 inventory')
    require(records.keys() == {va for va, r in inventory.items() if r['group'] == 'candidate'} and
            all(r['decompilation'] == inventory[va]['status'] for va, r in records.items()),
            'Missing or reclassified FP0 procedure')
    registrations = {int(r['id']): r['handler'] for r in rows(folder / 'handlers.tsv')}
    require(len(registrations) == 148 and registrations == {
        r['rpc']: va for va, r in records.items() if r['rpc'] is not None}, 'Registration mismatch')
    outcomes = [va for group in DISCREPANCIES.values() for va in group.split()]
    require(sorted('00' + va for va in outcomes) == sorted(
        va for va, r in records.items() if r['state'] == 'divergent'), 'Unreconciled FP1 discrepancy')
    for va, r in records.items():
        if r['state'] == 'unknown':
            require(r['follow_up'] and not r['direct_rpc_callers'], f'Unresolved direct target {va}')
        if r['state'] in ('partial', 'intentionally-different'):
            require(r['note'], f'Unexplained exception {va}')
        for link in r['source'] + r['related_tests']:
            require((ROOT / link.partition('#')[0]).is_file(), f'Missing FP1 link: {link}')
    edges = graph(folder, records)
    contracts = list(rows(ROOT / 'tools/tad_rpc.tsv'))
    require([int(r['id']) for r in contracts] == sorted(registrations), 'Missing or duplicate RPC')
    captures = capture_counts(capture)
    require(set(captures) == {int(r['id']) for r in contracts if 'index' in r['tests'].split()} and
            len(captures) == 24 and sum(captures.values()) == 52, 'Unexpected 61388 replay set')
    helpers = log_sites = 0
    for row in contracts:
        command = int(row['id'])
        start, *targets = ('00' + va for va in row['entries'].split())
        require(start == registrations[command] and len(set(targets)) == len(targets) and all(row.values()),
                f'Incomplete contract for RPC {command}')
        for test in row['tests'].split():
            require((ROOT / f'src/taddaemon/tests/diff_{test}.cpp').is_file(), f'Missing fixture: {test}')
        # Do not borrow the evidence of a different RPC by crossing its entry.
        seen = {start}
        pending = [start]
        for _ in range(6):
            layer = {dest for va in pending if va == start or records[va]['rpc'] is None
                     for _, _, dest in edges[va] if dest not in seen}
            seen.update(layer)
            pending = layer
        require(set(targets) <= seen, f'Unreachable helpers for RPC {command}: {set(targets) - seen}')
        helpers += len(targets)
        if writer := records[start].get('log_writer'):
            require(writer in targets and '0059ca50' in targets, f'Missing log path for RPC {command}')
            log_sites += sum(op == 'CALL' and dest == '0059ca50' for _, op, dest in edges[writer])
    require((helpers, log_sites) == (610, 64), 'Unexpected RPC evidence counts')
    print('FP1 states:', dict(Counter(r['state'] for r in records.values())))
    print('FP1 discrepancies:', {k: len(v.split()) for k, v in DISCREPANCIES.items()})
    print('Unknowns:', dict(Counter(r['follow_up'] for r in records.values() if r['state'] == 'unknown')))
    print('RPC scopes:', dict(Counter(r['scope'] for r in contracts)))
    print(f'{sum(map(len, edges.values()))} transfers, {helpers} helper paths, {log_sites} log sites, '
          f'{sum(captures.values())} captured replies for {len(captures)} commands')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('folder', type=Path, help='Local export after tad_inventory.py and tad_correspondence.py')
    parser.add_argument('capture', type=Path, help='Private stock.bin used by diff_index')
    args = parser.parse_args()
    review(args.folder, args.capture)
