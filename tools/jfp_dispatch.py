"""Retail-centric JFP1 dispatch candidates, not an initialized ABI or a body comparison.

Each export and RTTI label is a separate observation, even at the same table RVA.
Only an unambiguous full label (including subobject) and index select a rebuilt
pointer. Name conflicts are evidence, not verdicts: exports can be folded and
an import jump is recorded at its local thunk. Writable gaps need a live check.

Ghidra's rename log omits subobject offsets. Keep its aliases separately with
no rebuilt pointer; 'target-seen' means only that the retail RVA and index also
occur in a scanned table, not that the owner or the rebuilt method is known.
"""
from collections import defaultdict

from compare_vtables import PE, matches
from jfp_inventory import progress, rows


def _tables(pe):
    labels = defaultdict(list)
    for label, rva in pe.vtables(rtti=True):
        labels[rva].append(label)

    # Do not read through an adjacent table or map zero-fill onto the next section's bytes.
    tables = defaultdict(list)
    end = 1 << 32
    for rva in sorted(labels, reverse=True):
        for _, size, va, raw, _ in pe.secs:
            if va <= rva < va + size:
                count = (min(end, va + raw, va + size) - rva) // 4
                targets = tuple(pe.targets(rva, min(count, 256)))
                for label in labels[rva]:
                    tables[label].append((rva, targets, va in pe.writable))
                break
        else:
            raise ValueError(f'Unmapped table RVA {rva:#x}')
        end = rva
    return tables


def _role(label, index):
    # Layout hints from Plugin.h, Resource.h, Render3DCoreMaterials.h and KernelStandard.h.
    # A folded target can have a destructor name even in unrelated virtual slots.
    if label.startswith(('??_7', '.?A')):
        cls = label[4:].partition('@')[0].removeprefix('?$')
    else:
        cls = label.partition('<')[0].split('::')[-1]
    plugin = cls in ('PluginFactoryOf', 'PluginFactoryBase')
    resource = cls == 'ResourceTypeBase' or cls.endswith('ResourceType')
    material = 'Material' in cls and cls.endswith(('Plugin', 'PluginX', 'PluginTemplate'))
    if plugin or resource or material:
        if index == 2:
            return 'destructor'
        if index == 3 or (index == 5 and not plugin):
            return 'factory'
        return 'virtual'
    if cls in ('PluginType', 'PluginGroup') and index == 2:
        return 'destructor'
    if cls in ('ReferenceCount', 'PluginInstance') and index == 1:
        return 'destructor'
    return 'virtual'


def _historical(name, base):
    folder = progress.map_path('jet', name + '.dll').parent
    records = defaultdict(set)
    for suffix in ('.dll.tsv', '.tsv'):
        path = folder / ('vtnames_' + name + suffix)
        if path.is_file():
            for row in rows(path):
                target = int(row['entry'], 16) - base
                for slot in row['all_vftable_slots'].split(', '):
                    label, index = slot.rsplit('::vf', 1)
                    records[label, int(index)].add(target)
    return records


def slots(name, original, rebuilt, functions):
    """Yield table, slot, original RVA, rebuilt candidate RVA or None, evidence, role."""
    retail, local = PE(original), PE(rebuilt)
    peers = _tables(local)
    seen = set()
    for label, tables in _tables(retail).items():
        other = peers.get(label, ())
        for table, targets, _ in tables:
            for index, target in enumerate(targets):
                seen.add((target, index))
                candidate = None
                if len(tables) > 1 or len(other) > 1:
                    choices = ','.join(f'{rva:#x}' for rva, _, _ in other)
                    evidence = f'label-collision:retail={table:#x};rebuilt={choices}'
                elif not other:
                    evidence = 'missing-table'
                else:
                    _, entries, writable = other[0]
                    if index >= len(entries):
                        evidence = 'dynamic-candidate' if writable else 'missing-slot'
                    else:
                        candidate = entries[index]
                        left, right = retail.slot_name(target, True), local.slot_name(candidate, True)
                        evidence = 'static-candidate' if matches(left, right) else 'static-name-conflict'
                if target not in functions:
                    evidence += ';unmapped'
                yield label, index, target, candidate, evidence, _role(label, index)

    for (label, index), targets in _historical(name, retail.base).items():
        for target in sorted(targets):
            evidence = 'ghidra-target-seen' if (target, index) in seen else 'ghidra-only'
            if len(targets) > 1:
                evidence += ';label-collision'
            if target not in functions:
                evidence += ';unmapped'
            yield label, index, target, None, evidence, _role(label, index)
