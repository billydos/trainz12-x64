"""Build and compare standalone JFP3 probes in fresh ordinary-name Win32 processes."""
import argparse
import difflib
import os
from pathlib import Path
import shutil
import subprocess
import tempfile

from jfp_inventory import BUILD, LAB, MODULES, RETAIL, digest, originals, require, rows

OUT = LAB.parent / 'jfp3'
PROBES = ('memory', 'scheduler', 'queue', 'slots', 'bitmap', 'texture', 'errors')


def build(name, folder):
    source = Path(__file__).with_name(f'jfp_{name}.cpp').resolve()
    exe = folder / (source.stem + '.exe')
    subprocess.run(['cl', '/nologo', '/std:c++17', '/EHsc', '/MD', '/O2', '/W4', '/c',
                    '/I' + str(LAB.parent.parent / 'src/jet/include'), source], cwd=folder, check=True)
    subprocess.run(['link', '/nologo', '/manifest:embed', exe.with_suffix('.obj'), '/out:' + str(exe),
                    '/libpath:' + str(BUILD), 'KernelStandard_7c.lib', 'Kernel_7c.lib', 'KernelResource_7c.lib',
                    'KernelResources_7c.lib', 'RenderSystem_7c.lib', 'advapi32.lib', 'user32.lib',
                    '@' + str(LAB / 'crt.rsp')], cwd=folder, check=True)
    return exe


def run(exe, side, base, log):
    with tempfile.TemporaryDirectory(dir=OUT) as tmp:
        folder = Path(tmp) / 'bin'
        folder.mkdir()
        for module in MODULES:
            shutil.copyfile(base / (module + '.dll'), folder / (module + '.dll'))
        for filename in ('plugins.ini', 'ijl10.dll', 'cg.dll', 'cgGL.dll'):
            shutil.copyfile(RETAIL / filename, folder / filename)
        shutil.copytree(RETAIL / 'Microsoft.VC80.CRT', folder / 'Microsoft.VC80.CRT')
        if exe.stem == 'jfp_queue':
            with (folder / 'plugins.ini').open('ab') as stream:
                stream.write(b'\r\n+Plugin=*:jfp:7ED69040-18B1-4727-981F-E9BC85B190CE:4C414E80-BBDA-11d4-9AD7-0001025364B8\r\n')
        command = shutil.copyfile(exe, folder / exe.name)
        env = {k: os.environ[k] for k in ('SystemRoot', 'WINDIR', 'COMSPEC')}
        env.update(PATH=str(Path(env['SystemRoot']) / 'System32'), TEMP=tmp, TMP=tmp)
        out = log / f'{side}.out'
        with out.open('wb') as stdout, (log / f'{side}.err').open('wb') as stderr:
            child = subprocess.run([command], cwd=folder, env=env, stdin=subprocess.DEVNULL, stdout=stdout,
                                   stderr=stderr, timeout=30, creationflags=subprocess.CREATE_NO_WINDOW)
        data = out.read_bytes().splitlines(keepends=True)
        require(child.returncode == 0 and len(data) > 1 and data[-1].strip() == b'complete',
                (exe.name, side, hex(child.returncode), out, (log / f'{side}.err').read_bytes()[-500:]))
        return data


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('probes', nargs='*', metavar='PROBE', help=', '.join(PROBES))
    args = parser.parse_args()
    names = args.probes or PROBES
    require(set(names) <= set(PROBES) and len(names) == len(set(names)), names)
    originals()
    hashes = {r['module']: r['dll_sha256'] for r in rows(LAB / 'scans/abi.tsv')}
    require(set(hashes) == MODULES, 'Missing DLL hashes')
    for module, expected in hashes.items():
        require(digest(BUILD / (module + '.dll')) == expected, module)
    OUT.mkdir(exist_ok=True)
    logs = Path(tempfile.mkdtemp(dir=OUT, prefix='run-'))
    print(logs, flush=True)
    different = False
    for name in names:
        log = logs / name
        log.mkdir()
        with tempfile.TemporaryDirectory(dir=OUT) as tmp:
            exe = build(name, Path(tmp))
            retail = run(exe, 'retail', RETAIL, log)
            local = run(exe, 'local', BUILD, log)
        changes = difflib.diff_bytes(difflib.unified_diff, retail, local, b'retail', b'local')
        (log / 'trace.diff').write_bytes(b''.join(changes))
        different |= retail != local
        print(name, len(retail) - 1, len(local) - 1, 'different' if retail != local else 'equal', flush=True)
    return int(different)


if __name__ == '__main__':
    raise SystemExit(main())
