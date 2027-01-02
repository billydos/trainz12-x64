# TADDaemon for Trainz Simulator 2012, build 61388

## What is TADDaemon and who uses it?

**TADDaemon is the background program that maintains Trainz's shared asset catalogue.** It starts automatically and keeps track of which assets are installed, where their files are stored and which other assets they need.

- **The Trainz game** asks TADDaemon for information when loading a route, for example. A locomotive needs more than its model: it also needs a cab, bogies and sounds. The daemon helps locate the files. The game itself loads them and draws the locomotive.
- **Content Manager** uses TADDaemon to list, install, remove and check assets. If a locomotive is missing its cab, the links in the catalogue can identify exactly which cab it needs.

Think of the assets as books on library shelves. Each catalogue card tells you where to find a book and which other volumes belong in the set. **TADDaemon is the librarian.** It answers questions and updates the cards. If the librarian has to lock the card drawer during an update, even someone who just needs a shelf number has to wait.

## Fixes and changes

1. Reduced the time that saving blocks catalogue access.
2. Limited how long activity can postpone a save.
3. Changed when the main catalogue becomes the backup.
4. Added a consistency check after interrupted installation or removal.
5. Updated the dependency database engine and added safeguards against data loss.
6. Avoided repeat scans when there are no assets left to check.
7. Kept the catalogue available while an individual asset is checked.
8. Allowed independent game lookups while a Content Manager edit waits.
9. Restricted connections and limited the request queue.
10. Tightened import checks and protected drafts.
11. Changed how repair handles missing built-in files.

## 1. Catalogue access during a save

**Original.** The daemon saves the catalogue in the background so the game can keep running. But it holds the catalogue lock from the moment it opens the file until it closes it. If the game needs to know where a model is stored, even that quick lookup can end up waiting for the entire file to be written.

**Change.** The daemon builds a copy of the catalogue in memory, copying up to 256 records at a time and releasing the lock between batches. If a record changes in the meantime, the daemon copies the affected batch again. It still writes a complete file to disk, but the game can use the catalogue during the write.

**Example.** A librarian needs to copy the entire card catalogue into a ledger. A reader who just wanted a shelf number used to risk waiting until the very last page. Now the librarian copies a batch of cards and returns the key. The reader can look up a book while the librarian fills in the ledger from the copy.

## 2. When changes are saved

**Original.** When you change something in Content Manager, the daemon first updates the catalogue in memory. When it writes the change to disk depends on the type of edit, the time of the previous save and how actively the game and Content Manager are using the catalogue. A steady stream of requests can put off the write.

**Change.** The daemon now starts a separate 120-second timer with the first unsaved edit. A save can start sooner, but once the timer expires, fresh requests can no longer postpone it. If a previous write is still in progress, it must finish first. On a normal shutdown, the daemon makes a final attempt to save pending edits.

**Example.** You give a locomotive five stars, keep looking for wagons and rate one of them a minute later. If the first rating is still waiting to be saved, there is one minute left on the timer. Neither the searches nor the second rating restart it.

## 3. Main catalogue and backup

**Original.** Before writing a new catalogue, the daemon could move the current file, `assets.tdx`, to the backup, `assets.bku`. If the write was interrupted, the previous catalogue was in the backup but there was no complete file in the main location. On the next start the daemon had to look for a usable copy.

**Change.** The daemon writes the entire new catalogue to a temporary file and closes it first. Only then does it move the previous catalogue to the backup and put the new file in its place. The main file stays in place during the longest part of the job: writing the data to disk.

**Example.** Suppose the disk fills up halfway through the write. The temporary file is incomplete, but the last saved catalogue is still in its usual place. It may lack your most recent edits. And it is only a catalogue: it cannot restore deleted models or textures.

## 4. Startup after an interrupted installation

**Original.** Installing an asset changes several things: the files in its folder, the database that links it to other assets and the catalogue itself. These updates do not all happen at once. After a crash the daemon may be able to read the old catalogue without errors and open it as usual, even though the folders have changed.

**Change.** Before installing or removing a package, the daemon leaves a marker on disk. It removes the marker only after saving a catalogue that includes those changes. If the marker is still there on the next start, the daemon checks the catalogue against the files again. A normal startup with a healthy database still avoids scanning every folder.

**Example.** You install a wagon, but the computer shuts down before the next catalogue save. The wagon files are on disk, yet the old catalogue has no entry for them. The marker tells the daemon to check the folders, so it can find the wagon without another import.

## 5. Links between assets

**Original.** In addition to the list of assets, the daemon keeps track of which assets need one another in `assets.sql`. It uses the built-in SQLite 3.7.10 engine. Some errors while updating the table structure can cause the daemon to recreate the database, even though the error alone does not mean the existing links are damaged.

**Change.** The daemon now includes SQLite 3.55.0 and keeps the same format for dependency records. Error handling has also changed. If the database engine prepares a command to update the structure but cannot execute it, the daemon rolls back that operation. This error no longer triggers a rebuild of the entire database.

**Example.** Dozens of locomotives use the same cab. The database tells Content Manager which locomotives would be affected if you removed it. If the table update fails, the daemon keeps the previous list of links instead of starting from scratch.

## 6. Finding assets that need checking

**Original.** The daemon remembers the result of checking each asset. If you replace a bogie, the previous verdict that the wagon was in working order may no longer be valid. So the daemon searches the catalogue in the background for records marked “check again”. If there are none, it has to read the very last card to find that out. A game request that needs the catalogue at the same time may have to wait.

**Change.** When a complete search finds no such records, the daemon remembers the result. It can skip rereading hundreds of thousands of records until the catalogue contents, record order or validation state change. The search itself now runs in batches of 2,048 records. The daemon lets waiting game requests through between batches instead of making them wait for the whole search to finish.

**Example.** The librarian has checked every drawer and found no cards marked “check again”. A reader gives a book five stars. There is no reason to search again. But if someone replaces one volume with a different edition, it is time to check the set. If a reader asks where a book is, the librarian can pause the search and give them the shelf number.

## 7. Checking an asset and its parts

**Original.** When the game or Content Manager asks whether a wagon is in working order, the wagon's own configuration may tell only part of the story. Its parts must work too. For some requests, the daemon checks those dependencies before replying, so the caller waits for the check to finish.

**Change.** When a previous result is available, the daemon more often replies with it and updates the asset's status in the background. The catalogue stays available while the game's `TrainzUtil` checks the files. If the asset has since been replaced, the daemon discards the old result. If the check could not run, it moves on to other assets and tries again later.

**Example.** After a bogie update, Content Manager may still show the wagon as working. If the check finds a fault in the bogie, the daemon also rechecks the wagon that depends on it. A warning can therefore appear on the wagon a little later, even though you never edited the wagon itself.

## 8. Running the game and Content Manager together

**Original.** The game and Content Manager use the same daemon. Some of their requests share a queue. The daemon also locks the shared list of connections while sending a reply to one program. If that program is slow to receive data, other programs may have to wait too.

**Change.** Sending a reply no longer locks the entire connection list. If an edit in Content Manager is waiting for the daemon to finish preparing a copy of the catalogue, it can answer an independent game request in the meantime. On a single connection, a lookup cannot jump ahead of an earlier edit.

**Example.** You rename a station and immediately ask to see its details. Content Manager needs to wait for the rename, or it might show the old name. Meanwhile, the game needs the path to a wagon model. That lookup does not depend on the station name, so the daemon can answer it first.

## 9. Connections and request queue

**Original.** The game and the daemon exchange requests over a network connection even when both programs run on the same computer. The game contacts its local daemon, but the daemon can also listen for connections on the computer's other network interfaces.

**Change.** Only programs running on this computer can now connect to the daemon. If requests arrive faster than the daemon can answer them, they build up in memory. To limit that growth, the daemon checks the size of each message, the number of waiting requests and the total amount of data in the queue.

**Example.** You have Trainz and Content Manager open on your computer. They can still share the same catalogue. Someone running Trainz on another computer on your home network cannot connect to your daemon from there.

## 10. Imports and drafts

**Original.** Opening an asset for editing creates a working copy, or draft. The installed version stays in place. If you import another package containing an asset with the same identifier, Content Manager can ask you which version to keep.

**Change.** The daemon still treats the draft and the installed asset separately. It checks import paths more strictly and compares the asset ID (KUID) in the folder name with the one in the configuration. If the ID matches an installed asset, the new copy may remain a draft without the usual prompt. If a reply is lost during archive installation or export, the daemon does not automatically repeat the operation: files may already have changed.

**Example.** You have a working wagon and import a variant with the same KUID. It stays open for editing. There is a mistake in the new copy's configuration. Content Manager reports it when you check the draft, without marking the installed wagon as faulty.

## 11. Database repair

**Original.** During a deep repair, the daemon rereads the game's built-in archives and rebuilds information about their assets. This helps when the files are present but the catalogue is out of date. If files are missing from the archive itself, checking the catalogue alone cannot bring them back.

**Change.** The daemon compares catalogue records with the contents of built-in archives without changing the archives. If a required asset is missing or a different asset turns up in its place, the daemon keeps the existing information and may leave the repair pending. This is a limitation of the new version: it does not yet support every recovery option in the original.

**Example.** The catalogue says a locomotive needs a particular cab, but the game's archive does not contain it. Running repair again will read the same archive and still find no cab. The missing game files need to be restored before repair can confirm that the cab is present.

## In-game comparison

Trainz 2012, Driver, Elevated Railroad. We recorded one 256-second sample per version, starting with the same 784,709-record catalogue. After a short acceleration, we stopped the train and kept the camera still. The catalogue saved automatically twice in each sample.

An **RPC** is a request to TADDaemon. We timed each request from sending it to receiving the reply. We tested two operations: “Where are the asset files?” (RPC 23) and “Change the asset rating” (RPC 50).

| Measurement | Original | New version |
|---|---:|---:|
| Average frame rate (FPS) | 22.61 | 31.50 |
| Frame time, 99th percentile | 174.98 ms | 89.07 ms |
| Longest frame | 1,547.86 ms | 196.60 ms |
| Frames longer than 100 ms | 363 | 66 |
| Frames longer than 250 ms | 16 | 0 |
| RPC 23: completed test requests | 5,426 | 8,182 |
| RPC 23: median response time (p50) | 15.559 ms | 0.210 ms |
| RPC 23: response time (p95) | 16.202 ms | 0.283 ms |
| RPC 23: response time (p99) | 16.624 ms | 11.487 ms |
| RPC 23: slowest response overall | 1,597.152 ms | 13.280 ms |
| RPC 23: slowest response during saves | 1,597.152 ms | 0.309 ms |
| RPC 23: requests longer than 10 ms | 5,425 | 135 |
| RPC 23: requests longer than 100 ms | 2 | 0 |
| RPC 50: median response time over 13 changes | 0.139 ms | 0.225 ms |
| RPC 50: slowest response | 0.179 ms | 0.309 ms |

**How to read the table.** Higher FPS and shorter delays are better. Half the replies arrived within the p50 time, 95% within p95 and 99% within p99. We waited 20 ms after each RPC 23 reply, so the same test duration allowed different numbers of requests. These are test requests, not all game traffic. The game can keep drawing frames while the daemon answers.

The game runs predate the final background validation optimization. Both used DirectX 9 and the same corrected TNI library, which is not included in the ZIP. A single run does not guarantee the same result on another computer or route.

### Background validation in the supplied version

In a separate test with the same starting catalogue, RPC 23 response time (p99) was 0.131 ms. Forcing a fresh search for validation work every second gave 0.163 ms. This test ran without the game, so its results are not used in the in-game table.

Only `TADDaemon.exe` is replaced. Graphics, physics and the model loader are unchanged. Test offline with a [separate copy of the game and profile](README.en.txt).
