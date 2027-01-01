"""Validate the 61388 reference set and one isolated Ninja Win32 Release cohort."""
import csv
import hashlib
import os
from pathlib import Path
import re
import subprocess
import sys

import pefile
import progress

TOOLS = Path(__file__).resolve().parent
DATA = TOOLS / 'jfp'
SCRATCH = progress.ROOT / '.scratch'
RETAIL = SCRATCH / 'jfp0/originals/Trainz Simulator 2012/bin'
cohort = os.environ.get('JFP_COHORT', '')
if cohort and not re.fullmatch(r'[A-Za-z0-9_-]+', cohort):
    raise ValueError('JFP_COHORT must be a directory name under .scratch')
LAB = SCRATCH / cohort / 'jfp0'
BUILD = LAB / 'build'
MODULES = {m for m in progress.JET if progress.FOLDER[m] != 'not_loaded'}


def require(ok, message):
    if not ok:
        raise ValueError(message)


def rows(path):
    with path.open(encoding='utf-8-sig', newline='') as stream:
        yield from csv.DictReader(stream, delimiter='\t', quoting=csv.QUOTE_NONE)


def digest(path):
    with path.open('rb') as stream:
        return hashlib.file_digest(stream, 'sha256').hexdigest()


def catalog():
    probes = {}
    for group in ('core', 'standard', 'render', 'core3d', 'graphics', 'ui'):
        for row in rows(DATA / (group + '.tsv')):
            name = row['probe']
            require(None not in row and all(row.values()) and name not in probes, f'Invalid or duplicate probe: {name}')
            require(row['fixture'] in ('diff', 'special', 'diagnostic', 'paired', 'standalone'), name)
            require(row['module'] + '_7c' in MODULES, name)
            probes[name] = row
    ninja = (BUILD / 'build.ninja').read_text(encoding='utf-8')
    targets = set(re.findall(r'^build (\w+)\.exe:', ninja, re.M))
    require(targets == probes.keys(), f'Unreconciled probes: {targets ^ probes.keys()}')
    for name in targets:
        with pefile.PE(str(BUILD / (name + '.exe')), fast_load=True) as image:
            require(image.FILE_HEADER.Machine == 0x14c, name)
    return probes


def originals():
    modules = set()
    paths = set()
    for row in rows(DATA / 'originals.tsv'):
        path = RETAIL.parent / row['path']
        require(path not in paths and path.stat().st_size == int(row['bytes']) and digest(path) == row['sha256'], path)
        paths.add(path)
        if not row['map_sha256']:
            continue
        name = path.stem
        modules.add(name)
        fmap = progress.map_path('jet', path.name)
        require(digest(fmap) == row['map_sha256'], fmap)
        with pefile.PE(str(path), fast_load=True) as image:
            image.parse_data_directories(directories=[0])
            exports = {(s.ordinal, s.address, s.name.decode()) for s in image.DIRECTORY_ENTRY_EXPORT.symbols}
            tsv = rows(LAB / 'exports' / (name + '.tsv'))
            require(exports == {(int(r['ordinal']), int(r['rva'], 16), r['mangled']) for r in tsv}, path)
            require({s for _, _, s in exports} == set(progress.owned_names(name)), name)
            addresses = {address + image.OPTIONAL_HEADER.ImageBase for _, address, _ in exports}
        functions = list(rows(fmap))
        bodies = [f for f in functions if f['thunk'] == 'false']
        observed = (len(exports), len(bodies), len(functions) - len(bodies),
                    sum(int(f['entry'], 16) not in addresses for f in bodies),
                    sum(f['name'].startswith(('Unwind@', 'Catch@', 'Catch_All@')) for f in bodies))
        require(observed == tuple(int(row[k]) for k in ('exports', 'non_thunk', 'thunk', 'without_export', 'eh_prefix')), name)
    require(modules == MODULES, f'Unreconciled modules: {modules ^ MODULES}')
    return len(paths)


def audit(name, folder):
    dll = BUILD / (name + '.dll')
    linkmap = dll.with_suffix('.map')
    with linkmap.open(encoding='ascii', errors='replace') as stream:
        header = [next(stream).strip() for _ in range(3)]
    with pefile.PE(str(dll), fast_load=True) as image:
        require(image.FILE_HEADER.Machine == 0x14c and header[0] == name and
                int(header[2].split()[2], 16) == image.FILE_HEADER.TimeDateStamp, linkmap)
        image.parse_data_directories(directories=[0, 1, 13])
        require(not any(s.forwarder for s in image.DIRECTORY_ENTRY_EXPORT.symbols), dll)
        for table in ('DIRECTORY_ENTRY_IMPORT', 'DIRECTORY_ENTRY_DELAY_IMPORT'):
            for entry in getattr(image, table, []):
                require(b'_orig' not in entry.dll.lower(), (dll, entry.dll))

    def scan(tag, tool, *args, warning=None):
        log = folder / f'{name}-{tag}.log'
        result = subprocess.run([sys.executable, TOOLS / tool, *args], stdout=subprocess.PIPE)
        log.write_bytes(result.stdout)
        require(result.returncode == 0 or (result.returncode == 1 and warning and warning in result.stdout), log)
        return result.stdout.decode(errors='replace')

    scan('exports', 'check_exports.py', dll, LAB / 'exports' / (name + '.tsv'), '--forbid-dll', name + '_orig.dll')
    thunks = scan('thunks', 'check_thunks.py', dll, warning=b'THUNK ')
    result = [name, digest(dll), digest(linkmap), thunks.count('THUNK ')]
    for tag, options in [('static', []), ('names', ['--local-names']), ('rtti', ['--local-names', '--rtti'])]:
        text = scan(tag, 'compare_vtables.py', RETAIL / dll.name, dll, '256', *options, warning=b' differ')
        result.extend((text.count(' differ'), text.count(' slots,')))
    return result


def main():
    print(f'{originals()} verified inputs; {len(catalog())} Win32 probes')
    logs = LAB / 'scans'
    logs.mkdir(exist_ok=True)
    report = [audit(m, logs) for m in sorted(MODULES)]
    with (logs / 'abi.tsv').open('w', encoding='utf-8', newline='') as out:
        writer = csv.writer(out, delimiter='\t', lineterminator='\n')
        writer.writerow(['module', 'dll_sha256', 'link_map_sha256', 'iat_jumps', 'static_diff', 'static',
                         'names_diff', 'names', 'rtti_diff', 'rtti'])
        writer.writerows(report)
    print(f'{len(report)} DLLs: exports and loader checks passed; review IAT jumps and table candidates in {logs}')


if __name__ == '__main__':
    main()
