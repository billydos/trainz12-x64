"""JFP2.9: build a private Jet project, then export its saved Programs read-only."""
import argparse
from collections import defaultdict
from pathlib import Path
import re
import shutil
import subprocess

from jfp_inventory import DATA, LAB, MODULES, RETAIL, originals, progress, require, rows
from jfp_map import OUT as MAP

ROOT = progress.ROOT
PROJECT = ROOT / 'build32-jfp29'
OUT = LAB.parent / 'jfp29'
HASHES = {Path(r['path']).stem: r['sha256'] for r in rows(DATA / 'originals.tsv') if r['map_sha256']}
SCRIPTS = ('JfpJet', 'FixCdeclMembers', 'NameVtableFunctions', 'ExportFunctionStats', 'DecompileAll')
BASE = 0x10000000


def signatures():
    groups = defaultdict(list)
    for r in rows(LAB.parent / 'jfp2/signatures.tsv'):
        groups[r['module'], int(r['retail'], 16)].append(r)
    require(len(groups) == 9033 and sum(map(len, groups.values())) == 10743, 'Run jfp_signatures.py')
    return groups


def abi(group):
    observed = {(r['convention'], r['this_hint']) for r in group}
    if not observed:
        return ''
    if len(observed) > 1:
        return 'mixed'
    cc, receiver = observed.pop()
    return cc if receiver in ('', 'unknown') else cc + ':' + receiver


def seeds(module, groups):
    mapped = {int(r['rva'], 16): r for r in rows(MAP / module / 'functions.tsv')}
    extra = {int(r['rva'], 16): r for r in rows(MAP / module / 'outside-map.tsv')}
    require(mapped.keys().isdisjoint(extra), module)
    for addr in sorted(mapped.keys() | extra.keys()):
        if addr in mapped:
            note = mapped[addr]['contracts']
        else:
            record = extra[addr]
            # Unmapped branches can land inside other functions. Never force a split.
            if not record['contract'] and not record['reason'].startswith('static_'):
                continue
            note = record['contract'] or record['evidence']
        yield f'{BASE + addr:08x}\t{abi(groups.get((module, addr), []))}\t{note}\n'


def prepare():
    groups = signatures()
    members = {r['name'] for group in groups.values() for r in group
               if r['convention'] == 'cdecl' and r['this_hint'] == 'esp+4'}
    (OUT / 'cdecl.txt').write_text('\n'.join(sorted(members)), encoding='utf-8')
    for m in sorted(MODULES):
        folder = OUT / (m + '.dll')
        folder.mkdir(exist_ok=True)
        (folder / 'sha256.txt').write_text(HASHES[m], encoding='ascii')
        with (folder / 'seeds.tsv').open('w', encoding='utf-8', newline='') as stream:
            stream.writelines(seeds(m, groups))
        with (folder / 'lookup.txt').open('w', encoding='ascii') as stream:
            for name in ('functions', 'outside-map'):
                for row in rows(MAP / m / (name + '.tsv')):
                    stream.write(f"{BASE + int(row['rva'], 16):08x}\n")


def check_log(action):
    log = (OUT / f'{action}.log').read_text(encoding='utf-8', errors='replace')
    markers = re.findall(r'JFP end (\w+) (\w+)\.dll ([0-9a-fA-F]{64})', log)
    expected = [(action, m, HASHES[m]) for m in MODULES]
    require(sorted((a, m, h.lower()) for a, m, h in markers) == sorted(expected), f'Incomplete {action} log')
    require(not re.search(r'^ERROR\s|CDECLFIX skip ', log, re.M), f'Check {action}.log')
    if action == 'annotate':
        saved = re.findall(r'Save succeeded for processed file: /(\w+)\.dll ', log)
        require(sorted(saved) == sorted(MODULES), 'Incomplete annotation saves')
        for step in ('CDECLFIX', 'VTNAMES'):
            require(sorted(re.findall(rf'{step} (\w+)\.dll ', log)) == sorted(MODULES), step)
    return log


def run(action, headless):
    originals()
    require(set(HASHES) == MODULES, 'Unexpected module set')
    OUT.mkdir(exist_ok=True)
    cmd = [headless.resolve(), PROJECT, 'Jet61388']
    if action == 'import':
        PROJECT.mkdir()
        cmd += ['-import', *(RETAIL / (m + '.dll') for m in sorted(MODULES)), '-max-cpu', '6']
    else:
        require((PROJECT / 'Jet61388.gpr').is_file(), 'Missing Jet61388 project')
        scripts = OUT / 'scripts'
        scripts.mkdir(exist_ok=True)
        for name in SCRIPTS:
            shutil.copyfile(ROOT / 'ghidra_scripts' / (name + '.java'), scripts / (name + '.java'))
        if action == 'annotate':
            require(not (OUT / 'annotate.log').exists(), 'Do not re-annotate an existing project')
            prepare()
        else:
            check_log('annotate')
            cmd += ['-readOnly']
        cmd += ['-process', '-noanalysis', '-scriptPath', scripts, '-postScript', 'JfpJet.java', action, OUT]
    log = OUT / ('analysis.log' if action == 'import' else action + '.log')
    print(action, log, flush=True)
    with log.open('wb') as stream:
        subprocess.run(cmd, check=True, stdin=subprocess.DEVNULL, stdout=stream, stderr=subprocess.STDOUT)
    if action == 'import':
        text = log.read_text(encoding='utf-8', errors='replace')
        saved = re.findall(r'Save succeeded for: /(\w+)\.dll ', text)
        require(sorted(saved) == sorted(MODULES) and text.count('Import succeeded') == len(MODULES)
                and text.count('Analysis succeeded') == len(MODULES) and (PROJECT / 'Jet61388.gpr').is_file(), log)
    else:
        check_log(action)
    print(action, len(MODULES), 'programs')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('action', choices=('import', 'annotate', 'export'))
    parser.add_argument('headless', type=Path, help='path to analyzeHeadless.bat')
    args = parser.parse_args()
    run(args.action, args.headless)
