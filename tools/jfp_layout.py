"""Index source layout constraints; not evidence of compilation or retail layout."""
import csv
from collections import Counter
import re

from jfp_inventory import LAB, MODULES, progress, require

JET = progress.ROOT / 'src/jet'
OUT = LAB.parent / 'jfp2'

# Public headers grouped by ABI family, not by every DLL that includes them.
HEADERS = {
    'Kernel': 'UId Version',
    'KernelStandard': 'Bitmap Config Math PString SmallTypes StringTables',
    'KernelResource': 'Resource',
    'RenderSystem': 'Geometry GfxLanguage Material Modifier RenderTypes Texture VertexFormats',
    'WaterSystem': 'FrameAnimation PNoise',
}


def owner(path):
    if path.parts[0] == 'tests':
        return 'fixtures'
    if path.parts[0] != 'include':
        return path.parts[1] if path.parts[1] in MODULES else 'shared'
    stem = path.stem
    if stem.startswith('Render3DCore'):
        return 'Render3DCore_7c'
    if stem.startswith('Water'):
        return 'WaterSystem_7c'
    for module, headers in HEADERS.items():
        if stem in headers.split():
            return module + '_7c'
    return stem + '_7c' if stem + '_7c' in MODULES else 'shared'


# The current headers use flat conjunctions. Preserve arithmetic, alternatives and
# symbolic comparisons as expressions, never assign their RHS to a single field.
LITERAL = re.compile(r'(sizeof|alignof|offsetof)\s*\(([^()]+)\)\s*==\s*(0[xX][\da-fA-F]+|\d+)[uUlL]*')
ASSERT = re.compile(r'^[ \t]*(JET_LAYOUT32|static_assert)\s*\((.*?)\)\s*;', re.M | re.S)

ALIGN = re.compile(r'(\balignas|\b__declspec\s*\(\s*align|#pragma\s+pack)\s*\(([^)]+)\)')


def constraints(text):
    text = re.sub(r'//[^\n]*|/\*.*?\*/', lambda m: ' ' + '\n' * m[0].count('\n'), text, flags=re.S)
    for match in ASSERT.finditer(text):
        line = text.count('\n', 0, match.start(1)) + 1
        macro, body = match.groups()
        body = re.sub(r',\s*"[^"]*"\s*$', '', ' '.join(body.split()))
        for term in re.split(r'\s*&&\s*', body):
            if not re.search(r'\b(?:sizeof|alignof|offsetof)\b', term):
                continue
            literal = LITERAL.fullmatch(term)
            if literal:
                kind, subject, value = literal.groups()
                yield line, macro, kind, subject, int(value, 0), term
            else:
                yield line, macro, 'expression', '', '', term
    for line, declaration in enumerate(text.splitlines(), 1):
        for match in ALIGN.finditer(declaration):
            keyword, value = match.groups()
            kind = 'pack' if keyword.startswith('#') else 'alignment'
            yield line, keyword, kind, '', int(value) if value.isdecimal() else '', ' '.join(declaration.split())


def main():
    records = []
    for path in JET.rglob('*'):
        if path.suffix not in {'.cpp', '.h'}:
            continue
        source = path.relative_to(JET)
        if source.parts[:2] in {('tests', 'x64'), ('tests', 'tni_allocator_probe.cpp')}:
            continue
        module = owner(source)
        for row in constraints(path.read_text(encoding='utf-8-sig')):
            records.append((module, source.as_posix(), *row))
    counts = Counter((row[0], row[4]) for row in records)
    kinds = ('sizeof', 'offsetof', 'alignof', 'expression', 'alignment', 'pack')
    require(records and sum(counts[m, k] for m in MODULES | {'shared', 'fixtures'} for k in kinds) == len(records),
            'unclassified layout records')
    OUT.mkdir(exist_ok=True)
    with (OUT / 'layout-constraints.tsv').open('w', encoding='utf-8', newline='') as stream:
        writer = csv.writer(stream, delimiter='\t', lineterminator='\n')
        writer.writerow(('owner', 'source', 'line', 'form', 'kind', 'subject', 'bytes', 'constraint'))
        writer.writerows(sorted(records))
    with (OUT / 'layout-summary.tsv').open('w', encoding='utf-8', newline='') as stream:
        writer = csv.writer(stream, delimiter='\t', lineterminator='\n')
        writer.writerow(('owner', *kinds))
        for module in sorted(MODULES | {'shared', 'fixtures'}):
            writer.writerow((module, *(counts[module, k] for k in kinds)))
    print(f'{len(records)} source constraints including fixtures; no ABI verdict')


if __name__ == '__main__':
    main()
