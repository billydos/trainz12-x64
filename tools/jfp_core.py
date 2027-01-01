"""Build and compare standalone Jet probes in fresh ordinary-name Win32 processes."""
import argparse
import difflib
import os
from pathlib import Path
import shutil
import subprocess
import tempfile

from jfp_inventory import BUILD, LAB, MODULES, RETAIL, digest, originals, require, rows

SHADER_MODULES = ('RenderDirectX9_7c', 'RenderOpenGL_7c')
PROBES = ('memory', 'scheduler', 'queue', 'slots', 'bitmap', 'texture', 'errors')
SUBSYSTEMS = ('bind', 'observe', 'material', 'shader', 'stream', 'tex_bitmap', 'sprite', 'pick', 'volume', 'dirty',
              'skin', 'play', 'haze')


def build(name, folder):
    source = Path(__file__).with_name(f'jfp_{name}.cpp').resolve()
    exe = folder / (source.stem + '.exe')
    subprocess.run(['cl', '/nologo', '/std:c++17', '/EHsc', '/MD', '/O2', '/W4', '/c',
                    '/I' + str(source.parents[1] / 'src/jet/include'), source], cwd=folder, check=True)
    subprocess.run(['link', '/nologo', '/manifest:embed', exe.with_suffix('.obj'), '/out:' + str(exe),
                    '/libpath:' + str(BUILD), 'KernelStandard_7c.lib', 'Kernel_7c.lib', 'KernelResource_7c.lib',
                    'KernelResources_7c.lib', 'RenderSystem_7c.lib', 'advapi32.lib', 'user32.lib',
                    'Render2DCore_7c.lib', 'Render3DCore_7c.lib', 'Render3DFoundation_7c.lib',
                    'Render3DExtension_7c.lib', 'InputSystem_7c.lib',
                    '@' + str(LAB / 'crt.rsp')], cwd=folder, check=True)
    return exe


def run(exe, side, base, log):
    with tempfile.TemporaryDirectory(dir=log.parent) as tmp:
        folder = Path(tmp) / 'bin'
        folder.mkdir()
        for module in MODULES:
            shutil.copyfile(base / (module + '.dll'), folder / (module + '.dll'))
        if exe.stem == 'jfp_shader' and side == 'local':
            for module in SHADER_MODULES:
                shutil.copyfile(base / (module + '.map'), folder / (module + '.map'))
        for filename in ('plugins.ini', 'ijl10.dll', 'cg.dll', 'cgGL.dll'):
            shutil.copyfile(RETAIL / filename, folder / filename)
        shutil.copytree(RETAIL / 'Microsoft.VC80.CRT', folder / 'Microsoft.VC80.CRT')
        if exe.stem == 'jfp_queue':
            with (folder / 'plugins.ini').open('ab') as stream:
                stream.write(b'\r\n+Plugin=*:jfp:7ED69040-18B1-4727-981F-E9BC85B190CE:4C414E80-BBDA-11d4-9AD7-0001025364B8\r\n')
        command = [shutil.copyfile(exe, folder / exe.name)]
        if exe.stem == 'jfp_haze' and side == 'local':
            command.append('local')
        env = {k: os.environ[k] for k in ('SystemRoot', 'WINDIR', 'COMSPEC')}
        env.update(PATH=str(Path(env['SystemRoot']) / 'System32'), TEMP=tmp, TMP=tmp)
        out = log / f'{side}.out'
        with out.open('wb') as stdout, (log / f'{side}.err').open('wb') as stderr:
            child = subprocess.run(command, cwd=folder, env=env, stdin=subprocess.DEVNULL, stdout=stdout,
                                   stderr=stderr, timeout=30, creationflags=subprocess.CREATE_NO_WINDOW)
        data = out.read_bytes().splitlines(keepends=True)
        require(child.returncode == 0 and len(data) > 1 and data[-1].strip() == b'complete',
                (exe.name, side, hex(child.returncode), out, (log / f'{side}.err').read_bytes()[-500:]))
        return data


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('probes', nargs='*', metavar='PROBE', help=', '.join(PROBES + SUBSYSTEMS))
    args = parser.parse_args()
    names = args.probes or PROBES
    require(set(names) <= set(PROBES + SUBSYSTEMS) and len(names) == len(set(names)), names)
    originals()
    scans = {r['module']: r for r in rows(LAB / 'scans/abi.tsv')}
    require(scans.keys() == MODULES, 'Missing DLL hashes')
    for module, scan in scans.items():
        require(digest(BUILD / (module + '.dll')) == scan['dll_sha256'], module)
        if 'shader' in names and module in SHADER_MODULES:
            require(digest(BUILD / (module + '.map')) == scan['link_map_sha256'], module)
    out = LAB.parent / ('jfp4' if any(name in SUBSYSTEMS for name in names) else 'jfp3')
    out.mkdir(exist_ok=True)
    logs = Path(tempfile.mkdtemp(dir=out, prefix='run-'))
    print(logs, flush=True)
    different = False
    for name in names:
        log = logs / name
        log.mkdir()
        with tempfile.TemporaryDirectory(dir=out) as tmp:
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
