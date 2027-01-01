"""Run the JFP0 probe catalog, never the game. Process outcomes are not parity verdicts."""
import csv
import ctypes
from datetime import datetime, timezone
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile
import time

from jfp_inventory import BUILD, LAB, MODULES, RETAIL, SCRATCH, catalog, digest, originals, require, rows

ASSETS = SCRATCH / 'game61388/game'
PAIR = {'InterfaceSystem', 'InterfaceResources'}
DEBUG = {'DebugSupport', 'DebugInterface'}
VARIANTS = {
    'diff_rdx9_texture': [('autogen', '. autogen')],
    'diff_rdx9_formats': [('reverse', '. reverse'), ('all', '. all')],
    'diff_rs_u11': [('live', '. live')],
    'diff_rs_u6': [('noreg', '. 300 {textures}/local')],
    'diff_rs_u7': [('noreg', '. 500')],
    'diff_ws_u5': [('solo', '. --standalone')],
    'diff_r3d_u11': [('solo', '. --standalone')],
    'diff_r3d_u9b_rem': [('solo', '. --standalone')],
    'diff_ui_font': [('solo', '--standalone')],
    'rogl_texture_smoke': [('retail-cg', '--retail-cg')],
}


def stage(folder, row, mode):
    name, primary = row['probe'], row['module']
    targets = PAIR if primary in PAIR else DEBUG if primary in DEBUG else {primary}
    if mode == 'retail':
        targets = set()
    if mode == 'solo' or row['fixture'] == 'standalone':
        targets = {m.removesuffix('_7c') for m in MODULES}
    if mode == 'retail-on-local':
        targets = {m.removesuffix('_7c') for m in MODULES} - targets
    for module in MODULES:
        src = BUILD if module.removesuffix('_7c') in targets else RETAIL
        shutil.copyfile(src / (module + '.dll'), folder / (module + '.dll'))
    if mode == 'retail-cg':
        shutil.copyfile(RETAIL / 'RenderOpenGL_7c.dll', folder / 'RenderOpenGL_7c_orig.dll')
    elif row['fixture'] in ('diff', 'special', 'diagnostic') and mode != 'solo':
        aliases = set(targets)
        if primary == 'Render3DCore' and row['fixture'] == 'special':
            aliases.update(('KernelStandard', 'Kernel', 'KernelResource', 'KernelResources', 'RenderSystem', 'Render2DCore'))
        if name in ('diff_r3d_u9a', 'diff_r3d_u9b', 'diff_ws_u5', 'diff_ws_u8a'):
            aliases.add('RenderSystem')
        if name == 'diff_ws_u8a':
            aliases.add('KernelStandard')
        for alias in aliases:
            shutil.copyfile(RETAIL / (alias + '_7c.dll'), folder / (alias + '_7c_orig.dll'))
    for path in BUILD.glob('*.map'):
        shutil.copyfile(path, folder / path.name)
    for filename in ('cg.dll', 'cgGL.dll', 'ijl10.dll', 'Lexer_7c.dll', 'DSMoviePlayer_7c.dll', 'VFWMoviePlayer_7c.dll'):
        shutil.copyfile(RETAIL / filename, folder / filename)
    shutil.copytree(RETAIL / 'Microsoft.VC80.CRT', folder / 'Microsoft.VC80.CRT')
    if name != 'diff_ui_region_props' and mode != 'noreg':
        shutil.copyfile(RETAIL / 'plugins.ini', folder / 'plugins.ini')
    if name in ('diff_rs_u2b', 'diff_rs_u3'):  # Shader strings are read as data.
        shutil.copyfile(RETAIL / 'trainz.exe', folder / 'trainz.exe')
    if name == 'diff_ks_filesub':
        for archive in ('Base.ja', 'Data.ja'):
            shutil.copyfile(RETAIL.parent / archive, folder.parent / archive)
    shutil.copyfile(BUILD / (name + '.exe'), folder / (name + '.exe'))


def invoke(logs, row, mode, arguments):
    name = row['probe']
    base = logs / f'{name}-{mode}'
    with tempfile.TemporaryDirectory(dir=LAB) as root:
        folder = Path(root) / 'bin'
        folder.mkdir()
        stage(folder, row, mode)
        args = [] if arguments == '-' else [a.format(bin=folder, assets=ASSETS, textures=ASSETS / 'UserData')
                                             for a in arguments.split()]
        env = {k: os.environ[k] for k in ('SystemRoot', 'WINDIR', 'COMSPEC')}
        env.update(TEMP=root, TMP=root, PATH=str(Path(env['SystemRoot']) / 'System32'))
        command = [str(folder / (name + '.exe')), *args]
        start = time.monotonic()
        with base.with_suffix('.out').open('wb') as stdout, base.with_suffix('.err').open('wb') as stderr:
            try:
                code = subprocess.run(command, cwd=folder, env=env, stdin=subprocess.DEVNULL, stdout=stdout,
                                      stderr=stderr, timeout=180, creationflags=subprocess.CREATE_NO_WINDOW).returncode
            except subprocess.TimeoutExpired:
                code = 'timeout'
        elapsed = round(time.monotonic() - start, 3)
        output = base.with_suffix('.out')
        if 'output.txt' in args:
            output = base.with_suffix('.txt')
            if (folder / 'output.txt').exists():
                shutil.copyfile(folder / 'output.txt', output)
        comparison = output.read_bytes() if row['fixture'] == 'paired' and output.exists() else None
        return code, elapsed, comparison


def run(logs, row, mode, args):
    paired = row['fixture'] == 'paired'
    if mode == 'local-deps':
        sides = ('retail-on-local', 'solo')
    else:
        sides = ('retail', 'local') if paired else (mode,)
    runs = [invoke(logs, row, side, args) for side in sides]
    codes = ','.join(str(r[0]) for r in runs)
    seconds = round(sum(r[1] for r in runs), 3)
    if any(r[0] for r in runs):
        status = 'timeout' if 'timeout' in codes else 'nonzero'
    elif paired:
        status = 'equal' if runs[0][2] and runs[0][2] == runs[1][2] else 'different'
    else:
        status = 'exit-zero'
    return [row['probe'], 'pair' if paired and mode == 'base' else mode, args, codes, seconds, status]


def main(names):
    originals()
    probes = catalog()
    require(len(names) == len(set(names)), 'Duplicate probe would overwrite evidence')
    require(not set(names) - probes.keys(), f'Unknown probes: {set(names) - probes.keys()}')
    cohort = {r['module']: r for r in rows(LAB / 'scans/abi.tsv')}
    require(cohort.keys() == MODULES, 'Run jfp_inventory.py first')
    for name, row in cohort.items():
        require(digest(BUILD / (name + '.dll')) == row['dll_sha256'] and
                digest(BUILD / (name + '.map')) == row['link_map_sha256'], f'Stale ABI scan: {name}')
    logs = LAB / 'runs' / datetime.now(timezone.utc).strftime('%Y%m%dT%H%M%S%fZ')
    logs.mkdir(parents=True)
    shutil.copyfile(LAB / 'scans/abi.tsv', logs / 'abi.tsv')
    print(logs, flush=True)
    # Inherit noninteractive loader/crash reporting in children, not the user's console settings.
    ctypes.windll.kernel32.SetErrorMode(0x8003)
    bad = 0
    with (logs / 'results.tsv').open('w', encoding='utf-8', newline='') as stream:
        writer = csv.writer(stream, delimiter='\t', lineterminator='\n')
        writer.writerow(['probe', 'mode', 'arguments', 'exit', 'seconds', 'outcome', 'exe_sha256'])
        for name in names or sorted(probes):
            row = probes[name]
            cases = [('base', row['arguments']), *VARIANTS.get(name, ())]
            if row['fixture'] == 'paired' and row['module'] in PAIR | DEBUG:
                cases.append(('local-deps', row['arguments']))
            exe_hash = digest(BUILD / (name + '.exe'))
            for mode, args in cases:
                result = run(logs, row, mode, args)
                writer.writerow([*result, exe_hash])
                stream.flush()
                if result[-1] not in ('equal', 'exit-zero'):
                    print(*result, flush=True)
                    bad += 1
    print(f'{bad} runs with unequal output, timeout or nonzero exit; inspect witnesses and skips separately')
    return int(bool(bad))


if __name__ == '__main__':
    sys.exit(main(sys.argv[1:]))
