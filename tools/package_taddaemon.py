"""Package the Win32 tester build without local file times or game files."""
from pathlib import Path
import sys
from zipfile import ZIP_DEFLATED, ZipFile, ZipInfo


exe = Path(sys.argv[1])
if sys.argv[2] != 'Release' or exe.name != 'TADDaemon.exe':
    raise SystemExit('Build TADDaemonZip with --config Release')
kit = Path(__file__).resolve().parents[1] / 'notes/taddaemon/kit'
files = [exe, kit / 'README.ru.txt', kit / 'README.en.txt',
         kit / 'TADDaemon.ru.md', kit / 'TADDaemon.en.md',
         kit / 'Architecture.ru.md', kit / 'Architecture.en.md']
output = exe.with_name('TADDaemon-61388-Win32-Release.zip')
with ZipFile(output, 'w') as archive:
    for path in files:
        entry = ZipInfo(path.name, (2026, 1, 1, 0, 0, 0))
        archive.writestr(entry, path.read_bytes(), compress_type=ZIP_DEFLATED)
with ZipFile(output) as archive:
    if archive.testzip() is not None:
        raise SystemExit('Invalid TADDaemon ZIP')
