"""Stage build 61388 graphics programs next to the Jet export tables."""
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
extract('WaterSystem', 'WaterPrograms.inc', [
    ('kVsWaterMat', 0x335d0, 7212, '440f93a02e9555a0b0075ba716c054aa0471c0c2c32af3ff354d77aa6433c64a'),
    ('kVsWaterTexInterp', 0x2fac8, 855, '9aff42547b7baf2445b17a3cae983c2e117078233f39b418312d4b8c2fa0742f'),
    ('kPsWaterMatWaveAnim', 0x37e38, 1119, '9bc7d0da546dfb903a754f1283edb513434f77ce37125bf8bdb3a1c785ed69bc'),
    ('kPsWaterMatWaveAnimRefl', 0x372c8, 997, 'c98083d5611a5f5720c33a8b5a7337e122cdb96ba49a4426914b48a29b436163'),
    ('kPsWaterMatWaveRefl', 0x35dc0, 1133, 'be136ec8bcb705fe1d4d72c5f71305e686377e9ef49db533d7958e16e1be00e0'),
    ('kPsWaterMatInterp', 0x38698, 212, '13eb10295b11f264f22c67a201839ce946f814874bf0a61122f069e6e791012a'),
])
