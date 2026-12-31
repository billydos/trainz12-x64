TADDaemon Portable | Trainz Simulator 2012 | 61388 | Win32 (x86)

Requires Microsoft Visual C++ Redistributable (x86), even on Windows x64.
Use a short path in your Windows ANSI code page. For shortcuts, set Start in
to the root of the test copy.

For offline testing on an independent copy of the game only.
Replace one file: bin\TADDaemon.exe. No repository, debugger, PowerShell,
environment variables or special folder name required. Game not included.

1. Close Trainz, Launcher and Content Manager. In Task Manager, wait for
   TrainzUtil.exe and TADDaemon.exe to exit.
2. Copy the entire game to a local folder such as D:\Trainz Test, including
   a separate UserData folder. No links, shared folders or profile redirection.
   Both bin and UserData must be writable. Do not run as administrator.
3. Check the file properties of bin\trainz.exe in the copy: file version
   1.5.0.61388. Back up the original bin\TADDaemon.exe outside this copy.
   Copy only TADDaemon.exe from the ZIP into bin. Leave all other files intact.
4. Launch bin\trainz.exe or bin\ContentManager.exe from the test copy.
   The daemon starts automatically. Do not launch it manually. Stay signed
   out. See TADDaemon.en.md for the background and suggested test scenario.

If startup fails, check the game version, original DLLs, TrainzUtil.exe,
prebuilt, Builtin and UserData folders and write permissions. Tested on
Windows x64. For missing MSVCP140 or VCRUNTIME140, install the official
Microsoft Visual C++ Redistributable (x86), even on 64-bit Windows.
If the asset list stays empty, wait for TADDaemon.exe to exit. From the latest
bin\tad-<PID>-<start>.log send the open, scan and package lines, wait time and
game build. KUID identifies an asset; -1:-1:127 means unknown. Keep paths,
profiles and dumps private. Do not delete database files.

With the original trainznativeinterface.dll, Trainz can crash on exit with
0xC0000005. Both Trainz and the daemon exited normally in the latest U13
test. See TADDaemon.en.md for details and reporting instructions.

WARNING: The daemon writes to the database. It cannot tell your live game
from a copy. Do not change the main installation. To roll back, close all
processes and return to the untouched installation. Restoring the original
EXE does not undo database changes. Never copy the test profile back.
