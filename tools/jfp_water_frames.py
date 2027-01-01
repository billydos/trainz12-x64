"""Measure the 61388 Quick Drive water patch, not pixel equality or game FPS.

Pass one or more unscaled trainz_frame burst directories from the same camera.
Check the crop visually first: no panels, land, camera movement or loading screen.
"""

import argparse
import csv
import struct
from pathlib import Path


# Original JFP4.6 grid, including the border of the captured HWND.
HEADER = struct.Struct('<2sI4xIIiiHHI')
WIDTH, HEIGHT = 1282, 827


def green(path):
    with path.open('rb') as f:
        header = f.read(HEADER.size)
        if len(header) != HEADER.size:
            raise ValueError(f'{path}: truncated BMP header')
        magic, size, offset, dib, width, height, planes, bits, compression = HEADER.unpack(header)
        if (magic, dib, width, height, planes, bits, compression) != (b'BM', 40, WIDTH, -HEIGHT, 1, 32, 0):
            raise ValueError(f'{path}: expected top-down 1282x827 BGRA8 capture')
        if offset < 54 or size != offset + WIDTH * HEIGHT * 4 or size != path.stat().st_size:
            raise ValueError(f'{path}: invalid pixel extent')
        total = 0
        for y in range(192, 243, 10):
            f.seek(offset + 4 * (y * WIDTH + 421) + 1)
            total += sum(f.read(281 * 4)[::112])
        return total / 66


def excursions(values):
    """Return the largest step and the strongest two- or three-interval reversal.

    >>> excursions([7, 7, 7])[0][0]
    0
    >>> excursions([10, 50, 50, 50])[1][0]  # loading edge, not a flash
    0
    >>> excursions([10, 50, 51, 11])[1]  # smaller of the two opposite changes
    (40, 2, 3)
    >>> excursions([40, 11, 45])[1]
    (29, 1, 2)
    """
    step = max((abs(v - values[i - 1]), i) for i, v in enumerate(values) if i)
    pulse = (0, 0, 0)
    for i, before in enumerate(values):
        for end in range(i + 2, min(len(values), i + 4)):
            after = values[end]
            for k in range(i + 1, end):
                up, down = values[k] - before, values[k] - after
                if up * down > 0:
                    pulse = max(pulse, (min(abs(up), abs(down)), k, end))
    return step, pulse


def measure(folder):
    files = sorted(folder.glob('*.bmp'))
    if len(files) < 3 or any(p.name != f'{i:03}.bmp' for i, p in enumerate(files)):
        raise ValueError(f'{folder}: expected consecutive frames from 000.bmp')
    clock = folder / 'times.csv'
    timing = 'unmeasured'
    if clock.exists():
        with clock.open(encoding='utf-8-sig', newline='') as f:
            rows = list(csv.DictReader(f))
        if [int(r['frame']) for r in rows] != list(range(len(files))):
            raise ValueError(f'{folder}: frame/timestamp mismatch')
        t = [int(r['compositor_100ns']) for r in rows]
        gaps = [b - a for a, b in zip(t, t[1:])]
        if min(gaps) <= 0:
            raise ValueError(f'{folder}: non-increasing compositor time')
        timing = f'{max(gaps) / 10000:.2f}ms'
    (step, edge), (pulse, peak, end) = excursions([green(p) for p in files])
    print(f'{folder.parent.name}/{folder.name} frames={len(files)} step={step:.4f}@{edge} '
          f'return={pulse:.4f}@{peak}->{end} max_gap={timing}')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('folders', nargs='+', type=Path)
    for folder in parser.parse_args().folders:
        measure(folder)
