"""Stage build 61388 Foundation and Extension programs next to the Jet export tables."""
import hashlib
import json
from pathlib import Path
import sys


source, output = map(Path, sys.argv[1:])


def extract(module, filename, programs):
    dll = source / f'{module}_7c.dll'
    image = dll.read_bytes()
    declarations = []
    for name, offset, size, digest in programs:
        program = image[offset:offset + size + 1]
        if hashlib.sha256(program).hexdigest() != digest:
            sys.exit(f'{dll}: missing or unexpected {name} (expected TS12 build 61388)')
        lines = program[:-1].decode('ascii').splitlines(keepends=True)
        declarations.append(f'static constexpr char {name}[] =\n' + '\n'.join(map(json.dumps, lines)) + ';\n')
    output.mkdir(parents=True, exist_ok=True)
    (output / filename).write_text(''.join(declarations), encoding='ascii')


extract('Render3DFoundation', 'ShadowPrograms.inc', [
    ('kVolumeShadows', 0x57358, 1893, '9dc10f87bb9ecb14056e0c3c01f244bf5d2621de96f7b7a2a854acf06c55a4fa'),
    ('kVolumeAnimatedShadows', 0x57ac0, 7134, '59b9e964c5abed0e690c41b040a1e16c222eba87e216741e135ab14d39e5b85f'),
])
extract('Render3DExtension', 'HazeCachePrograms.h', [
    ('HazeShimmerVtx', 0x1b740, 1733, 'ffda3a8e92e99315d93dc6f892ed19a6a165142ae67882a706150b73fb0c43d8'),
    ('HazeShimmerPxl', 0x1ac58, 2790, '863655bf2fcf856063ebcea1e1f8d90bf88f431d0f998d64b1d962abec17064f'),
])
