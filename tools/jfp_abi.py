"""JFP2.4–5: reconcile JFP1 labels, live targets and split exports. No inferred passes."""
from collections import Counter, defaultdict
import os
from pathlib import Path
import shutil
import struct
import subprocess
import tempfile

from compare_vtables import PE
from jfp_dispatch import _tables
from jfp_inventory import BUILD, DATA, LAB, MODULES, RETAIL, digest, require, rows
from jfp_map import OUT as MAP, hx, join, write
from jfp_run import stage

OUT = LAB.parent / 'jfp2'
DISPLAYS = {'.?AVDisplayDirectX9@Jet@@@0': 'DirectX9', '.?AVDisplayOpenGL@Jet@@@0': 'StdOpenGL',
            '.?AVDisplayOpenGLXTerm@Jet@@@0': 'XTermOpenGL'}
INPUTS = {'.?AVForceEffectDirectX@Jet@@@0': 'effect', '.?AVDirectXJoystick@Jet@@@0': 'joystick',
          '.?AVDirectXMouse@Jet@@@0': 'mouseData', '.?AVDirectXKeyboard@Jet@@@0': 'keyData'}


def images(root, hashes):
    images, tables = {}, {}
    for module in sorted(MODULES):
        path = root / (module + '.dll')
        require(digest(path) == hashes[module], path)
        images[module] = pe = PE(path)
        for name, entries in _tables(pe).items():
            require(len(entries) == 1, (module, name, 'ambiguous table'))
            tables[module, name] = entries[0]
    return images, tables


def plan(old, new, vb):
    queries = [[], []]
    links = {}
    for key, (rva, targets, _) in old.items():
        module, name = key
        n = len(targets)
        peer = new.get(key)
        link = 'label'
        if name in DISPLAYS:
            link = 'factory'
        elif not peer:
            aliases = {new[m, k] for (m, k), t in old.items() if m == module and t[0] == rva
                       and k.startswith('??_7') and (m, k) in new}
            if len(aliases) == 1:
                peer, = aliases
                link = 'export-alias'
            else:
                link = 'other-owner-label' if any(k == name for m, k in new) else 'no-table'
        links[key] = link
        for side, entry in enumerate((old[key], peer)):
            if not entry and link != 'factory':
                continue
            addr = entry[0] if entry else 0
            count = n if link == 'factory' or entry[2] else min(n, len(entry[1]))
            if count:
                queries[side].append((key, addr, count, DISPLAYS.get(name, 'slots')))
            if name in INPUTS:
                queries[side].append((key, addr, 0, INPUTS[name]))
    for key, addresses in vb.items():
        for side, addr in enumerate(addresses):
            # VertexProgramBasic's primary vbptr reaches both ReferenceCount and VertexProgram.
            words = 3 if key[1] == '??_8VertexProgramBasic@Jet@@7B01@@' else 2
            queries[side].append((key, addr, words, 'vb'))
    return links, queries


def capture(mode, queries, hashes):
    commands = [m + '.dll' for m in sorted(MODULES)] + ['end']
    commands.extend(f'{i} {m}.dll {addr:x} {n} {action}' for i, ((m, _), addr, n, action) in enumerate(queries))
    with tempfile.TemporaryDirectory(dir=OUT) as tmp:
        folder = Path(tmp) / 'bin'
        folder.mkdir()
        stage(folder, dict(probe='graphics_plugins', module='RenderDirectX9', fixture='paired'), mode)
        for m in MODULES:
            require(digest(folder / (m + '.dll')) == hashes[m], m)
        require(not list(folder.glob('*_orig.dll')), folder)
        exe = shutil.copy(OUT / 'jfp_live.exe', folder)
        env = {k: os.environ[k] for k in ('SystemRoot', 'WINDIR', 'COMSPEC')}
        env.update(PATH=env['SystemRoot'] + '\\System32', TEMP=tmp, TMP=tmp)
        run = subprocess.run([exe, mode], cwd=folder, env=env, input=('\n'.join(commands) + '\n').encode(),
                             capture_output=True, timeout=30, creationflags=subprocess.CREATE_NO_WINDOW)
        (OUT / f'{mode}.live.log').write_bytes(run.stdout)
        (OUT / f'{mode}.live.err').write_bytes(run.stderr)
        require(run.returncode == 0, (mode, run.returncode, run.stderr[-512:]))
    lines = run.stdout.decode('mbcs').splitlines()
    require(lines and lines[-1] == 'complete', mode)
    slots, words, loaded, calls = {}, {}, set(), []
    for line in lines[:-1]:
        kind, *args = line.split('\t')
        if kind == 'module':
            loaded.add(args[0])
        elif kind == 'slot':
            key, addr, n, action = queries[int(args[0])]
            index = int(args[2])
            require((not addr or int(args[1], 16) == addr) and 0 <= index < n, (key, line))
            slots[key, index] = tuple(args[1:2] + args[3:])
        elif kind == 'vb':
            key, _, n, action = queries[int(args[0])]
            require(action == 'vb' and len(args) == n + 1, line)
            words[key] = tuple(map(int, args[1:]))
        else:
            calls.append(line)
    require(loaded == set(commands[:len(MODULES)]), loaded)
    require(len(slots) == sum(q[2] for q in queries if q[3] != 'vb'), mode)
    require(Counter(x.split('\t')[0] for x in calls if not x.startswith('command\t')) ==
            {'result': 5, 'effect': 4, 'enumerate': 2}, calls)
    if mode == 'retail':
        require([int(s.split()[1]) for s in calls if s.startswith('command')] == [2, 1, 4, 8, 32, 16]
                and 'enumerate\t8\t7\t18' in calls and 'effect\t1\t1\t1' in calls, calls)
    print(mode, len(slots), 'slot observations;', '; '.join(calls))
    return slots, words


def target(images, value):
    dll, _, rva = value.partition(':')
    if not rva:
        return '', set(), dll
    module = dll.removesuffix('.dll')
    if module not in images:
        return module, set(), 'external'
    pe, addr = images[module], int(rva, 16)
    offset = pe.off(addr)
    code = pe.d[offset:offset + 7]
    for prefix, result in ((b'\x33\xc0', 'eax0'), (b'\x32\xc0', 'al0'), (b'\xd9\xee', 'fldz'), (b'', 'void')):
        if code.startswith(prefix):
            tail = code[len(prefix):]
            if tail.startswith((b'\xc3', b'\xc2')):
                pop = 0 if tail[0] == 0xc3 else int.from_bytes(tail[1:3], 'little')
                return module, pe.names_by_rva.get(addr, set()), f'{result}/ret{pop}'
    return module, pe.names_by_rva.get(addr, set()), 'body'


def compare(a, b):
    left, x, f = a
    right, y, g = b
    if not left or not right:
        return 'not-code'
    if left != right:
        return 'owner-change'
    if f == 'external':
        return 'external'
    if f != g:
        return 'shape-change'
    if x & y:
        return 'shared-name' if len(x) == len(y) == 1 else 'alias-candidate'
    return 'disjoint-names' if x and y else 'owner-only'


def reconcile(old, new, links, images, captures):
    tables, slots = [], []
    for module in sorted(MODULES):
        by_table = defaultdict(list)
        for row in rows(MAP / module / 'slots.tsv'):
            if not row['evidence'].startswith('ghidra-'):
                by_table[row['table']].append(row)
        for name, records in by_table.items():
            key = module, name
            origin, targets, _ = old[key]
            require(len(records) == len(targets), key)
            counts, live = Counter(), Counter()
            for i, row in enumerate(records):
                status = row['evidence'].split(';')[0]
                require(i == int(row['index']) and int(row['retail'], 16) == targets[i], row)
                counts[status] += 1
                a = captures[0][0][key, i]
                b = captures[1][0].get((key, i))
                left = target(images[0], a[2])
                right = target(images[1], b[2]) if b else ('', set(), '')
                result = compare(left, right) if b else 'unpaired'
                live[result] += 1
                slots.append((module, name, i, status, links[key], result, *a, left[2], *(b or ('', '', '')), right[2],
                              join(left[1] & right[1])))
            different = counts['static-candidate'] != len(records)
            tables.append((module, name, hx(origin), hx(new[key][0]) if key in new else '', len(records),
                           int(different), links[key], dict(counts), dict(live),
                           join(m for m, k in new if k == name and m != module)))
    write(OUT / 'tables.tsv', 'module table retail local count different link static live alternatives', tables)
    write(OUT / 'live.tsv', 'module table index static link result retail_table retail_raw retail_target retail_shape '
          'local_table local_raw local_target local_shape common_names', slots)
    print(len(tables), 'tables; static differences', dict(Counter(t[6] for t in tables if t[5])))
    print('live', dict(Counter(s[5] for s in slots)))
    print('name conflicts', dict(Counter((s[9], s[13]) for s in slots if s[3] == 'static-name-conflict')))


def splits(exports, vb, images, captures):
    groups, values = defaultdict(list), []
    for m, r in exports:
        if int(r['local_targets']) > 1:
            groups[m, r['retail']].append(r)
    for key, addrs in vb.items():
        m, name = key
        raw = []
        for side, addr in enumerate(addrs):
            pe = images[side][m]
            n = len(captures[side][1][key])
            raw.append(struct.unpack_from('<' + 'i' * n, pe.d, pe.off(addr)) if any(
                va <= addr and addr + 4 * n <= va + size for _, _, va, size, _ in pe.secs) else None)
        a, b = [c[1][key] for c in captures]
        values.append((m, name, *map(hex, addrs), *raw, a, b, int(a == b)))
    write(OUT / 'vb.tsv', 'module name retail local retail_file local_file retail_words local_words equal', values)
    sigs = {(r['module'], r['name']): r for r in rows(OUT / 'signatures.tsv') if 'split' in r['flags'].split()}
    result = []
    for (m, addr), members in groups.items():
        names = [r['name'] for r in members]
        if (m, names[0]) in vb:
            status = 'vb-prefix-equal' if all(captures[0][1][m, n] == captures[1][1][m, n] for n in names) else 'vb-different'
        else:
            pops = {sigs[m, n]['comparison'] for n in names}
            status = 'different-pop' if 'different-pop' in pops else 'unknown-pop' if 'unknown' in pops else 'same-pop'
        result.append((m, addr, len(names), len({r['local'] for r in members}), status, join(r['role'] for r in members),
                       join(r['local'] + ':' + r['name'] for r in members)))
    write(OUT / 'splits.tsv', 'module retail names local_count status roles targets', result)
    print('split groups', dict(Counter(r[4] for r in result)), 'vb prefixes', sum(r[-1] for r in values), '/', len(values))


def main():
    hashes = [{Path(r['path']).stem: r['sha256'] for r in rows(DATA / 'originals.tsv') if r['map_sha256']},
              {r['module']: r['dll_sha256'] for r in rows(LAB / 'scans/abi.tsv')}]
    retail, old = images(RETAIL, hashes[0])
    local, new = images(BUILD, hashes[1])
    exports = [(m, r) for m in sorted(MODULES) for r in rows(MAP / m / 'exports.tsv')]
    vb = {(m, r['name']): tuple(int(r[s], 16) for s in ('retail', 'local')) for m, r in exports if r['role'] == 'vbtable'}
    links, queries = plan(old, new, vb)
    captures = [capture(mode, queries[i], hashes[i]) for i, mode in enumerate(('retail', 'solo'))]
    reconcile(old, new, links, (retail, local), captures)
    splits(exports, vb, (retail, local), captures)


if __name__ == '__main__':
    main()
