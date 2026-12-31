# TADDaemon — build 61388

## U0 — architecture and reference cases

**Analysis only.** Use the [stock Win32 executable](../MODLOG.md#taddaemon-build-61388-inventory),
not the [historical experiment](REPORT_TADDaemon_patch_EN.md). Addresses below are original
PE VAs in hex, image base `400000`; G = `trainz.exe`, otherwise `TADDaemon.exe`.
Command IDs, slot numbers and file versions are decimal. Names on stripped functions describe
observed roles, not recovered source names.

The main finding is a shared critical section, not a missing background thread. The stock
service can serialize the entire asset index while a KUID request needs the same lock.
The [wait path](#write-scheduling-and-contention) is a testable explanation for a hitch,
not a measurement of Driver's frame thread.

### Inventory and reproducibility

Ghidra 12.2, default PE analysis, [function stats](../ghidra_scripts/ExportFunctionStats.java),
[call/data references](ghidra/ClassGraph.java) and [assembly](../ghidra_scripts/DumpAllAsm.java).
Keep projects, exports, snapshots and logs in ignored storage. The default map misses callbacks.
In `4664E0`, follow the wrapper registered at `4677D0` and the handler pointer passed to each
of the 148 calls to `4735A0` (including ID 0 held in a register). Collect direct thread entry
arguments to `Jet::Thread` too. Run [CreateFunctionsAt](../ghidra_scripts/CreateFunctionsAt.java)
on missing entries before exporting again. For this build that adds 41 handlers plus `4677D0`,
`46B810`, `46B8A0`, `472D60`, `47F6F0`, `49B240`, `4A2960`, `4D0070`. All 148 distinct
handlers now have bodies. The old 13,599 non-thunk entries retained their sizes.

| Expanded map, by entry VA | Bodies | Bytes |
|---|---:|---:|
| `Unwind@`, `Catch@`, `Catch_All@` | 7,557 | 84,532 |
| SQLite candidate block `[4E27F0,5422A6)` | 1,071 | 353,822 |
| CRT/compiler support candidates `[5422A6,5437C0)` excluding thunks | 33 | 2,645 |
| Remaining application, shared code and unclassified helpers | 4,987 | 1,209,768 |
| **All non-thunks** | **13,648** | **1,650,767** |

The bands are triage, not source ownership. The SQLite block has ten distinct targets of
incoming resolved calls from outside the block. The version getters at `4EE6B0/C0/D0` return
3.7.10, the matching source ID and 3007010. `4E27F0` indexes `TEMP_STORE=1`, `THREADSAFE=1`;
this is not a complete compiler command. The CRT area includes `__alloca_probe`, arithmetic,
exception helpers, startup and imports, not a second application. Keep `CXSQLiteDatabase`
and Trainz's queries **outside** the SQLite replacement. Recheck boundaries against upstream
source; e.g. the three tiny getters were not even functions in the default map.

The expanded graph has 31,200 call rows, 14,155 external-call rows and 13 tail rows;
21,251 distinct ordered pairs ending at local non-thunk bodies. These are resolved static
references, not observed traffic or all possible virtual targets. In particular a callback
pointer is not a direct call edge. The original IAT-only census counts a different subset.

### Class and dispatch map

Read 32-bit MSVC complete object locators immediately before the address points. Walk the
base-class arrays by subtree size to select direct parents; retain secondary address points
and `this` offsets. Cross-check [DumpVtables](../ghidra_scripts/DumpVtables.java) against
consecutive pointers into `.text`: interior `vftable[n]` labels truncate some script listings.
240 type descriptors, 196 owners with tables, 213 address points and 214 direct base entries.
The contiguous runs have **1,261 candidate slots / 735 distinct targets**, including thunks,
shared destructors and purecall. All targets have entries. These are not 1,261 named methods.

| Type | Direct base | Address point / slots | Anchor |
|---|---|---|---|
| `AssetIndex` | `TrainzLockerHost<KUID>` | `5CBE54` / 1 | Global `628D00`, construction `44C640`, teardown `44B9B0` |
| `TADArchiveTable` | `TADArchiveTableBase` | `5CBBC8` / 1 | Shares `445EA0` with base `5CBBC0` |
| `TADRPCServerConnection` | `Jet::Thread` | `5CD4C4` / 5 | `472D70` installs the table, `472D60` enters `472540` |
| `TADTaskThread` | `Jet::Thread` | `5D083C` / 7 | Slot 5 `4B14C0` becomes `475BE0` in `TADTaskRepairDatabase` (`5CDA8C`); both use `4B1430` at slot 6 |
| `TADFilterElement` | none in RTTI | `5CEDB0` / 8 | Bool, Int, String, Timestamp, Group and AssetID subclasses |
| `TStream` | `CXNonCopyable` | `5CBBD4` / 8 | `TBuffer` `5DC64C` / 9, `TFile` `5DC750` / 8 |
| `CXSQLiteDatabase::Statement` | none in RTTI | `5F00B8` / 2 | Shared statement lifetime, not a SQLite engine class |

Do not infer a table from a log label such as `TADServerTransaction`. For a real multiple
inheritance example, `DNValue` has `DynamicReferenceCount` and `CXMessageTarget` bases,
with address points at `5DC2EC` and `5DC348` for offsets 0 and 8.

### Shared code across the three executables

Use the same archive (SHA-256 prefixes: game `4dfaaca5bd60ddf5`, Content Manager
`e25a34dac1667b4d`). Compare default maps. Keep non-thunk, non-overlapping `.text` windows
of at least 64 bytes and 16 complete instructions, no `INT3`, ending in RET or JMP.
Check branch targets against instruction boundaries. Require uniqueness per image. For
candidate matches normalize external rel32 calls/jumps and absolute in-image operands
while preserving repeated targets, section roles and internal branches. Normalized equality
alone does not establish equivalent callees, layouts or semantics.

| Intersection with daemon | Exact bytes | Including normalized candidates | Shared RTTI names |
|---|---:|---:|---:|
| Game | 62 | 499 | 194 |
| Content Manager | 93 | 618 | 196 |
| Both clients | 56 | 464 | 190 |

The three-way candidates cover 87,272 daemon bytes. Of these, 61 triples independently
match a class and virtual slot; 56 have identical bytes (6,576 bytes). These tests overlap.
`AssetIndex` and `TADRPCServerConnection` are among 40 RTTI names found only in the daemon.
Start with these anchors (VA order: daemon / game / manager):

| Anchor | VAs | Evidence |
|---|---|---|
| `TADFilterElementBool` slot 4 | `4A7710 / 825010 / 544390` | 69 identical bytes |
| `TADFilterElementInt` slot 4 | `4A7760 / 824E80 / 544200` | 257 identical bytes |
| `TADFilterElementString` slot 1 | `4A5F30 / 824820 / 543B40` | Normalized; matching filter keys |
| `TFile` slot 6 | `57D3B0 / 8BE530 / 59C950` | 134 identical bytes |
| KUID text parser candidate | `585330 / 8CEC70 / 5A6120` | Normalized; test malformed input separately |

Do not factor out a common library until differential tests on both sides agree. The
manager is a compatibility witness, not a third reconstruction target.

### Process and RPC

`542EE8` → CRT `542C90` → application `4664E0`. The game can launch the daemon as a child.
`472AD0` creates an IPv4 listener via `590DF0` and publishes its assigned port through
`5702A0`. TrainzIPC (`570650`, `G:80C470`) uses a mutex named for the normalized
**parent directory** of `assets.tdx`; append `/-ipc2` for the 0x24-byte shared mapping.
Owner PID at `+04`, port at `+20`.
`G:831D80` reads the port and connects to loopback. We observed one such client/server
pair and a wildcard listener on the assigned port in trial A. This is not a fixed port.
The initial map was static. U2–U3 confirmed discovery, session, both dispatch modes and
the 22/102 exchange on a live copy of the stock daemon. The trace stays private.

1. **Session.** `G:831EAA` / `472588`: little-endian words for signature, protocol value,
   build, flag and index path byte count, then path bytes **without** a NUL. The server
   checks signature, build 61388, length below `0x104` and path equality. A nonzero flag
   contributes to client count `629140`. The per-connection ID is not a Windows PID.
2. **Request.** `G:8321B0` writes three 32-bit words: **command, transaction ID, payload
   byte count**, then payload. ID zero is one-way. The server transaction `472FB0` is a
   0x44-byte object, not the wire format: queued flag at `+00`, connection ID `+04`,
   transaction ID `+08`, command `+0C`, buffers `+10/+28`, time `+40`.
3. **Dispatch.** After registration `467638` opens the gate. `473410` invokes `4730C0`
   directly or queues `473230` (0, 140 and 141 take a distinct queue argument).
   `473810` looks up the sparse registry `629170`; `4737B0` → `4677D0` invokes the handler.
   Unknown command: log and return without reply. Handler failure: close the connection.
4. **Reply.** `4720F0` sends type, transaction ID, payload length and body. Notifications
   use a separate type and notification ID (`471C60`). `G:831C50` reads the reply ID,
   closes the receive gate and signals the transaction through `G:820A60`. The **waiting
   caller** reads length/body at `G:832609/8326A5`, reopening the gate at `G:8327AD`.
   Include that wait and the gate in timing traces, not just socket receive time.
5. **Disconnect.** `G:831610` writes one word (1) and closes, not a complete command.
   `G:8204C0` wakes waiters on failure. `47286B` removes the client; `4732F0` clears
   pending work for its connection ID. Do not assume it cancels a running handler.

Two paired paths for the first differential fixtures:

- **22, KUID lookup:** `G:83B5E0` → `45B900` → `4B6DD0` → `44E6F0` → `44E380`.
  `455010` looks up the exact triple in the `+8C` index. Miss: sentinel `(-1,-1,127)`
  at `627234`. Hit: check the mapping at `+68` for the KUID at record `+18`; do not
  conflate this with selecting the latest revision. Compare 26 and 27 separately.
  Exactly eight bytes each way. `5858F0` / `585970` write/read the asset number, then
  `(author & 0x1FFFFFF) | (revision << 25)` with signed 25-bit author on read. Compare
  `G:8CEDE0` / `G:8CEE60` and SQL conversion `584F30`.
- **102, setting read:** `G:9D6100` → `45BFA0` → `4B31A0` → `449980`. Two PStrings in,
  one out. Startup uses `internet` and `language`. Nonempty PStrings include the NUL
  in both the 32-bit length and payload; null uses zero. Both handlers check input
  exhaustion. The slow-transaction log named 102 on each run, not necessarily a disk wait.

At idle `465D74` checks for over 10,000 ms without counted clients; a separate branch
handles one remaining client. Shutdown closes command hosts, flushes the database,
closes RPC and network connections, suspends workers, then closes the database.
`45B850` calls `46C240`, which waits for a writer and can save dirty state synchronously.
Wait for daemon exit even when the game has already closed.

### Three files, two storage mechanisms

Paths relative to the copied `UserData`. `46DBB0` calls the index loader `46D800` and
SQL setup `4751F0`. Check both results on reopen; a valid SQL file is not proof of a valid
index or backup.

| Path | Contract established for this build |
|---|---|
| `assets.tdx` | Main binary index. `44D9A0` opens it; `44CC90` parses the stream. `44B260` wraps writer `44AC20`. |
| `cache/assets.tdx` | Temporary index path during replacement, not the normal live index. Inspect interrupted saves separately. |
| `cache/assets.bku` | Previous generation in the TDX format. Startup `46D800` can use it when the live file is unavailable. Not an SQL backup. |
| `assets.sql` | SQLite dependency database. Wrapper setup `590320` / `5906A0`, schema logic `474340`. Sidecars `-wal` and `-shm` observed while running. |

**TDX.** The first three little-endian 32-bit words are magic `CEEBA2DB`, version 50 and
file size in bytes (backfilled). Check the length against the file, not just the signature.
`44CC90` checks the magic at `44CD8F` and size at `44CDA6`. Its version dispatch includes
20–50 except 37 (`44D97C`); table membership is not proof of full compatibility. Above
version 33 there is a stream-wrapper word at `+0C`. For v50 the first **logical** word
after it is the nonzero record count, not a raw field to read out of the wrapped file.

`4588C0` writes and `458320` reads variable records. The in-memory size `0x78` is not
a disk stride. In order, with hex offsets referring to **object fields**:

1. KUID, strings at `6C,50,70,74,4C,5C,60,64,68`, then KUID at `18`.
2. 26 flag bytes, u32 at `0C`, float build at `14`, byte at `2E`, three u64s at `30,38,40`.
3. Strings at `48,54`, u32 at `10`, then bit zero of `25` as a byte (new in v50).

Two mapping tables follow (`443DA0` / `4442C0`): version 1, KUID triples, sentinel.
Later sections include state `+C0`, build 61388 and a counted KUID list.
The [snapshot reader](#snapshot-checks) is not a writer or a repair tool.

**Recovery.** With fallback enabled, `46D800` can try the **temporary index first**, then
the BKU. A valid temporary file can replace the backup. Successful recovery reconciles edits,
sorts and writes a new primary. If neither works, the `46AF50` prebuilt fallback can
replace the working SQL file too. Test only with disposable copies.

**SQL.** Quiescent lab snapshot: `TADDatabaseVersion(Version)` has one row, 2.
`Dependencies(Parent BIGINT, Dependency BIGINT, DependencyBase BIGINT)` has an index on
each column, no triggers or views. The schema path includes an `ALTER TABLE` for
`DependencyBase`; this version is neither TDX version 50 nor the SQLite version. There is
no evidence here for a transaction spanning the binary index and SQLite. Inspect only
closed snapshots and retain any journal sidecars with their database.
`474780` replaces one parent's edges using a savepoint. `474AF0`, `474CB0` and `474E70`
query forward, reverse and base-plus-revision-range dependencies. `4751F0` requests
`cache_size=-524288`; the open path requests WAL and exclusive locking. Exercise schema
failure only on disposable copies: `475260–475345` can recreate the database.

### Write scheduling and contention

- `447D60` sets dirty bits at `629090`. A new bit-0 request can invoke `46AD00`,
  removing stale temporary/backup files and **renaming the primary to BKU before the
  next write**. A missing primary is not necessarily corruption.
- Main loop `465CD0` → `46B970` gates on pending work and dirty mask `0x5B`. It tests
  IPC timing against 5 s, activity against 15 s (bit 0) or 120 s otherwise, and elapsed
  time from `62331C` against 120 s. `44E6F0` updates `628C38`. No fixed 45–90 s period.
- `46B820` starts a `Jet::Thread` with entry `46B810` → `46B560`. This is the call the
  historical patch skips. **Shutdown also reaches this entry** via `467690` → `46B910`,
  then waits. Calls at `46DA3D`, `46DB59` (recovery) and `46C288` (dirty close) bypass
  the entry. A shutdown write in a patched log does not prove every flush ran.
- `46B560` writes `cache/assets.tdx`, removes any current primary and renames the
  temporary file into place. This is not atomic replacement. Failure paths re-mark
  dirty state; success advances the IPC counter at `+0C` via `570180`.
- `44C640` constructs a `Jet::CriticalSection` at `AssetIndex + 0x30` (`628D30`). The file
  writer acquires it at `44B29F`, before opening the file. The success path calls the stream
  writer at `44B351`, closes the stream and releases at `44B393`; `44AC20` takes the same
  section again at `44AC61`. Do not infer that it stays held throughout the later renames.
- Command 22 passes `628D00` at `4B6DF5`. After `456680` succeeds, `44E380` uses that
  object's `+0x30`, calls the lock slot with `-1` at `44E3DD`, and increments its nesting
  count. Command 5 also goes through `460480` → `4B61A0` → `447EA0` to `628D30`.
  For Driver, correlate **the same transaction** at client send, lock attempt/acquisition,
  writer release, reply and frame completion. Separate time queued before dispatch from
  lock wait and disk time. No timed Driver trace yet establishes which command stalls a frame.

### Stock reference cases

Use the [isolated runbook](agents/cutover.md#repeatable-game-checks) and `tools/trainz_lab.ps1`.
Do not launch a daemon by hand or use an installed profile. With both processes gone, park the
lab daemon, configuration, logs and original lab profile outside `game`; use a full disposable
copy without links. Install **only in that lab** the verified stock daemon from the matching
archive. Check `start.json` for its full SHA-256, not just the filename; record the game and
Jet hashes too. Use separate `-Run` names, inspect `-Frame` before `-CloseMenu`, let the
launcher wait for both processes, and require `result.json` verification. Hash all three files
while quiescent between runs. Restore the parked lab files and profile after the last exit.

The following sequence used the original game and daemon with the lab Jet DLLs, offline,
without opening a route. It is an executable reference for future comparisons, not a fresh
Jet build or a claim that the entire lab is retail.

| Case | Input | Observed stock result / acceptance check |
|---|---|---|
| A: warm start | Closed copied profile with all three files | Main menu, command 102, orderly flush; after exit BKU equals the **pre-run TDX** byte for byte. |
| B: reopen | Output of A, no edits | Main menu again, BKU after exit equals A's output TDX. No timer write observed simply by leaving the menu open. |
| C: missing primary | Output of B; move only the disposable primary out, keep BKU, no temporary TDX | Main menu, `AssetIndex::WriteDatabase` before shutdown, new primary present; BKU unchanged at menu. After exit BKU equals that newly written primary. |

All three `trainz` and daemon exit codes were zero, both logs ended cleanly, `assets.sql`
was byte-identical across the trials. Primary and backup were 144,809,817 bytes each in this
fixture. The recovered primary **differed** from its backup; compare asset semantics, not
whole-file equality, for a regenerated index. This checks availability and rotation, not
lossless recovery of every record. No missing or corrupt files were tested on a real profile.

## Win32 fixture

The [game client](../src/trainz) and [daemon server](../src/taddaemon) each link the
[shared code](../src/common) statically. Only the RPC test links both sides. Use a fresh
build directory and the same dependency paths as [Jet](../README.md#-building-32-bit-drop-in-modules).

```
cmake -S src -B build32-all -A Win32 -DIMPLIB=<jet-import-directory>
cmake --build build32-all --config Release --target diff_stream diff_transport diff_rpc
cmake --build build32-all --config Release --target diff_index diff_tables diff_dependencies diff_state diff_filters
cmake --build build32-all --config Release --target diff_config diff_script diff_packages diff_writer diff_scheduler diff_store
cmake --build build32-all --config Release --target diff_info diff_index_tasks diff_tasks diff_downloads diff_archives diff_services TADDaemon
```

In an isolated directory stage retail `KernelStandard_7c.dll`, `ijl10.dll` and the
matching side-by-side `Microsoft.VC80.CRT` directory (including its manifest).
Copy the freshly built tests there. `diff_stream` verifies the [stock SHA-256](../MODLOG.md#taddaemon-build-61388-inventory)
before mapping the PE. It invokes only the selected stream routines, never EXE startup.
The Win32 test reserves the absolute data addresses in its own zero-filled section
and binds those imports and the buffer table there; the mapped code stays untouched.

```
diff_stream.exe <absolute-path-to-stock-TADDaemon.exe>
diff_transport.exe
diff_rpc.exe
```

`diff_transport` uses independent wire peers. `diff_rpc` replays the stock 22/102 cases
over local sockets, then checks interleaved clients, queue cancellation and the split
reply gate. For an optional live comparison use only the [isolated stock run](#stock-reference-cases)
with the game at its menu. Verify the daemon executable path, parent game PID and TCP
port of that exact pair. Run `diff_rpc.exe \"<index-path>\" <verified-port>` before closing
the game. The stock path in this fixture is the lowercase installation path with Windows
separators followed by `/UserData/assets.tdx`. Do not normalize the entire string: the
mutex uses forward slashes but the opening exchange compares the original spelling.

### Component coverage

The progress bar counts 1,252 bytes in 14 distinct U1 bodies from the expanded map:
`4016D0`, `401780`, `4017E0`, `401890`, `404B30`, `57ED30`, `57ED40`, `57ED60`,
`57EDB0`, `57EDD0`, `5858F0`, `585970`, `5859E0`, `585B00`. Do not count the same
functions again for callers, the whole transport based on a frame match, or the game
and manager copies before testing them separately.

- `TBuffer` wraps `Jet::DynamicBuffer`, preserving the 0x1018-byte layout and the
  4096-byte stream cache. KUID fallback applies to each incomplete word separately.
- The listener implements the shared IPC record and session, not process launching.
  Bind only on loopback instead of the stock wildcard address. Bound each frame and
  the pending queue to 64 MiB apiece and cap the queue at 4096 jobs. These are local
  safety limits, not recovered wire constants.
- [Commands.h](../src/common/Commands.h) classifies the 148 IDs by observed role or
  payload shape. Command 0 acknowledges; the snapshot handlers are listed below.
  An unimplemented registered command fails explicitly; an unknown ID receives no response.
- `RpcServer::Serve` runs per connection. For a nonzero session flag supply worker
  threads with `RunWorker`; `PumpMain` skips requests excluded by mask `0x10`.
  Disconnect cancels unclaimed jobs for that session only. `RpcClient` correlates
  concurrent replies by ID; the matching caller, not the receiver, reads the payload.

### Snapshot checks

The Win32 server builds the [SQLite 3.7.10 amalgamation](https://www.sqlite.org/sqlite-amalgamation-3071000.zip)
with `SQLITE_THREADSAFE=1` and `SQLITE_TEMP_STORE=1`. For offline configuration add
`-DFETCHCONTENT_SOURCE_DIR_SQLITE3071000=<absolute-directory-containing-sqlite3.c-and-sqlite3.h>`.
Verify the archive SHA-256 `e7b1f8f98bbcd6d1fcc8a61a630d6aa6371afad1cbb37ce0d1f888cf13e05cef`
before extracting it. Use this legacy engine only on trusted, disposable fixtures.

```
diff_index.exe
diff_tables.exe
diff_dependencies.exe
diff_state.exe
diff_filters.exe
diff_index.exe <prebuilt/assets.tdx>
diff_index.exe <private/assets.bku>
diff_dependencies.exe <private/assets.sql>
diff_index.exe <private/assets.tdx> <private/assets.sql> <stock.bin>
```

**U4.** `ReadIndex` streams the file and publishes a new snapshot only after the trailer
ends at EOF. `LoadIndex` tries the primary, temporary, backup and prebuilt files in order.
It does **not** move, delete or rewrite files. It does not reconcile edits or replace SQL.
Versions 20–50 except 37 have synthetic record and table checks. Real inputs were v50:
the first table starts at physical offset 47,970,610 after 286,473 prebuilt records and
135,129,101 after 784,709 copied profile records. For the optional `diff_tables.exe <tail>`
case, supply the decoded prebuilt bytes from the first table through EOF, not raw file bytes.
Both real inputs had empty archive lists. Positive archive lookups use a synthetic archive.

**U5.** Copy a closed `assets.sql` and any sidecars together. The tests make another copy
before opening SQLite. They check the engine source ID, v2 schema, sorted dependency sets,
signed revision ranges and reopening. The second step on a completed write repeats it
(`474A4C`/`474A5C`, `531BD1`); the SQL rows can contain duplicates. A failed insert need
not undo the other edges. The v1 backfill at `474512` names a different table. On ordinary
v1 inputs the wrapper rolls back and reports `RecreateRequired` instead of deleting the
input as the stock retry can. Open a separate new file to create v2.

**U6.** Build a snapshot before sharing it with RPC readers. Keep the attached dependency
database alive for the lifetime of those readers. Tests cover two clients, explicit
replacement maps rather than highest-revision selection, dependency cycles and missing
or faulty children. Fault and warning flags use saved validation results; recomputing
stale package validation belongs to U7. Filter limits are 64 levels, 4096 nodes and
1,048,576 candidate IDs per request.

| Commands | Snapshot operation |
|---|---|
| 2, 72 | Filter in display order, count records |
| 22, 26, 27, 71, 75, 76 | Linked KUID, individual and batch replacements |
| 42–46, 60, 66 | Dependency and alias sets, existence checks |
| 100, 102, 104, 106 | ACS section, text, integer and KUID settings |
| 190, 191, 198, 200, 201 | Archive handles, lookup by path, label, location and membership |

For private replay, start with the closed snapshot used to make the disposable profile
in the [stock run](#stock-reference-cases). Capture read requests at the offline menu
on the verified connection with session flag zero. Save each exchange as three little-endian
u32s (command, request size, reply size), then the two payloads, with no framing or file
header. Keep captures out of Git. The local listener replays each request and compares the
entire reply. The 61388 fixture has 52 exchanges across 24 commands, including the full
display order, ties, combined filters, positive links, typed settings and archive misses.

### Private profile checks

**Use a disposable, closed copy, never a real profile.** `AssetStore` is a writable,
single-owner library. It can move a primary index on the first mutation. A BKU does
not include the packages or SQL database. Keep an independent copy of the entire
profile. The standalone service and Content Manager cutover are not part of this fixture.

```
diff_config.exe <private/local/hash-00>
diff_script.exe
diff_packages.exe "<private/local/hash-00/kuid 118606 140964>"
diff_writer.exe <private/assets.tdx> <new-file.tdx>
diff_scheduler.exe
diff_store.exe <private> <prebuilt>
```

All six tests can also run without arguments on synthetic fixtures. The optional
two-directory store test expects the specific closed 61388 fixture: 1,399 local
and 832 original folders. It copies SQL, checks the warm scan, then starts with
286,473 prebuilt rows, scans all packages and checks the union of 288,016 KUIDs
before and after writing and reopening. The 784,709-row warm profile includes other
catalog data that cannot be rebuilt from those folders. Two local copies overlay
builtins; their builtin locations must survive the scan.

**U7.** `LocalPackages` checks directory stamps (`457510`, `57F700`), updates
dependencies, and handles import, edit, commit, revert, removal and invalidation.
Displaced directories stay in private `.package-*` folders. Config and GS checks
cover text and ACS, resources, dependencies, includes, class hierarchy and kind.
Legacy integer asset numbers, empty fields and binary thumbnails occur on disk.
Text export refuses unrepresentable fields instead of dropping them. Checks include
required tags, JIRF chunks, LOD references, image and texture structure, not full
mesh or texture decoding. Installed `config.chump` packages can retain both the
texture descriptor and its compiled data. Script lookup includes shipped `.gs`
files and declared libraries in the private profile. The standalone tests check
the parser and compiler interface; the lab service uses the retail compiler below.

**U8.** Pass the writable store to `RpcServer`, call `Tick` on the main loop, stop
readers and check `Close()` before destruction. Tests exercise updates to repair
state, ratings and typed settings and the coalesced note 0 mask. Snapshot writes
hold the same recursive lock as lookup; disk publication releases it. `570180`
increments IPC only on success. A separate lock excludes rotation during publication.
`WriteIndex` only creates a new file. Both supplied v50 files round-tripped byte
for byte, including the 144,809,817-byte profile. This is not a general guarantee
for different seeds, older versions or null versus empty strings.

**Stock comparison.** On a disposable copy, unmodified TADDaemon accepted the
re-encoded TDX and returned the complete KUID list in the same order. A and B
rotated the preceding generation. In C the missing primary was recreated by the
menu; command 5 returned 100, matching `46DAA6`. All three exited cleanly and the
SQL hash stayed unchanged. During an all-retail Elevated Railroad run, a separate
loopback client changed a rating (50) and timed a linked lookup (22) triggered by
creation of `cache/assets.tdx`. The same eight bytes took 0.1 ms before, 1,674.7 ms
during and 6.8 ms after the write. A pending `note 0` carried mask 1. This is a
single observed client wait, not a frame-time measurement or a scheduling fix.
The train reached 11 km/h and stopped at 34 m; exit without saving was verified.

**U9.** Recovery tries temporary TDX and BKU (level 100), then prebuilt or local
reconstruction after backup loss (150). Failed v1 SQL recreation preserves the old
file as `cache/assets.sql.invalid`; a previous rescue copy blocks replacement.
Tests cover corrupt and truncated input, a stopped rename, a locked target, short
writes and size backfill failure, shutdown failure and restart. Disk exhaustion is
simulated by a bounded output stream; the host disk was not filled. No transaction
spans SQL, package directories and TDX. Error-path tests are not stock crash parity.

### Offline service checks

Run the six additional `diff_*` programs above with no arguments in the same isolated
Win32 fixture. `diff_downloads` uses a local gzip listing and a synthetic CDP, not an
account. Export one self-authored, script-free library containing `config.txt`
and a separate payload file with the retail tools. Run `diff_tasks.exe <cdp>
<source-dir>` and `diff_archives.exe <cmpa> <source-dir>` against those exports.
The server does not contact the DLS, load arbitrary TNI providers or implement
product-key operations (131–133). Command 271 checks the shipped precompiled
`gs.gsl` against the private copy.

Use the [lab runbook](agents/cutover.md#repeatable-game-checks), including the **newly
built** window helper. Park the old lab files outside `game`, stage a disposable full
profile and the new Win32 `bin/TADDaemon.exe`, and pass the SHA-256 of the **build
output** to the launcher. Never stage it in the installed game. The executable requires
`TRAINZ_TAD_LAB` matching its own `.scratch/game61388/game` root. The launcher sets this
only in the hash-checked mode. Its log contains command metadata, not request payloads.
Keep the hash-checked build 61388 `bin/TrainzUtil.exe` in place. The service uses
it for `tadcommandhost` and `compile`, not as a substitute database server. For
shutdown checks use retail DX9 with the [local TNI allocator correction](../MODLOG.md#trainznativeinterface-keep-the-static-sentinel-on-the-vc80-heap).

```powershell
$hash = (Get-FileHash build32-all/Release/TADDaemon.exe).Hash
./tools/trainz_lab.ps1 -Run game-only -DaemonHash $hash
./tools/trainz_lab.ps1 -Run manager-only -DaemonHash $hash -Manager
./tools/trainz_lab.ps1 -Run shared-game -DaemonHash $hash
# While shared-game is at the menu, from another shell with the same $hash:
./tools/trainz_lab.ps1 -Run shared-manager -DaemonHash $hash -Manager -JoinRun shared-game
```

Inspect each client's own `-Frame` before `-CloseMenu`. For a joint run check that
both clients use the same local listener and that the survivor still responds after
the first exits. Both monitors wait for the service to close. `-ProbeDaemon` instead
starts just the staged executable for a loopback replay; connect within ten seconds
of readiness. A deliberate rejection (e.g. 195 with an invalid handle) belongs in a
probe, not a clean game run. Save the reports and restore the parked files after all
processes exit. This is a compatibility check, not a replacement for the stock oracle.

### U10–U11 evidence and limits

The Win32 Release service uses the same profile key and loopback handshake as the
retail clients. `4BF5A0` resolves `file://trainz/data/` and `file://trainz/asset/`;
`4D1680` requires a nonempty Jet file, and `461850` writes the relative path **and**
the substitution name. A cache-only implementation loses the menu artwork. Bare
properties in `string-table` are type 5, distinct from `""`; treating the next key
as their value drops the route menu and settings libraries. The 259 text configs
from the lab's `Base.ja` parse; this is not a byte comparison of every config.

The isolated service matched 91 captured responses in each session mode. For 16
local URL cases, compare the status bytes after the connection-specific 64-bit
handle, then query 232 and release with 231. Invalid archive handle 195 closes
the connection. The earlier 52 read-only cases and both index round trips still
match. All 20 test targets passed with each KernelStandard.

`TrainzUtil` requests language (102) even with `-notadclient`. The listener must
serve settings during cold validation without waiting for the package lock. The
host registers with 140 and returns 141 on the same connection. Two concurrent
validations used one host. The 30-second idle disconnect (`45A545`) and subsequent
restart passed with Content Manager open. For 64, compiling by leaf in a private
workspace regenerated the same 1,300-byte GSL as retail from an empty asset cache;
a type error returned false. This is not a native port of the GS compiler.

The retail CDP and CMPA of a local library survived import and reopen with the
original payload. For 195, opening an archive-only KUID for edit (`4BBF60`) gives
the host an empty directory to populate before commit. Unlike validation (`47698B`),
`464D68` and `4653AB` read diagnostics on a different stream. The archive handlers
read the host reply from offset zero. In particular, both services returned `00`
for 211 while writing a valid 275-byte file identical except for the generated
archive ID. Check the file and reimport it; the response alone is not proof.

With the retail TNI, Trainz previously faulted after `End.` in both joint runs
and in stock controls. The unload probe saw the CRT-owned tree sentinel reach
the replacement free callback once with retail TNI and never with the correction.
This identifies a teardown defect, not the stack of every earlier crash. With
only that DLL corrected on the retail DX9 stack, solo and joint runs passed in
both exit orders. The survivor kept the same daemon PID and socket; the clients
and daemon exited 0. Elevated Railroad reached 11 km/h, returned a matching 23
in motion and stopped at 26 m before exiting without saving.

No stock daemon image was needed by the replacement. Stock reopened the modified
profile (784,711 rows including the two test assets) and resolved the imported
package. These are isolated offline checks, not coverage of arbitrary third-party
content, network transfers, accounts or external TNI services.

## Reconstruction units

U0 ends at evidence and reference cases. Each next unit uses Win32 Release and the original
client/service as an oracle. Do not count registration labels as implemented commands.

| Unit | Scope | Exit check |
|---|---|---|
| U1 | Shared `TStream` / `TBuffer` primitives and KUID codec | Compare bytes, read cursor, return and failure state for 0, asymmetric words, revision boundaries, invalid KUID and truncation. |
| U2 | Startup, service discovery, session and framing | Both directions of one captured exchange agree on lengths, IDs, errors and disconnect. |
| U3 | Command registry, transactions and workers | Classify all 148 entries; replay 102 and 22, interleaved clients, cancellation and pending replies. |
| U4 | Read-only TDX and archive tables | Compare record boundaries, versions, lookup results, malformed length and missing-primary fallback. |
| U5 | SQL wrapper, version 2 schema and dependencies | Compare edges, base revisions and upgrades on closed copies using the stock engine behavior. |
| U6 | Asset state, version selection, filters and settings | Client-visible results and ordering, including obsolete, missing and faulty dependencies. |
| U7 | Local packages, validation and script integration | Compare cold/warm scans, edits, imports, removals and invalidation on local fixtures. |
| U8 | TDX writer, timers, backup and shutdown | Preserve stock locking and scheduling; reproduce A–C and trace a scheduled save in Elevated Railroad. |
| U9 | Repair and error handling | Compare corrupt/truncated index, backup loss, interrupted replacement, disk full and restart. |
| U10 | Remaining tasks and queues | Cover outstanding dispatch entries and offline download/commit lifecycle without live accounts. |
| U11 | Standalone service cutover | No stock executable dependency. Game and retail Content Manager independently and together; reopen both ways. |
| U12 | Intentional changes, only after parity | Separate source-only suppression experiment, durable scheduling fix, SQLite qualification and x64 checks per [plan](../PORT_PLAN.md#taddaemon-and-the-game-client). |
