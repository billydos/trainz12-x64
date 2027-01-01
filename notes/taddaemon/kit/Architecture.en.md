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
6. Avoided repeated searches for validation work in an unchanged catalogue.
7. Kept the catalogue available while an individual asset is checked.
8. Allowed independent game lookups while a Content Manager edit waits.
9. Restricted connections and limited the request queue.
10. Tightened import checks and protected drafts.
11. Changed how repair handles missing built-in files.

## 1. Catalogue access during a save

**Original.** Saves already run in the background, but the writer holds the catalogue lock from opening the file to closing it. A game request may need the same lock.

**Change.** The daemon copies up to 256 records at a time. It prepares the copy and writes it to disk without holding the catalogue lock. It copies changed batches again.

**Example.** A librarian takes a batch of cards, copies them and returns the key. While the librarian writes the copies into a ledger, someone else can look up a book.

## 2. When changes are saved

**Original.** Save timing depends on client activity, the type of change and the time of the previous save.

**Change.** An extra timer starts with the first unsaved edit. After 120 seconds, fresh requests can no longer postpone the save. That makes the save eligible to start, not guaranteed to finish. On exit, the daemon makes a final attempt to save pending changes.

**Example.** You rate a locomotive and keep searching for wagons. Each new search does not restart the two-minute timer.

## 3. Main catalogue and backup

**Original.** The daemon could move the main catalogue, `assets.tdx`, to the backup, `assets.bku`, before starting the new write.

**Change.** The daemon writes and closes the complete temporary file first. Only then does the old catalogue become the backup and the new file take its place.

**Example.** If the disk fills up while writing the temporary file, the previous catalogue stays in place. A catalogue backup is not a backup of the whole profile.

## 4. Startup after an interrupted installation

**Original.** A readable main catalogue can open without recovery. Asset files and dependency information are saved separately.

**Change.** The daemon leaves a marker before changing packages. If interrupted before saving the updated catalogue, it checks the data again on the next start. A normal startup with a healthy database still avoids scanning every folder.

**Example.** A wagon has been copied to disk, but the computer shuts down before the catalogue is updated. On restart, the daemon checks the folders even though the old catalogue looks fine.

## 5. Links between assets

**Original.** The `assets.sql` file stores asset dependencies. Its built-in database engine is SQLite 3.7.10. Some errors during a database structure update can cause the daemon to recreate the database.

**Change.** The built-in engine is now SQLite 3.55.0. The dependency format is unchanged. If a prepared statement fails during a structure update, the daemon rolls back that operation instead of automatically recreating the database.

**Example.** The database records which cab a locomotive needs. A failed table update is not a reason to erase the links for every locomotive.

## 6. Finding assets that need checking

**Original.** A background task searches the catalogue for installed assets whose validation results are out of date.

**Change.** The daemon remembers when a complete search found nothing. Changes to the catalogue contents, record order or validation state restart the search. Every 2,048 records, it lets waiting game requests through.

**Example.** The librarian has checked every card. Until new books or corrections arrive, there is no need to go back to the first card. Changing a book's rating does not require another check.

## 7. Checking an asset and its parts

**Original.** For some requests, the daemon can check dependencies before answering the client.

**Change.** The game more often receives the last known result while the daemon updates it in the background. The catalogue stays available while `TrainzUtil` checks an asset. The daemon discards results for a replaced version and retries checks that could not run.

**Example.** If a bogie turns out to be faulty, the daemon rechecks the wagon that needs it. The wagon's warning may therefore take a moment to appear.

## 8. Running the game and Content Manager together

**Original.** Some requests share a queue. The daemon holds the connection list lock while sending a reply.

**Change.** Sending a reply no longer locks the entire list. If an edit is waiting for the catalogue snapshot to finish, the daemon can serve an independent lookup from another client. Related requests from the same client stay in order.

**Example.** Content Manager is waiting to save a new station name. Meanwhile, the game can ask where a wagon model is stored. This does not mean every pair of operations can run in parallel.

## 9. Connections and request queue

**Original.** The game connects locally, but the daemon can listen on all network interfaces.

**Change.** The daemon accepts connections only from this computer. It limits the size of each message, the total amount of queued data and the number of pending requests.

**Example.** The game and Content Manager on your computer can share the catalogue. A second computer on your home network cannot connect to this daemon.

## 10. Imports and drafts

**Original.** An installed asset and its editable draft are separate. Content Manager can ask the user how to resolve an import conflict.

**Change.** The two copies remain separate. The daemon applies stricter path checks and compares the asset ID (KUID) in the folder name and configuration. A conflicting import can remain a draft without the usual prompt. A lost reply does not automatically repeat an archive installation or export.

**Example.** You edit a built-in wagon and make a mistake in its configuration. Checking the draft reports the error without marking the installed wagon as faulty because of it.

## 11. Database repair

**Original.** Deep repair includes rereading built-in archives and rebuilding asset information.

**Change.** The daemon inspects built-in archives without writing to them. If a required asset is missing or does not match the record, the daemon keeps the existing information and can leave repair pending. Not all original repair features are available.

**Example.** If the game files lack a required cab, correcting the locomotive's catalogue entry cannot bring the cab files back. The source files need to be restored first.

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
