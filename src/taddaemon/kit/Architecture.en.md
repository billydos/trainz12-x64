# TADDaemon FP6.1 compared with the original

The reference is the **unpatched** `TADDaemon.exe` from Trainz Simulator 2012 build 61388. FP6.1 is a standalone 32-bit program for offline testing. It takes the place of the original daemon. It does not patch it in memory or run it behind the scenes.

Think of a library. The game asks, “Where can I find the bogie for this wagon?” Meanwhile, Content Manager is changing catalogue entries. The librarian also needs to save the catalogue and check that all the parts are there. The main change is **when the librarian needs exclusive access to the catalogue, and for how long**.

## 1. Saving without closing the catalogue for the entire write

**The original** already saves in the background. But the person copying the catalogue to disk holds the key to the card drawer for the entire job. Even a quick lookup that needs that key can wait for the file to open, write and close.

**In FP6.1** the writer copies at most 256 cards at a time and returns the key. It prepares the data and writes to disk without that key. If a card has changed, it copies the affected batch again. Under continuous edits, the daemon can briefly defer new changes to finish the snapshot. Readers can still use the catalogue.

The result on disk is a **complete file**, not a set of patches. Periodic saves remain enabled. The first unsaved edit starts an extra timer: after 120 seconds, fresh requests can no longer keep postponing the save. That is not a promise to finish writing within two minutes. Edits arriving during a write remain pending. The daemon makes a final attempt to save them on exit.

## 2. Startup and recovery: prepare the new copy first

The catalogue has two parts. `assets.tdx` holds the asset cards. `assets.sql` records the links between them, such as which cab a locomotive needs. The game formats remain in use. The built-in database engine for these links has changed from SQLite 3.7.10 to 3.55.0. No separate installation is needed.

- **Normal startup:** as in the original, a healthy catalogue and dependency database can open without scanning every folder. Changes made by hand outside Content Manager may go unnoticed.
- **Saving:** the original could move the main catalogue to the backup before the new write began. The replacement writes and closes the complete temporary file first. Only then does the previous catalogue become the backup and the new file take its place.
- **After interruption:** the daemon checks the main catalogue, then the temporary file, backup and catalogue supplied with the game. It does not treat an inaccessible file or a newer format as permission to overwrite it. Sometimes the safer choice is to stop startup and report an error.
- **Installation and removal:** files and links can change before the catalogue does. The daemon leaves a marker until the updated catalogue is saved. If interrupted, it checks the data again on the next start, even if the old catalogue still opens.

The `assets.bku` backup is the previous catalogue, **not a backup of the whole profile**. It cannot restore deleted files or the dependency database. There is no single undo operation covering all three.

## 3. Validation: avoid rereading the same cards

The original can check assets in the background and, for some requests, check related parts on the spot. Our version more often answers with the last known result and updates it in the background. Status changes can therefore take time to appear. If a bogie turns out to be faulty, the daemon also rechecks the wagon that depends on it.

Our previous build, **FP6**, did unnecessary work: even when nothing needed checking, it searched the entire catalogue every second. This observation is about FP6, not the original.

**FP6.1** remembers when a complete search found no candidates. Changes to the catalogue contents, card order or validation state restart the search. Changing a rating alone does not. Every 2,048 cards, the search releases the catalogue for waiting requests. This is a search for candidates, not a disk write, hence the different batch size.

If a check cannot run, the card stays eligible. The daemon can check other assets and come back to it. While the original `TrainzUtil` checks an asset, the catalogue remains available. If another version of the asset was installed in the meantime, the old answer is not applied to it.

## 4. The game and Content Manager: who waits for whom?

The game still talks to the daemon in the same way. Trainz and Content Manager can share one daemon. It now accepts connections only from this computer and limits message and queue sizes. Sending a reply to one client does not require locking the shared list of connections.

When an edit is waiting for a snapshot to finish, the daemon can answer an independent lookup from another client. It does not let a read jump ahead of an earlier edit on the same connection. If a client disconnects, its unclaimed requests are dropped. A file operation already in progress is not automatically undone.

Not everything runs in parallel. One worker handles the ordinary queue, so long operations can still delay other requests.

## 5. Drafts, imports and repair

The aim here is to preserve familiar behavior and protect data. Not all of these capabilities are new to Trainz.

- The daemon treats a draft and its installed version separately. Checking a draft does not change the installed copy's verdict. Content Manager can request errors and warnings, though not every original message is reproduced.
- On import, the daemon checks that the folder and configuration identify the same asset (KUID), validates paths and rejects unsafe cases. An import that conflicts with an installed asset can remain a draft. Not all original prompts are reproduced.
- Local CDP packages and CMPA archives are supported. If an archive installation or export loses its reply, the daemon does not automatically repeat it: files may already have changed. Check the result before retrying.
- Repair checks built-in archives and private folders. It cannot recreate missing built-in files and may leave repair pending. It does not fully reproduce every original recovery mode.

## What the measurements show

**In game, before FP6.1.** Two 256-second Elevated Railroad runs started with the same catalogue and included two saves each. The slowest test path lookup during the save windows took about 1.59 seconds with the stock daemon and 0.31 milliseconds with FP6. Both runs used the same corrected TNI library. These are daemon response times, not the duration of a frozen frame.

**Separate test, FP6 versus FP6.1.** With 784,709 unchanged records, 99 out of 100 lookups finished within about 10.93 ms on FP6 and 0.13 ms on FP6.1. Even forcing a fresh search every second gave 0.16 ms on FP6.1. This test exercised the catalogue without driving a train or rendering the scene.

**There is no new FPS measurement for FP6.1.** The ZIP does not change graphics, physics, the model loader or TNI. Validation and compilation still use the original `TrainzUtil.exe`. Sign-in, network downloads and product activation are unsupported. Use only a [separate test copy of the game and profile](README.en.txt).
