"""Compare x86 WER minidumps by exception and EBP chain, without printing paths or memory.

Usage: python -I tools/trainz_dump.py <crash.dmp> [other.dmp ...]
Only follows frame pointers inside the exception thread's saved stack. Optimized
frames may be missing; identical return addresses do not prove a root cause.
"""
import argparse
import mmap
import struct
import sys
from pathlib import Path, PureWindowsPath


def inspect(data):
    def word(offset):
        return struct.unpack_from("<I", data, offset)[0]

    if data[:4] != b"MDMP":
        raise ValueError("not a minidump")
    streams = {}
    for index in range(word(8)):
        kind, size, offset = struct.unpack_from("<III", data, word(12) + 12 * index)
        if offset + size > len(data):
            raise ValueError("truncated stream")
        streams[kind] = offset
    if not {3, 4, 6, 7}.issubset(streams):
        raise ValueError("need thread, module, exception and system streams")
    if struct.unpack_from("<H", data, streams[7])[0] != 0:
        raise ValueError("expected an x86 dump")

    modules = []
    for index in range(word(streams[4])):
        base, length, name = struct.unpack_from("<QI8xI", data, streams[4] + 4 + 108 * index)
        path = data[name + 4:name + 4 + word(name)].decode("utf-16-le")
        modules.append((base, base + length, PureWindowsPath(path).name))

    def location(address):
        for start, end, module in modules:
            if start <= address < end:
                return f"{module}+0x{address - start:x}"
        return "<unmapped>"

    exception = streams[6]
    context_size, context = struct.unpack_from("<II", data, exception + 160)
    if context_size < 200 or not word(context) & 1:
        raise ValueError("missing x86 control registers")
    frame, instruction, stack = struct.unpack_from("<II8xI", data, context + 180)
    print(f"exception 0x{word(exception + 8):08x} at {location(instruction)}")
    for index in range(word(streams[3])):
        thread = streams[3] + 4 + 48 * index
        if word(thread) == word(exception):
            start, length, offset = struct.unpack_from("<QII", data, thread + 24)
            break
    else:
        raise ValueError("exception thread not found")
    for depth in range(1, 65):
        if not max(start, stack) <= frame <= start + length - 8:
            break
        parent, address = struct.unpack_from("<II", data, offset + frame - start)
        if not address:
            break
        print(f"  {depth:2}  {location(address)}")
        if parent <= frame:
            break
        frame = parent


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("dumps", type=Path, nargs="+")
    failed = False
    for dump in parser.parse_args().dumps:
        print(dump.name)
        try:
            with dump.open("rb") as source, mmap.mmap(source.fileno(), 0, access=mmap.ACCESS_READ) as data:
                inspect(data)
        except (ValueError, OSError, struct.error) as error:
            print(error.strerror if isinstance(error, OSError) else str(error), file=sys.stderr)
            failed = True
    sys.exit(int(failed))
