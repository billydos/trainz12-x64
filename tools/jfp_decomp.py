"""Index JFP2.9 dumps by DLL and RVA. Never treat a Ghidra label as a proven C++ target."""
from collections import Counter, defaultdict
import re

from jfp_ghidra import BASE, HASHES, MAP, MODULES, OUT, abi, check_log, signatures
from jfp_inventory import DATA, digest, progress, require, rows
from jfp_map import join, write

HEADER = re.compile(r'^// ==== ([0-9a-f]{8})  (.*?)  \[(\w+), (\d+) bytes\]$', re.M)


def records(path, field):
    result = {}
    for number, row in enumerate(rows(path), 2):
        key = int(row[field], 16) - (BASE if field == 'entry' else 0)
        require(key >= 0 and key not in result and None not in row, (path, number))
        result[key] = dict(row, line=number)
    return result


def blocks(path, stats, log):
    text = path.read_text(encoding='utf-8')
    headers = list(HEADER.finditer(text))
    expected = [addr for addr, r in stats.items() if r['thunk'] == 'false']
    require(expected and [int(h[1], 16) - BASE for h in headers] == expected, path)
    diagnostics = defaultdict(list)
    for va, message in re.findall(r'WARN\s+Decompiling ([0-9a-f]{8}): (.*)', log):
        diagnostics[int(va, 16) - BASE].append(message.strip())
    result = {}
    line, previous, failed = 1, 0, set()
    for i, h in enumerate(headers):
        key = expected[i]
        row = stats[key]
        require(h[4] == row['size'] and h[3] == row['source'], (path, h[0]))
        line += text.count('\n', previous, h.start())
        previous = h.start()
        end = headers[i + 1].start() if i + 1 < len(headers) else len(text)
        body = text[h.end():end].rstrip()
        issues = diagnostics[key]
        if body.lstrip().startswith('// DECOMPILE FAILED:'):
            issues.append(body.strip())
            failed.add(key)
            status = 'failed'
        else:
            require('{' in body and body.endswith('}'), (path, h[0], 'incomplete C output'))
            issues.extend(re.findall(r'/\* WARNING.*?\*/|// DECOMPILE WARNING:[^\n]*', body, re.S))
            status = 'warnings' if issues else 'emitted'
        result[key] = (line, line + body.count('\n'), h[2], status, join(' '.join(t.split()) for t in issues))
    require(diagnostics.keys() == result.keys(), (path, 'unmapped warning'))
    require(f'DECOMP {path.stem} ok={len(expected) - len(failed)} failed={len(failed)} ' in log, path)
    require({int(r['entry'], 16) - BASE for r in rows(path.parent / 'failed-flow.tsv')} == failed,
            (path, 'failed instruction traces'))
    return result


def convention(group, actual):
    want = abi(group)
    if want in ('', 'mixed', 'unknown'):
        return want
    if not actual:
        return 'no-body'
    cc, _, receiver = want.partition(':')
    if actual['convention'] != '__' + cc:
        return 'convention-conflict'
    if receiver == 'esp+4' and actual['first'] != 'this':
        return 'missing-this'
    return 'consistent'


def module_index(module, groups, log):
    dll = module + '.dll'
    folder = OUT / dll
    dump = folder / (dll + '.c')
    stats = records(folder / (dll + '.functions.tsv'), 'entry')
    actual = records(folder / 'abi.tsv', 'entry')
    owners = records(folder / 'owners.tsv', 'entry')
    jumps = records(folder / 'jumps.tsv', 'entry')
    require(jumps.keys() == {a for a, r in stats.items() if r['thunk'] == 'true'}, module)
    reviewed = defaultdict(list)
    for r in rows(DATA / 'correspondence.tsv'):
        if r['module'] + '_7c' == module:
            reviewed[int(r['original_rva'], 16)].append(f"{progress.FOLDER[module]}/{module}/{r['source_symbol']}")
    mapped = records(MAP / module / 'functions.tsv', 'rva')
    other = records(MAP / module / 'outside-map.tsv', 'rva')
    data = blocks(dump, stats, log)
    require(actual.keys() == data.keys(), (module, 'missing prototypes'))
    require(not owners.keys() & stats.keys() and owners.keys() <= mapped.keys() | other.keys(), module)
    slots = defaultdict(list)
    for row in rows(MAP / module / 'slots.tsv'):
        slots[int(row['retail'], 16)].append(row['table'] + '[' + row['index'] + ']')
    require(slots.keys() <= mapped.keys() | other.keys(), (module, 'slot outside index'))
    totals = Counter()
    index, issues = [], []
    for key in sorted(mapped.keys() | other.keys() | stats.keys()):
        old, fresh, off = mapped.get(key, {}), stats.get(key, {}), other.get(key, {})
        group = groups.get((module, key), [])
        proto = actual.get(key, {})
        check = convention(group, proto)
        kind = 'map' if old else 'outside' if off else 'new'
        status = 'missing' if not fresh else 'thunk'
        first, last, name, status, message = data.get(key, ('', '', '', status, ''))
        owner = ''
        if key in owners:
            owner = int(owners[key]['owner'], 16) - BASE
            first, last, name, _, _ = data[owner]
            status, message = 'inside', f'In body at {owner:#x}'
            owner = hex(owner)
        elif status == 'missing':
            message = off.get('reason') or 'No function at historical entry'
        parents = old.get('parents', '')
        parent_files = join(mapped[int(p, 16)]['local_objects'] for p in parents.split(' | ')
                            if p and mapped[int(p, 16)]['local_objects'])
        changes = []
        if old and fresh:
            if old['bytes'] != fresh['size']:
                changes.append('size')
            if (old['category'] == 'thunk') != (status == 'thunk'):
                changes.append('thunk')
            if (old['namespace'], old['name']) != (fresh['namespace'], fresh['name']):
                changes.append('label')
        if check not in ('', 'consistent'):
            changes.append(check)
        totals[status] += 1
        totals[kind] += 1
        if status in ('failed', 'missing', 'inside', 'warnings') or changes:
            issues.append((module, hex(key), status, join(changes), message or off.get('evidence', '')))
        index.append((module, hex(key), f'{BASE + key:08x}', kind, status, first, last,
                      name or fresh.get('name', ''), fresh.get('size', ''), old.get('line', off.get('line', '')),
                      old.get('category', off.get('reason', '')), old.get('namespace', ''), old.get('name', ''),
                      old.get('contracts', off.get('contract', '')), old.get('link', ''), old.get('local_objects', ''),
                      old.get('mentions', ''), parents, old.get('thunk_import') or old.get('thunk_target')
                      or jumps.get(key, {}).get('target', ''),
                      join(slots[key]), join(r['name'] for r in group), abi(group), proto.get('convention', ''),
                      proto.get('first', ''), check, join(changes), owner, join(reviewed[key]), parent_files))
    summary = (module, HASHES[module], digest(dump), len(stats), len(mapped), len(other), totals['new'],
               totals['emitted'], totals['warnings'], totals['failed'], totals['missing'], totals['inside'], totals['thunk'])
    return index, issues, summary


def main():
    check_log('annotate')
    log = check_log('export')
    groups = signatures()
    index, issues, summary = [], [], []
    for m in sorted(MODULES):
        start = log.index(f'JFP begin export {m}.dll')
        end = log.index(f'JFP end export {m}.dll', start)
        catalog, review, counts = module_index(m, groups, log[start:end])
        index.extend(catalog)
        issues.extend(review)
        summary.append(counts)
    require(sum(s[4] for s in summary) == 20219, 'Incomplete JFP1 maps')
    require(sum(bool(r[21]) for r in index) == len(groups), 'Missing public entries')
    write(OUT / 'index.tsv', 'module rva va origin status c_line c_end ghidra size jfp1_line category namespace '
          'name contracts link local_objects mentions parents thunk slots exports expected convention first abi changes '
          'owner_rva reviewed_source parent_objects', index)
    write(OUT / 'issues.tsv', 'module rva status changes diagnostic', issues)
    write(OUT / 'summary.tsv', 'module dll_sha256 dump_sha256 functions mapped outside new emitted warnings failed '
          'missing inside thunks', summary)
    print(len(index), 'addresses:', dict(Counter((r[3], r[4]) for r in index)))
    print('Public ABI:', dict(Counter(r[24] for r in index if r[21])))
    print('Review:', dict(Counter(t for r in issues for t in r[3].split(' | ') if t)))
    print(OUT)


if __name__ == '__main__':
    main()
