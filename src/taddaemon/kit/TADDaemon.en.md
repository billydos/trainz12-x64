# TADDaemon FP6.1: offline test for Trainz 2012

**Trainz Simulator 2012, build 61388.** Portable TADDaemon, Win32 (x86), SQLite 3.55.0.

> Replace only `bin\TADDaemon.exe` in a separate test copy of the game. Leave your main installation and regular `UserData` profile untouched. This program writes to the database.

## What is TADDaemon?

Think of Trainz as a large library and TADDaemon as its librarian. It runs in the background and answers requests from the game and Content Manager.

To load a locomotive, for example, the game needs more than the model. It also needs the bogies, cab and sounds. Each asset has an identifier called a KUID. TADDaemon uses these identifiers to find installed assets and check whether all the required parts are available. It also saves the catalogue and creates a backup.

## Why replace it?

While the original TADDaemon saves a large catalogue, the game sometimes has to wait for an answer about an asset. In Driver, this can look like a brief freeze.

Our version prepares the data in small batches. The game can keep looking up assets while the catalogue is being written to disk. **Periodic saves remain enabled.** We also updated the built-in SQLite database engine and improved recovery after an interrupted write.

This test does not change `trainz.exe`, the graphics engine, train physics or routes. The aim is to reduce pauses caused by waiting for the asset database. It cannot guarantee a higher frame rate or eliminate every freeze.

## What's new in FP6.1?

When a search finds no assets to check, the daemon no longer rereads the entire catalogue every second. When a search is needed, waiting game requests can get through between batches. Validation remains enabled.

See [FP6.1 compared with the unpatched original](Architecture.en.md) for saving, recovery, validation and measurements.

## What carries over from FP6?

FP6 retains the faster warm start, protection for built-in assets open for editing and validation messages in Content Manager. It also improves recovery after interrupted imports, preserves the previous backup when cleanup fails and avoids repeating an archive operation if its reply is lost. A failed operation may still have written files: inspect the test copy before retrying.

This is not a full replacement for online services. Do not use account, download or product activation features. Repair cannot recreate every missing built-in asset. If you have changed files outside Content Manager, the warm start may not pick them up. Do not delete the index to force a scan.

## How to test

1. Close Trainz, Launcher and Content Manager. Wait for TrainzUtil and TADDaemon to exit. Extract the ZIP outside your game installation, for example to `C:\TADTest`.
2. Make an independent copy of the entire game with its own `UserData` in a short writable local path such as `D:\Trainz Test`. Do not use links, shared profiles or redirected data. Stay offline and do not sign in.
3. Move the original `bin\TADDaemon.exe` **from the test copy** to a backup folder outside that copy. Put the supplied EXE in its place. Keep your original DLLs and `TrainzUtil.exe`.
4. Open `bin\trainz.exe` from the copy rather than using your usual game shortcut. The game starts the daemon automatically. Before opening the database, the daemon checks that the adjacent `trainz.exe` is version `1.5.0.61388`. It cannot tell a live installation from a copy. No scripts are needed. See [README.en.txt](README.en.txt) for requirements and troubleshooting.
5. In Driver, select **Municipal Transit Railroad → Elevated Railroad**. Watch how smoothly the train runs for several minutes. Note when pauses occur, any missing objects and what you were doing before a problem appeared. Exit without saving the route or session.
6. Wait for the game and daemon to exit. Open Content Manager from the copy. Check the asset count, the faulty filter and **View Errors & Warnings** for a known asset. If a built-in asset was already open for editing, check that its draft is still there. Do not commit or revert it for this test.
7. Close Content Manager, wait for the daemon to exit and reopen the catalogue. Report FP6.1, game build, KUID, exact steps and error text. For pauses, note the time since entering Driver and whether the train was moving. Share only relevant log lines with personal paths removed, never your profile or memory dumps.

## Known exit issue

With the original `trainznativeinterface.dll` (TNI), Trainz has intermittently exited with `0xC0000005` even when the daemon saved and closed normally. This ZIP does not replace TNI. If the game crashes on exit, report which screen you closed and whether `TADDaemon.exe` exited on its own.

## How to roll back

Close all Trainz processes and return to your untouched main installation. For another test, start with a fresh copy of the game and profile. Restoring the original EXE alone does not undo changes to the test database. Never copy it back to your regular profile.
