# TADDaemon — build 61388

**Current portable build: FP6.1 for offline Win32 testing.** This is the
[FP6 comparison](#fp6--independent-review) plus the
[RPC 23 scheduling change](#rpc-23-and-idle-validation).
The [Release and Lab builds](#offline-service-checks)
serve the original Trainz and Content Manager
without the original daemon. Both keep periodic saves and use SQLite 3.55.0
by default. Use only disposable copies of build 61388.
See the [three-way Driver check](#fp6-driver-measurements) for results from
the portable FP6 executable, separate from the historical U12 measurements.

The historical [U13 results](../MODLOG.md#taddaemon--u13-win32-tester-build)
cover startup, upgrade, catalogue access and Driver. They predate the three
Content Manager fixes (`3fefa7e136`) and FP0–FP6. The [command ledger](../tools/tad_rpc.tsv)
distinguishes local, partial, offline and rejected cases; comparison does not
mean complete game or network parity. The game still uses its own RPC client,
and the service uses retail `TrainzUtil` for command hosting and script
compilation. The [x64 checks](#u12-compatibility-and-recovery) cover storage,
not the full service. The U0 section below describes the **original** executable.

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

The bands are triage, not source ownership. The SQLite block has **11** targets of
incoming resolved calls from outside: ten bodies plus the `528D90` open_v2 thunk to
`5289A0` (20 call sites, 17 pairs, ten callers). The version getters at `4EE6B0/C0/D0` return
3.7.10, the matching source ID and 3007010. `4E27F0` indexes `TEMP_STORE=1`, `THREADSAFE=1`;
this is not a complete compiler command. The CRT area includes `__alloca_probe`, arithmetic,
exception helpers, startup and imports, not a second application. Keep `CXSQLiteDatabase`
and Trainz's queries **outside** the SQLite replacement. Recheck boundaries against upstream
source; e.g. the three tiny getters were not even functions in the default map.

The expanded graph has 31,200 call rows, 14,155 external-call rows and 13 tail rows;
21,251 distinct ordered pairs ending at local non-thunk bodies. These are resolved static
references, not observed traffic or all possible virtual targets. In particular a callback
pointer is not a direct call edge. The original IAT-only census counts a different subset.

### FP0 — functional parity inventory

The [parity plan](../PORT_PLAN.md#taddaemon-functional-parity) starts with the stock
image, not the patched lab EXE. This is a static work list, **not** a count of features
implemented in C++. The clean import and the expanded U0 project agreed on every entry,
size, thunk flag, registration, slot and resolved call row. All 13,948 U0 entries retain
their sizes. The clean project is authoritative for types; do not overlay earlier drafts.

| FP0 group (exclusive, thunks first) | Entries |
|---|---:|
| Thunks | 305 |
| Exception handlers | 7,557 |
| SQLite band, including the three getters | 1,074 |
| CRT/compiler band | 39 |
| Application, shared and unclassified candidates | 5,691 |
| Total | 14,666 |

- `542D07/542D3C` pass `[5CB584,5CB590)` and `[5CABEC,5CB580)` to CRT startup.
  Of 614 non-null targets, 611 were absent in U0. The 640 direct `_atexit` registrations
  at `5425E7` identify 614 targets, 14 new. Roles can overlap; initialization and cleanup
  wrappers are not necessarily daemon logic. `568060–56806D` calls a table indexed with
  a 12-byte stride. Aligned MOV/PUSH code addresses are **candidates**, not call edges.
- `430043–4303EC` populates a runtime jump table used at `430413/430429/43043F`.
  The 117 stores select 114 distinct destinations, not 114 functions. Keep the separate
  `dispatch.asm` and `roots.tsv` alongside the ordinary function graph. A `jump-call`
  is a Ghidra call flow from that listing, not a proven C++ call. Computed targets,
  EH continuations and unreferenced code are not exhaustively recovered. In SQLite,
  `5194A7` branches to `5194AD` with EDI saved by `5194A0`: retain the raw split,
  not two independent APIs. Compiler helpers also occur outside the CRT band.
- 220 working names, 170 explicit prototypes. RTTI at `62320C` and the call at
  `4677DF` support bool cdecl handlers with three references, modeled as pointers.
  `47316E` copies **two IDs** into the parameter, not a connection pointer. The
  `0x44` transaction holds two `0x18` dynamic buffers. The `0x1018` TBuffer cache
  starts at `+0C`. Do not infer the custom register arguments of `471BE0/471C10`
  from a standard thiscall prototype. Command and field labels are descriptive.
- All 4,987 U0 candidates plus 704 additions were requested. **5,199** bodies had
  no reported warning, **489** had warnings and **three** failed. All 148 handlers
  yielded C; inspect IDs 30, 32, 100, 122, 195 and 211 against instructions. Include
  the log-only read diagnostic for `41F940` at `03020100`. No warning is not proof
  of a complete control-flow graph.

| No structured C | Diagnostic | `failed-flow.tsv` instructions |
|---|---|---:|
| `4A29A0` (called by repair slot 5 at `475C9B`) | Block structure did not collapse | 1,584 |
| `4A4E50` | Block structure did not collapse | 58 |
| `583BF0` | Memory range exceeded address space | 519 |

#### Repeat FP0

Use Ghidra 12.2 with default PE analysis, an empty project directory **outside**
hidden paths and a fresh ignored export directory. From the repository root in
`cmd.exe`, set `HEADLESS` to `analyzeHeadless.bat` and `STOCK` to the unmodified
`TADDaemon.exe` above. No previous project, seed file or U0 export is needed.
Stop on script errors even if headless returns zero.

```bat
set "P=%CD%\build32-tad-fp0-clean"
set "D=%CD%\.scratch\tad-fp0\proof"
set "S=%CD%\.scratch\tad-fp0\scripts"
mkdir "%P%" "%D%" "%S%"
for %f in (TadInventory ExportFunctionStats DumpAllAsm DecompileAll) do copy /y ghidra_scripts\%f.java "%S%\"
copy /y notes\ghidra\ClassGraph.java "%S%\"
call "%HEADLESS%" "%P%" FP0 -import "%STOCK%"
call "%HEADLESS%" "%P%" FP0 -process TADDaemon.exe -noanalysis -scriptPath "%S%" ^
  -postScript TadInventory.java "%CD%\src\common\Commands.h" "%D%" ^
  -postScript ExportFunctionStats.java "%D%" -postScript ClassGraph.java "%D%" ^
  -postScript DumpAllAsm.java "%D%\tad_asm.txt"
call "%HEADLESS%" "%P%" FP0 -process TADDaemon.exe -noanalysis -readOnly -scriptPath "%S%" ^
  -postScript DecompileAll.java "%D%" "%D%\candidates.txt" > "%D%\decomp.log" 2>&1
python -I tools\tad_inventory.py "%D%" "%D%\decomp.log"
```

[TadInventory](../ghidra_scripts/TadInventory.java) checks the original SHA-256,
image base, pointer size and [commands](../src/common/Commands.h). The
[join](../tools/tad_inventory.py) validates map and registration fingerprints,
joins diagnostics to VAs and writes `inventory.jsonl`. `asm_line` and `c_line` are
one-based headers in `tad_asm.txt` and `TADDaemon.exe.c`. `callees` are distinct
kind/target pairs; retain `calls.tsv` for multiplicity, `roots.tsv` for sites and
`slots.tsv` for secondary tables. Optional `--shared` takes U0 `SharedCode/triple.tsv`
as comparison hints only. Keep all generated data local. FP1 starts with these VAs,
including failed and warning-bearing bodies, not just the clean subset.

### FP1 — correspondence

After FP0, run `python -I tools/tad_correspondence.py .scratch/tad-fp0/proof`.
Use one clean export: `inventory.jsonl`, `roots.tsv`, `datarefs.tsv`, `calls.tsv`
and `tad_asm.txt`. The [RPC routes](../tools/tad_correspondence.py) and
[reviewed helper groups](../tools/tad_correspondence.tsv) target the store-backed
server at `3fefa7e136`. The local `correspondence.jsonl` has one row per candidate;
join `entry` to `inventory.jsonl` for assembly, diagnostics and slots. The tool
checks the candidate VA/RPC fingerprint and rejects duplicate or unused links.
`direct_rpc_callers` uses only resolved call and tail edges from handlers, not
transitive reachability, virtual dispatch or task ownership.

All 148 registrations have a C++ dispatch destination, **including rejections**.
`identified` means a role or route, not a match. `related_tests` names relevant
fixtures, not executed scenarios. `unknown` is an explicit unresolved contract.
`partial` marks a limited counterpart; `divergent` marks a static discrepancy.
Keep deliberate changes separate. No entry has been promoted to matched or
differentially verified on the strength of the dispatch map.

**FP1 exit:** the static register accounts for every one of the 5,691 candidates.
148 handlers and 1,438 helper entries have reviewed routes or roles. That includes
all 217 distinct direct targets in the FP0 handler graph. Another 870 entries
are the independent static-string pairs below. The other 3,235 have structural
evidence or an explicit unknown, **not** an inferred C++ equivalent. Keep
the status and its `basis` together. The catalogue uses six-digit hexadecimal
VAs, `module:symbol` lists and fixture stems; the generated file uses eight digits.

The register has **3,084 identified**, **299 partial**, **30 divergent**,
**31 intentionally different** and **2,247 unknown** entries. Those are addresses,
not independent bugs. Of the 1,761 entries with source links, 870 are static
string wrappers. An unknown is not a missing implementation. Start the next
passes at the affected RPCs, then follow the recorded sites through the unknowns;
do not promote a helper solely because a caller or an imported library is mapped.

| Field | What it establishes |
|---|---|
| `source`, `related_tests` | Reviewed counterpart or comparison site and relevant fixture. Empty means no such link established. Multiple entries may share one symbol, including inline and replaced ownership logic. |
| `basis`, `note`, `follow_up` | Reviewed, static-string or structural evidence. An unknown keeps a reason and a concrete next check. A slot identifies a dispatch position, not its behavior. |
| `transfers`, `callers`, `indirect_sites` | Site, opcode and target for literal candidate `CALL`/`JMP` transfers, their reverse index and register-based transfers. Distinct from Ghidra's inferred graph. |
| `slots`, `table_refs`, `roots` | Actual slot memberships vs references to table storage vs registration sites. None creates a fictitious call edge. |
| `from_source`, `to_source` | One shortest directed VA path from or to a source-linked endpoint. Use its first or last row for navigation only. No propagation of ownership, fixture coverage or match status. |
| `from_boundary`, `to_boundary` | For an interior unknown with no source path, a directed witness to or from a reviewed body, registration, import or RTTI reference. This locates it without assigning a source identity. |
| `imports`, `jet_dependencies`, `jet_tests` | Named imported methods and links for unambiguous Jet names without a direct replacement. Overloads are not disambiguated. These are dependencies, not replacements of the caller. |
| `decompilation`, `diagnostics` | Independent of mapping state. Use `asm_line` for the failed and warning-bearing cases and `c_line` only as a reading aid. |

#### Findings for the differential passes

- **Background validation (FP3/FP5).** The main loop at `465D38` calls `465C40`.
  `465C58–465C68` skip when a worker is pending (`628F2E`) or repair is active
  (`475CC0`, pointer `6291CC`). `465C77/465C7E` select `4656D0` and set the
  pending flag. This is a queued callback, not a direct call. Under the index lock,
  `44B70D–44B77C` walks `[+AC,+B0)`, requires a nonempty `+60` or `+68` path,
  checks listing when `+2C & 20h`, then accepts rows missing any of the `C4h`
  bits at `+25`. Each hit increments the count and overwrites the result; it is
  the **last** matching KUID. `465748–465780` lock the selected record, check
  missing dependencies, faulty dependencies and the record itself; `46579F`
  clears the gate. This is separate from warm startup and explicit repair.
  Stale reads at `455556` or `4B0BED` can invoke `4594B0 → 4765B0` at `4595A4`,
  invalidating dependent records at `459671`. [State queries](../src/taddaemon/AssetState.cpp)
  use cached fault and warning flags; [Flags](../src/taddaemon/tests/diff_state.cpp)
  explicitly checks the stale case. Check two stale rows, an edit-only row,
  repair overlap and host failure, including dirty state after reopen.
- **Shutdown (FP2/FP5).** For a true RPC 270 with a reply ID, `4622C2` calls
  `45E610`, which broadcasts `200h` via `471E00` at `45E6A3` inside the handler.
  Only after `473199` returns can the reply be sent at `4731E0`.
  The FP1 baseline replies first and accepts zero or one counted client while
  draining. `465D66–465D6E` test exactly one. See [FP2](#fp2--rpc).
- **Queue (FP2).** `48129E/4812B8` prepend each 12-byte ID in command 57.
  `47F762/47FA56` visit the resulting list forward. [UploadCommand](../src/taddaemon/DownloadQueue.cpp)
  appends in input order in the FP1 baseline. See [FP2](#fp2--rpc).
  `4695EF/4695F2` send request-change notice 4; polling is not evidence that
  the client received it. No external service is needed for the offline cases.
- **Metadata (FP3/FP4).** `4461B9/4461C9` require a two-character region
  and call `4B45F0` for table membership. [LocalConfig](../src/taddaemon/LocalConfig.cpp)
  lacks that filter. `57551C/57554B/5755FB` prepare the ACS header with
  version 1 and write its tree; [WriteTree](../src/taddaemon/IndexTables.cpp)
  preserves the input version. Distinguish logical equality from byte identity.

#### First discrepancy: repair levels and progress

This section describes the FP1 baseline. See [FP3](#fp3--asset-lifecycle)
for the subsequent repair implementation and the remaining limitations.

- **Start (3).** `45D6D0` reads a level and a flag, constructs a remote log
  from the two request IDs at `45D784`, then calls `4B6170` → `4B60A0`.
  The task constructor `475E00` stores level, flag and log at `+28/+2C/+30`.
  Slot 5 `475BE0` passes the level and flag to `4A29A0` at `475C9B`.
  The first word is not a log ID. `475E80` prefers the supplied log; `4A4190`
  selects user/system reporting. [PackageTasks](../src/taddaemon/PackageTasks.cpp)
  keeps the owner and level, not the request log or the user flag.
- **Existing records.** `4A2D15/4A2D39` enter a pass from level 20; `4A2E42`
  calls `4A0A10`. At `4A0A7F–4A0A9A`, levels up to 50 require `+24 & 0x80`;
  level 20 also requires `457500` to match `+64` against `628E80`. The initializer
  `5BBF00–5BBF18` interns the base package there. This is a selection predicate,
  not evidence that every selected record changes.
- **Discovery.** `4A3038` supplies thread entry `4A2960`, which calls `4A1870`.
  `4A191C` visits base via `453240`; `4A1951` skips the builtin list at level 20.
  At 50 the builtin list runs but `4A1FED–4A2004` skips the private-folder
  paths through `453400`. In the replacement `PackageTasks::Tick` sends levels
  20 and 50 to [AssetStore::Repair](../src/taddaemon/AssetStore.cpp) without
  scanning. A pending state at or below the requested level can be cleared
  without the corresponding checks. For 100/150, [LocalPackages::Step](../src/taddaemon/LocalPackages.cpp)
  scans private folders, not the stock archive list.
- **Progress (4).** `4603E5` calls `4B75A0`, reading progress and text through
  `475D40/475D70`. `475CD0/475D00` publish them separately at `+38/+3C`.
  The original has distinct deletion, addition and change phases; `4A3508`,
  `4A3790` and `4A39D8` gate further phases at 150, 150 and 100. The replacement
  derives the fraction from remaining items and exposes only start/changes while
  active. [Task checks](../src/taddaemon/tests/diff_tasks.cpp) exercise 100/150,
  cancellation and an intermediate fraction, not exact phase text or 20/50.

Next compare identical disposable profiles at all four levels: records and edges
before/after reopen, pending state, owner-only notices, cancellation and progress
ordering. Do not equate this explicit repair path with the normal warm startup:
`46DBD6` skips `46D800` on a readable primary. Keep the warm reopen and validation
cases in [diff_store](../src/taddaemon/tests/diff_store.cpp), the open builtin
draft in [diff_packages](../src/taddaemon/tests/diff_packages.cpp) and host reply
ordering in [diff_rpc](../src/taddaemon/tests/diff_rpc.cpp) as separate checks.

#### Other failed decompilations

`4A4E50` handles empty, Base, Data and named mount inputs, calls `488FD0` and
stores a handle and status. `4A4F00` calls `488E50` on release. The repair path
uses the pair at `4A3395/4A33E6/4A33F9`. [InfoQueries](../src/taddaemon/InfoQueries.cpp)
caches archive substitutions until destruction; verify failures and lifetime
separately. `583BF0` prints key/value diagnostics and recurses at `58402E`.
The two other direct call sites `478E1C/47A724` are outside the offline scope;
no C++ counterpart is claimed. Indirect consumers remain unknown.

#### Remote logs and host streams

The FP0 graph has **19** direct handler callers of `444720`. This is not a
count of messages. `444766/444773` save the connection and transaction IDs;
`444779` connects the pipe. `59CA50` can append through `403370` and dispatch
the list update at `59CCE5`. The message key is interned at `5B7070` in
`62D7BC`. Slot 1 (`4445C0`) checks it at `4445EB`, writes the transaction ID,
serializes entries since the cursor at `+60` via `59C8C0`, updates the cursor
at `444699`, then calls `471F10` with notice 3 and the owner at `4446AB–AE`.

- For RPC **6, 7, 30, 33, 34, 36, 39, 40, 48, 49, 61, 63, 64, 65** the
  registry checks both edges `handler → log_writer → 59CA50` as well as the
  constructor. Examples: backup `4BBADF`, restore `4B777D`, commit `4B8F9F`,
  package build `49625B`. These routes have no equivalent client report in
  [RpcServer](../src/taddaemon/RpcServer.cpp). Verify triggering inputs,
  recipients and ordering before changing any handler. Repair (3) instead
  passes its log to a task.
- For **37/38**, `47698B` reads diagnostics from the local host response and
  `47699D` reads the subsequent status byte. `59CE3A` bypasses the entry loop
  on zero count, but `59CF19–59CF67` still dispatches through `402970`.
  The replacement suppresses empty reports. Capture empty as well as nonempty
  responses before deciding whether a wire-visible difference is required.
- For **195/211**, do **not** skip the prefix in the host buffer. After the two
  pushes for `45AAD0`, `464CED/465335` reload the RPC output argument into
  EBX/EDI. It is that argument, not the local host result, passed to `59CD80`
  at `464D68/4653A6`. The count read at `464D9C–464DB2` and byte read at
  `4653AB–4653B8` use the rewound local streams at stack offsets `11E4/12D8`.
  [RunHost](../src/taddaemon/ArchiveTasks.cpp) and the [archive test](../src/taddaemon/tests/diff_archives.cpp)
  preserve the byte-zero behavior. A false export result alone does not imply
  the file was not written. Notice emission remains a separate question.

#### Storage discrepancies to replay

| Stock instructions | Replacement | Discriminating case |
|---|---|---|
| `458194 → 4B5C30`: `4B5CB8` takes the same branch for a vertical bar as for a space. `4B5CDF` appends a semicolon and `4B5CF5` loops. | [BuildSearchText](../src/taddaemon/AssetRecord.cpp) stops at the bar. | Search for `beta` in a name made of `Alpha`, a vertical bar and `Beta`, with no explicit keywords. This is separate from matching an existing token list. |
| `49DE3C/49DE57/49DE7B/49DE97` insert the lowercased author node. | [Metadata](../src/taddaemon/IndexTables.cpp) retains spelling. | Mixed-case author on read and rewrite. An RPC difference is not yet established. |
| `46FFBA–46FFE9` reset future timestamps, `46FFFD–470007` assign the string `0` at `5F071C` for formats 1/2; `46F674–46F69E` write format 3. | [Trailer and metadata writer](../src/taddaemon/IndexWriter.cpp) preserve the input version, name and time. | Old download table, and a future timestamp in a current table. |
| `48C593` skips null IDs; `48C213–48C267` count and write retained members. | [Archive](../src/taddaemon/IndexWriter.cpp) reconstructs empty slots. | Save and reopen a row with a hole between two valid IDs. Compare member order and serialized count separately. |
| `5902BA` calls step but `5902F3` returns zero after successful preparation. `475938–475951` check accumulated preparation errors after five prepares. | [Exec](../src/taddaemon/DependencyDatabase.cpp) checks execution too. | Distinguish preparation failure from execution failure during schema creation on an isolated copy. |

`475268–475316` can close, remove and recreate incompatible SQL state;
`474340` can continue after a migration error. Preserve rollback and input
quarantine in [AssetStore](../src/taddaemon/AssetStore.cpp), not destructive
stock retry. `46DC3C–46DC51` does not test the result of `4751F0` there;
it does not establish that subsequent stock operations succeed. Similarly,
snapshot batching remains deliberate; it does not explain the separate
reserved field differences at `44AEA6/44AF05/44B003`.

#### Shared startup and exit code

435 initializers have the same ten-instruction shape as `5B7070`. Each loads
the cache through `5CA614`, calls `PStringCache::Create` through `5CA618`,
stores a distinct node and registers an exit callback at entry `+1D`. Each
paired callback reads that same slot and guards `Destroy` through `5CA610`.
`static_slot` and reciprocal `paired_va` link these 870 rows to the common
[Jet string lifetime](../src/jet/include/jet/PString.h) and its
[cache fixture](../src/jet/tests/diff_ks_pstring.cpp), not to 870 daemon features.
The initializer assumes a live cache; the C++ constructor also accepts a null
cache. No registration order or consumer behavior is inferred. Six more
callbacks with the same destroy shape lack this simple initializer and are
not assigned by this rule. The index (`5BBDA0 → 44C640`, `5C75E0 → 44B9B0`)
and SQL store (`5BC4E0 → 590540`, `5C7C20 → 5904C0`) are separate object lifetimes.

### FP2 — RPC

**Comparison complete, not behavioral parity.** The [contract ledger](../tools/tad_rpc.tsv)
has one row per 61388 registration, sorted by decimal ID. `entries` starts with
the handler VA followed by selected callees, **not** a consecutive call stack.
Each of the 610 helper references has a directed path of literal `CALL`/`JMP`
instructions from that row's handler in FP0. This is a check on the evidence
locations, not proof that every branch ran. `tests` lists `diff_*.cpp` stems.
Use the FP1 register for source links and diagnostics at `3fefa7e136`, not
for current fix status.

| Scope | Commands | Interpretation |
|---|---:|---|
| `local` | 37 | Offline semantics compared; no material difference identified for the described case. Not a blanket match. |
| `partial` | 76 | A specific difference, stricter input or ownership rule, or unresolved behavior remains. |
| `offline` | 30 | Only the offline branch or substitute is tested; no external service, provider or account parity. |
| `rejected` | 5 | 131–133 deliberately unavailable. 282/283 fail at the interface as in stock. No protected operations or provider internals exercised. |

[RequestBoundaries](../src/taddaemon/tests/diff_store.cpp) sends `FF FF FF`
over independent loopback connections for all 148 commands with each session
flag. It checks reply ID, type and body against the empty request for 0, 141,
160, 161 and 190. The other 143 must close without replying. This is a
replacement-side framing regression, **not** a claim that stock rejects every
such input. For example, 182/183 and several archive readers are more permissive
in stock. See individual rows for valid payloads, errors and mutation boundaries.

[Snapshot replay](#snapshot-checks) compares the full 52 recorded replies for
24 read commands. The capture used session flag zero. Reusing the same bytes
through the queued worker checks the replacement's second dispatch path, not
a second stock capture. Neither replay exercises writes or asynchronous notices.

- **270, shutdown.** `46228E–4622B4` require exactly one byte; `453E70` treats
  any nonzero value as true. `471E00` walks the client registry, not just
  counted clients. [RpcServer](../src/taddaemon/RpcServer.cpp) now sends notice
  ID zero with `00 02 00 00` to all peers before the optional empty reply.
  False requests skip the broadcast. The stop flag is published after the send
  to avoid closing the socket mid-reply. During drain only one counted client
  triggers shutdown; zero follows the ordinary ten-second idle path.
  [Socket checks](../src/taddaemon/tests/diff_rpc.cpp) cover mixed flags,
  malformed requests, a stalled one-way sender and both kinds of disconnect.
  [Store checks](../src/taddaemon/tests/diff_store.cpp) include a flag-zero caller.
- **57, offline upload diagnostics.** `481210` prepends IDs and `481110`
  copies segments in order. The worker visits them forward. `59CC3F → 403370`
  appends errors at the tail and `59CA04` advances through them in that order.
  [UploadCommand](../src/taddaemon/DownloadQueue.cpp) now fills the array
  backwards. [Two different failures](../src/taddaemon/tests/diff_downloads.cpp)
  check message order and the KUID attached to each error.

#### Recipients, ordering and outstanding differences

- **Host replies and notice 3.** `45C660 → 45AA40 → 45A990` passes opaque
  bytes to one waiting host slot. A late or unrelated reply is acknowledged,
  not cached for the next operation. `47698B` reads a log for 37/38; an empty
  one still notifies (`59CF23/59CF67 → 402970`, listener at `4445C0`).
  `464D68/4653A6` instead read the empty **RPC output** for 195/211.
  Their successful host calls send `(transaction,0,0)` to the requester,
  including transaction zero. The raw host count or success byte starts at
  offset zero. A host failure is not an empty successful result. The socket
  tests cover dropped hosts, a different host's unsolicited response, empty,
  malformed and populated results, and one-way delivery.
- **Request lifetime.** `4695CD–4695F2` writes the two-word handle, appends the
  same status as 232 and sends notice 4 only to the high-word owner. A transition
  to terminal failure (`4D5415/4D541C`) is observable without polling.
  [The offline queue](../src/taddaemon/DownloadQueue.cpp) snapshots the change
  under the store lock, then sends outside it. A cache hit has no later transition.
  Either 231 flag removes an owned handle; a foreign release does not.
  Cancellation before the tick and disconnect remove pending work; an already
  captured notice can race release. No timed network progress is simulated.
  [Queue tests](../src/taddaemon/tests/diff_rpc.cpp) distinguish unclaimed
  transactions cancelled on disconnect from running handlers. Package handles
  and archive edits are connection-owned locally; upload jobs and repair are not.
- **Logs.** Of 19 handlers constructing a remote log, 14 have direct helpers
  with 64 static append sites. For 6/7, `4BBADF/4BBD0F` and `4B777D/4B78FB`
  send the failure or success message before the reply. The replacement reports
  actual private-file publication and restore outcomes. The other 60 sites
  are in helpers for 30, 33, 34, 36, 39, 40, 48, 49, 61 and 63–65.
  Their per-branch messages are not emitted locally. Do not equate transaction
  success with a delivered log. The ledger records triggers separately from
  3's asynchronous repair log and the host cases above.
- **Prompts.** Stock conflict handling for 39/40 can send notice 2 at
  `471411/471414` and consume an owner reply via 150 (`4710F0`). Disconnect
  supplies 4 rather than approval. Local conflicts never wait for an interactive
  prompt; unsolicited answers are discarded. Keep this distinction and the
  missing package logs with FP3/FP4. Recheck live scheduling and host recovery
  under FP5. Do not replay write commands against non-disposable profiles.
- **State.** 53/54 now tokenize both sides of a vertical bar (`4B5CB8`).
  74 sets the unknown size on the resolved target. Compare the row-specific
  effects in the ledger before inferring persistence from a reply. The 270
  and 57 checks above and these edge cases use instruction-derived expectations,
  not new captures of a running stock service.

### FP3 — asset lifecycle

Comparison complete for the transitions below. FP1 and the [FP2 ledger](../tools/tad_rpc.tsv)
describe earlier baselines. These regressions pair original instructions with
isolated replacement-side operations, not live write captures or proof of full parity.

**Warm builtin edit, RPC 37.** `4BD40D–4BD41E` sets info bit 1 at `+19`
from a nonempty edit path (`+5C`). `4BDC82–4BDC88` extracts it; `476C4C`
passes that choice to `4BBF60`. The edit branch checks `+2C & 8` **before**
reusing a draft (`4BBFEC/4BC1A9`). Failure cannot fall through to the installed
copy. Without an edit, `4BC7F3–4BC81C` requires local or mounted content and
checks listing membership when `+2C & 20h`. `4B3F40` selects the path for
the resulting handle. `476CFF` skips installed-cache updates for a draft.

[The store test](../src/taddaemon/tests/diff_store.cpp) opens a private warm
TDX and SQL pair, checks RPC 21 before and after failing and passing the draft
through a loopback host, and compares notice 1, notice 3, the reply, record
flags, dirty state and TDX bytes on close. [Package tests](../src/taddaemon/tests/diff_tasks.cpp)
distinguish a blocked edit from a hidden installed asset. These expectations
come from instructions, not a live stock write capture.

#### Installed state and validation

- **Layers.** `448CB1`, `45885D`, `459B6F`: a local override keeps the
  builtin path and permissions. A private copy cannot replace `base`.
  `4BA134–4BA2DD` and `457790` distinguish discarding an edit from changing
  the installed source. [Layer checks](../src/taddaemon/tests/diff_info.cpp)
  compare 21/23 with files, SQL and reopen. [Package checks](../src/taddaemon/tests/diff_packages.cpp)
  cover the private original fallback and rollback on a mismatched KUID.
  Removing an overlay that needs an unimplemented JA metadata rebuild is
  rejected rather than exposing the wrong metadata.
- **Versions.** `44BDE0`, `44C2E1`, `44C332–44C40A` maintain known vs
  usable replacements. Gaps below a nonnegative author's revision count;
  enabled, supported, local and listed targets enter the usable map.
  `44EF50` removes incoming links and replays survivors; changing the enabled
  bit alone (`4B470A`) does not replay. [VersionChanges](../src/taddaemon/tests/diff_state.cpp),
  [VersionFilters](../src/taddaemon/tests/diff_filters.cpp) and
  [VersionLifecycle](../src/taddaemon/tests/diff_index_tasks.cpp) check
  resolution, aliases, equal names, flags, rollback and persistence.
  [Config tests](../src/taddaemon/tests/diff_config.cpp) cover explicit
  `obsolete-table` entries. Local limits: 1,048,576 expanded IDs per config,
  selective validity reset, direct TDX edges rather than rereading every
  survivor's config and no external `obsoletes-list.txt`.
- **Explicit vs background.** `476D38–476D5C` clears the validity bit on
  a contradictory installed check, not on a draft. `465D38 → 465C40 → 4656D0`
  schedules a separate check outside repair. The [worker](../src/taddaemon/RpcServer.cpp)
  examines the display order backwards (`44B723`), ignoring draft-only and
  unlisted rows. Missing dependencies suppress host operation 0 (`459521`).
  Otherwise check the installed source, even with an edit open. Drop both
  store locks during the call; discard the reply after a package generation
  change, changed validation flags or active repair. On host failure leave
  the row stale and try earlier candidates before retrying it. This fairness
  rule and the one-second timer are local scheduling choices.
- **Dependencies.** On a changed installed fault or warning, `459671`,
  `44F190 → 46EA60` and `459DAB–459DC2` walk reverse ranges and clear
  cached ancestors. [BackgroundValidation and DependentCaches](../src/taddaemon/tests/diff_store.cpp)
  check alias ranges, cycles, unavailable SQL, unrelated records, two-level
  propagation, failed host input, shutdown, repair overlap, RPC 21 and reopen.
  Reads do not synchronously start a host. Package graph replacement still
  invalidates dependency caches conservatively rather than relying on stale edges.

#### Package operations and repair

[PackageTransitions](../src/taddaemon/tests/diff_tasks.cpp) compares 21 and
package handles to private files, installed metadata, SQL and two reopens.
An installed conflict clears auto-commit (`48FD1B/4900B5`); keep the import
as an edit, without replacing the committed source. `4BE0EE/4B4013` clone
from the installed copy. `4BE694–4BE6D5` gate revision mode on author and
currency, while `4BEC07` tags ordinary clones. `4B8DDB/4B9D56` distinguish
failed publication, retained edits and a downgraded committing handle.
`4BA173/4BA1A9` can discard an edit before a second revert comparison fails.
`4B888F → 4520C0` removes outgoing SQL even for an uninstalled row. Local
policy refuses erasure of the last row before deleting files: `44CE88`
rejects an empty TDX. Interactive conflicts, full commit flags, remote logs,
mounted cloning and disposal errors still differ.

| Level | Original selection | Replacement and [repair checks](../src/taddaemon/tests/diff_repair.cpp) |
|---|---|---|
| 20 | `4A0A7F`, `457500`: flagged base rows | Check mounted KUID and missing edit separately. Do not clear a higher pending level. |
| 50 | `4A191C–4A1FC0`: include named builtin archives | Inspect the two directory levels and flagged originals, not arbitrary archive names from TDX. |
| 100 | `4A1FED–4A21F7`: all registered sources plus private folders | Include unflagged members, changed and removed private packages; retain pending status if a required mount fails. |
| 150 | `4A2323–4A232E`, `49FFE2–49FFFA`: force and clear dependency caches | Reread even at equal size and stamp; clear mask `66h` on success. |

Replacement of RPC 3 cancels remaining work; disconnect does not. RPC 4
reports approximate phase progress, RPC 5 the pending level. The local
archive pass is read-only: missing, wrong or unindexed members leave work
pending rather than deleting metadata or inventing a package. No full JA
reconstruction, synchronous host/SQL rebuild (`4A3AD9/4A3D71`), or online
listing reset (`4A3F1E`) is claimed. Keep interrupted publication and
concurrent scheduling checks separate in FP4 and FP5.

### FP4 — persistence

**Interrupted SQL rebuild.** `46DBCF` accepts a readable primary without
running recovery. `46D873/46DA94` try the temporary image and backup;
`46DA3D/46DB59` republish through `46B560`. The local SQL rebuild marker
is an additional safeguard, not part of the stock file format. Even with
a valid primary, [Open](../src/taddaemon/AssetStore.cpp) must publish the
rescanned TDX before clearing `cache/assets.sql.rebuild`. If rotation fails,
opening fails and the next start repeats the scan rather than accepting
the old index alongside the rebuilt dependency database.

[Store regression](../src/taddaemon/tests/diff_store.cpp): force a failed
scan, then deny rename of the readable primary during retry. Check the marker,
old primary and staged row, release the lock, retry and compare the published
row, BKU bytes and SQL edges through a clean reopen. This does not imply
an atomic transaction across TDX, SQL and package files.

**Coverage and limits.** The comparison covers the following persistence
boundaries. Original addresses identify static evidence; the failure injections
and process exits below exercise the replacement in private directories.

| Transition | 61388 evidence | Local behavior and check |
|---|---|---|
| Warm, cold and rescue | `46DBCF`, `46D873`, `46DA94`, `46AF9C` | Primary, temporary, BKU, prebuilt, then package scan. A clean warm open does not rotate. Rescue preserves a complete temporary image as BKU before writing a new primary. [Store tests](../src/taddaemon/tests/diff_store.cpp) compare the actual bytes and a second open. |
| Reject vs protect | `44CD51/44CD8F/44CDA6/44CE62` | [Reader tests](../src/taddaemon/tests/diff_writer.cpp) distinguish absence and structural errors (including the failed-read sentinel) from unreadable files and well-formed newer headers. Protect the latter even in a lower-priority slot before overwriting it. Header checks do not exclude an external swap after inspection. |
| SQL schema | `475260–47547E`, `475938–475951`, `590002/5902BA` | [Database tests](../src/taddaemon/tests/diff_dependencies.cpp) cover creation, unversioned, negative, v1, v2, incompatible and corrupt inputs. Preserve the stock v1 statement, including its mismatched table. Rescue incompatible SQL once, never replace an existing rescue. Execution errors roll back rather than authorize recreation. |
| SQL writes | `47486E/47487E`, `474A4C/474A5C`, `474ABC` | Preserve repeated writes and partial success for ordinary updates. A package batch uses one savepoint. Stop immediately if a trigger ends that transaction: another step would otherwise commit outside the savepoint. Check WAL reads before checkpoint, rollback and reopen. |
| Publish | `44B1ED`, `46B560`, `570185` | Reject failed seeks and short writes, including the final size patch. A failed capture cannot write an older generation. Publish only a complete image and increment the IPC counter only after replacement. Local primary rotation is later than `46AD00`. |
| Timers and shutdown | `46B65C`, `46B9E1–46BA57`, `467690`, `46C288` | [Scheduler tests](../src/taddaemon/tests/diff_scheduler.cpp) compare adjacent float times, contention, failure, same-bit edits during save, worker join and final inline retry. IPC is sampled every live tick rather than only when stock gates permit a write. |

**Interrupted package publication.** The store reserves `cache/assets.sql.rebuild`
before mutating packages and their SQL edges. Only publication covering the
latest package generation can retire it. A child in `diff_store` exits without
closing either database after installation. The parent starts from the old
readable TDX, checks the package on disk and SQL edges, then forces a failed
shutdown after removal and reopens again. Prebuilt SQL must be quiescent:
reject a WAL or rollback journal and stage the copy before exposing it as
`assets.sql`. Never use the prebuilt source as the writable database.

The marker requests reconciliation, not a transaction log. It cannot
recover arbitrary edits in memory, undo a partially moved directory, or
restore SQL from BKU. A process exit is not a power-loss test. Keep copies
of the entire closed profile; testing full-volume failure remains a separate
opt-in [disposable volume check](#u12-periodic-persistence).

### FP5 — concurrency

**Dispatch and ownership.** Addresses below refer to 61388, not to the
replacement. [Main](../src/taddaemon/Main.cpp) starts the listener before
cold validation. A compiler can read setting 102 before `Ready`, under the
settings mutex alone. Other production requests wait for readiness or stop.
Stock waits at `472828` before `47283F`; `467638` opens that gate.

| Boundary | Original | Standalone |
|---|---|---|
| Admission | `47272F/47286B` count nonzero flags. `47342B/473430` dispatch directly for zero. `47348A–473520` enqueue with `0x0C` for 0/140/141 and `0x1C` otherwise. | Zero runs on its reader. Counted sessions share one ordinary worker. The main pump skips class bit `0x10` (`57BEE9`). Registration and results run on readers so a blocked worker does not need to service its own host. Tests with two workers are stress cases, not the production schedule. |
| Claim and cancel | `473295/47329F` remove the job and unlock before `4732AA`. `4728AA/4728B4` remove the peer and unlock before `4728D0`; `47333A/473392` match and remove pending work by connection. | The registry mutex protects sessions, queue bytes and host slots. Disconnect drops unclaimed jobs before taking the store mutex for owner cleanup. A claimed job retains its session. Shutdown wakes queue, readiness and host waits and prevents further claims. Drain tests one counted client, not zero (`465D6B`). |
| Replies and notices | `47211D/4721BE` hold registry and connection writer through the send until `4722A1/4722AF`. Notices use the same writer (`471C80–471DA7`). | Copy recipient references under the registry lock, then serialize each frame under its session writer. No index or registry lock during the send. Broadcast still visits peers serially. A notice may precede the registration acknowledgement. |
| Snapshot | `44B29F–44B393` spans open, write and close, recursively entering at `44AC61`; 22 contends at `44E3DD`. | [Capture](../src/taddaemon/IndexWriter.cpp) copies batches under the index mutex and encodes them outside it. Settlement takes the edit gate; on contention drop the index before waiting and recheck invalidations. Keep the gate while encoding the maps, not during disk I/O. |
| Publication | `447047/447056` and `46ACC5/46ACCC` release before forwarding notices. `46B93C/46B941` start and wait; `46C288` writes directly. | [Scheduler](../src/taddaemon/SaveScheduler.cpp) serializes joins under its control mutex, not the index. Same-bit edits survive a save. Retry the actual dirty bits, without generating a new bit-1 notice as on the `46B632/46B7D7` failure paths. Active stock worker checks at `46B9A5–46B9D6` are not a client count; local open is synchronous and the main loop does not use connected clients as a busy signal. |

**Command-host lifetime.** Registration (`45A600–45A64E`) initializes the
per-connection counter at `628EC4` only for a new host. After a successful
handoff `45AC1A` calls `45A850`; `45A928–45A937` increments the count and
returns the host to the pool through 100 calls, then closes it on call 101.
This counts delivery, not validation success. [RpcServer](../src/taddaemon/RpcServer.cpp)
marks the slot unavailable under the registry lock and sends any RPC 141
acknowledgement before closing the socket. A busy peer can release a slot
even without a launcher; absence of a launcher only prevents starting a host.

[HostLifetime](../src/taddaemon/tests/diff_rpc.cpp) checks the boundary with
alternating results, a stray reply and repeated registration. Two callers
then overlap: a new host takes the second request while the first is outstanding.
Disconnecting the first caller retires its occupied socket, not the other
caller's slot. The test uses loopback sockets, not a live TrainzUtil process.

**Long operations and cancellation.** The host lock is released at `45AB63`
before notice 1 (`45AB7C`) and reacquired at `45ABB4`. Disconnect removes
the slot and signals at `45A761/45A778`. Validation permits two attempts
(`476794/47690E/4769F7`); archive install and export branch out on failure
(`464CE8/464CFF`, `465330/465341`). Never send those operations to a standby
after a lost reply: the first host may already have changed files. Return
the outstanding selection for 195 or a clear success byte for 211. The
archive request owns a snapshot, not an iterator across that wait.

- [Store tests](../src/taddaemon/tests/diff_store.cpp) hold the edit gate,
  let a different connection read, then disconnect the editor or stop the
  server. Exactly one later read of the editor is cancelled as unclaimed;
  the claimed rename exits without changing the row or waiting for the
  gate to open. Background validation drops both locks for the host, checks
  generation and row state before applying results, and needs no edit gate
  to abandon an unanswered check. The socket tests also lose each archive
  host with a standby registered and read the index during its wait.
- [Archive reentry](../src/taddaemon/tests/diff_archives.cpp) covers rollback
  on editor disconnect and reuse of a handle before an export returns.
  [Writer](../src/taddaemon/tests/diff_writer.cpp) and
  [scheduler](../src/taddaemon/tests/diff_scheduler.cpp) check gate handoff,
  continuous invalidation, a second publication on close and one coalesced notice.
- [Client](../src/trainz/RpcClient.cpp) destruction skips the final word if
  the receiver callback is writing. [Transport](../src/common/Transport.cpp)
  records local shutdown before interrupting I/O: a pending send can otherwise
  report success while closing. This does not undo bytes already delivered.
  [Transport tests](../src/common/tests/diff_transport.cpp) interrupt a read
  and a 16 MiB send together; `diff_rpc` covers a blocked callback, reverse
  reply order, two pending callers losing the peer and a stalled server reply.

Cancellation is cooperative. A synchronous reader cannot observe peer EOF
until its handler returns. A host wait can occupy the sole ordinary worker;
independent read bypass applies to edit-gate contention, not every long call.
Disconnect does not roll back an already executing filesystem or SQL operation.

**RPC measurements, not frames.** Run Win32 Release
`diff_index <tdx> <closed-sql> <capture>` alone. During counted replay the
[probe](../src/taddaemon/tests/diff_index.cpp) repeats the first recorded
22 against the 784,709-row read-only index with one queue worker. Time from
before `SendRequest` through `ReadReply` on loopback; verify type, ID and
all eight reply bytes against the capture. Discard 16 warmups per client
per series. Pair starts use a barrier outside the timed interval. Pool both
clients for nearest-rank percentiles. One run, no latency pass threshold.

| Counted clients | Samples | p50 (µs) | p95 (µs) | p99 (µs) | Max (µs) |
|---:|---:|---:|---:|---:|---:|
| 1 | 1,000 | 20.60 | 27.80 | 39.60 | 64.30 |
| 2 | 2,000 | 22.80 | 30.10 | 36.50 | 171.80 |

This isolates transport and dispatch, without a mutable store, saves or
rendering. Both original 52-response replays still match. Separately, the
[U12 Driver measurements](#u12-driver-measurements) were checked against
the saved RPC 23 traces and D3D9 `MsBetweenPresents`: 5,238 lookups and
6,701 frames for stock, 8,176 and 8,258 for post-audit U12. Those historical
runs include rating changes and saves. They are not FP5 timings or evidence
of an FPS change.

### FP6 — independent review

The comparison is complete, not a certificate of equivalence. The first
checkpoint separates original instructions from regressions on the
replacement. The final review used the same archived build and separate
private profiles; it did not rerun the game or live services.

| Boundary | 61388 evidence | Regression and side effects |
|---|---|---|
| Warm startup | `46DBCF/46DBD6`, `475465`, `46B933/46C273` | [WarmBuiltinEdit](../src/taddaemon/tests/diff_store.cpp) starts with valid installed and builtin dependency caches. A failed then successful draft check leaves the installed flags, RPC 21, primary bytes and SQL edge unchanged across reopen. No BKU is created by a clean close. |
| Interrupted import | `48FD1B/4900B5/49013C`, `4A2741/4A27C8` | A child exits before publishing an adopted edit. Reconcile its directory against the old builtin row with the same permission, config and identity checks as import. Preserve the installed name, locations and SQL edges across two opens. [Package tests](../src/taddaemon/tests/diff_packages.cpp) also deny a forbidden edit on scan. The recovery marker is a local safeguard. |
| Locked recovery marker | `46B7F3` calls `570185` after replacement | Hold the marker without delete sharing. A successful rename still advances IPC once. Flush reports cleanup failure, but retrying cleanup must not republish or overwrite the preceding BKU. |
| Draft versus installed archive | `476C4C/476CFF`, `45955D/4595A4`, `4766FD–476768` | A blocked draft returns zero, never the installed verdict. An installed `.ja` can pass without host dispatch even with an edit open. `476709` uses the same suffix as `4C6F90`; `476722` calls `Jet::File::Exists`. Keep local path and reparse restrictions. Existence is not an integrity check. |
| Parent checked first | `4597CF/455556` refresh the child synchronously | `ValidationOrder` checks the parent before a stale child fails again. Invalidate the cached dependency answer even when the error bit is unchanged. Preserve the parent's own verdict, settle the cache and verify the faulty-dependency byte of RPC 21 after reopen. Local refresh remains asynchronous. |
| Validation notices | `47698B`, `573E6D/573ED3`, `573C94`, `57388D`, `59CF67/4446AB` | [RPC tests](../src/taddaemon/tests/diff_rpc.cpp) check the owner and request ID, discard unsupported properties and normalize type 8 to a KUID string before status. A parsed empty log still produces notice 3. Direct archive success has no host log. RPC 37/38 remain partial: local failures do not reproduce all stock diagnostics. |

**Final reconciliation.** Run the [review checker](../tools/tad_review.py)
with the private FP0/FP1 export directory and the `stock.bin` passed to
`diff_index`. It checks the partition of 14,666 entries, the 5,691 candidate
addresses and decompilation statuses, and decodes the signed displacement
of each direct relative call and jump from the listing bytes. It compares
18,292 transfers and their reverse links with the frozen correspondence
map, not with a fresh decompilation. The 148 registrations must have exactly
one [contract](../tools/tad_rpc.tsv) each. All 610 supporting addresses
must be reachable in at most six steps without crossing another handler.
The 64 direct log append sites count instructions, not messages delivered.

Keep the FP1 map as the dated baseline. The checker assigns each of its 30
`divergent` entries to exactly one outcome. Counts below are specific
differences, not counts of fully matched functions.

| FP1 outcome | Entries | Independent evidence and retained limits |
|---|---:|---|
| Corrected | 7 | Two search-token entries (`4591CC/45908C`, `4B5CB8`), one reversed job list (`48129E/4812B8`), four drain/order entries (`4622C2/4622CC`, `465D6B`). Check `Alpha||Beta`, the two failed IDs in order, broadcast before reply and counts 2/1/0. RPC 53 reorders immediately here; the stock timing is unproved. |
| Asynchronous validation | 6 | The background pass now exists. `44B723–44B77C`, `46575D`, `455556` do not imply identical scheduling: a cached local read can precede validation. The two-row parent-first regression above closes the stale final result, not the timing difference. |
| Bounded repair | 7 | [Repair tests](../src/taddaemon/tests/diff_repair.cpp) exercise levels 20/50/100/150. Mounted probes and private discovery do not reconstruct a missing JA. After a lost override (`4A1029/4A1215`) retain level 100, installed metadata and edges through reopen; level 150 with the restored directory must succeed. Three local progress labels do not implement every stock phase or log. |
| Preserve metadata | 7 | `49DE3C–49DE97`, `46FFBA–470007`, `48C213–48C267`, `5754E0`. Keep author spelling, download version/name/time, archive gaps and validated ACS data. Check five physical slots with two members, v1/v2/v3 downloads, and [table tails](../src/taddaemon/tests/diff_tables.cpp) across 30 readable TDX versions. Author-case effects on every RPC are not established. |
| Strict checks | 2 | Reject incomplete ACS tails rather than treating fewer than six bytes as success (`5744C0`). Execution failure after successful prepare (`5902BA/5902F3`) is not permission to recreate the DB. Migration triggers exercise both statement failure and transaction rollback. |
| Localization | 1 | [RPC 73](../src/taddaemon/tests/diff_index_tasks.cpp) strips legacy boundary quotes beside ASCII (`4B53EB–4B5416`) but preserves a UTF-8 continuation byte. With no usable name, keep the old name rather than invent a translation of the resource used at `4B5567`. |

**Further boundary findings.**

- **FP2.** [Thumbnail selection](../src/taddaemon/tests/diff_info.cpp)
  preserves first-on-tie at 90 pixels and signed 32-bit wrap for `0x40000096`
  (`4BA8E1–4BA8F0`). Test missing versus faulty bits under mask 128, empty
  and doubly negated [filters](../src/taddaemon/tests/diff_filters.cpp),
  and an installed but incomplete target before a mapping in 74
  (`45F8C1–45F93A`). None of these tests needs a downloader.
- **FP3.** Refuse a staged member whose directory and config identify
  different assets (`4B9599–4B95A7`, `4B9646`). The unchanged-only
  [revert](../src/taddaemon/tests/diff_tasks.cpp) must keep a distinct
  compiled config and the handle when both config files exist
  (`4BA018/4BA0BC`, `481D12`). Private package safety is stricter than
  stock; no prompt or external installer is involved.
- **FP4.** A single package now uses the same savepoint as a batch.
  `RAISE(FAIL)` must leave the edited draft, installed files, forward edge
  and **first** reverse match unchanged after reopening SQL. Deleting and
  reinserting the prior edges changed row order. Ordinary updates retain
  their separate `474A4C/474A5C/474ABC` semantics. If rollback cannot be
  confirmed, keep the rebuild marker even after TDX publication. The store
  test injects the resulting disconnected SQL state, not a physical I/O failure.
- **FP5.** RPC 220 drains only idle hosts, even for the same mode
  (`45A236–45A24C`, `45A354–45A37F`, `45A93E–45A94D`). A busy host
  finishes and can serve again. Late connections in both session modes
  receive notice 0 with mask `0x200` before their first reply. Stock
  `4729A7–472A4C` precedes login; locally the listener has already completed
  login. The broadcast snapshot and late admission share a lock. A failed
  startup can shut down a pre-ready client without the profile mutex.

**Evidence limits.** FP1 identifies 3,084 roles, not matched bodies.
The 299 partial and 31 intentional entries keep their individual notes.
Of 2,247 unknowns, 867 need state/error analysis, 624 indirect transfer
resolution, 577 entry/ownership evidence and 179 a receiver type. None
is a direct RPC target. Keep the three failed C bodies on instruction
evidence and the unresolved switch at `41F948` explicitly partial.
There is no defensible count of fully equivalent functions. The 37 local,
76 partial, 30 offline and five rejected contracts describe different
scopes. Only 24 commands have stock byte pairs: 52 replies replayed in
each session mode, not 104 independent captures. The 296 malformed
requests and all filesystem, SQL, notification and scheduling checks above
exercise the replacement; they are not additional stock captures.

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
cmake --build build32-all --config Release --target diff_config diff_script diff_packages diff_writer diff_scheduler diff_store diff_repair
cmake --build build32-all --config Release --target diff_info diff_index_tasks diff_tasks diff_downloads diff_archives diff_services TADDaemonLab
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
port of that exact pair. Run `diff_rpc.exe "<index-path>" <verified-port>` before closing
the game. The stock path in this fixture is the lowercase installation path with Windows
separators followed by `/UserData/assets.tdx`. Do not normalize the entire string: the
mutex uses forward slashes but the opening exchange compares the original spelling.

### Component coverage

The README counts the [U13 offline Win32 replacement](../PORT_PLAN.md#u13-standalone-release-qualification)
as a whole module. The earlier U1 measurement covered 1,252 bytes in 14 distinct bodies:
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

The default is [SQLite 3.55.0](https://sqlite.org/releaselog/3_55_0.html).
For the [3.7.10 reference](https://sqlite.org/releaselog/3_7_10.html) configure
`-DTAD_REFERENCE_SQLITE=ON`. Both builds set `SQLITE_THREADSAFE=1` and
`SQLITE_TEMP_STORE=1`. For offline builds use `-DFETCHCONTENT_SOURCE_DIR_SQLITE3550000=`
or `-DFETCHCONTENT_SOURCE_DIR_SQLITE3071000=` with an absolute path to the matching
amalgamation directory. Overrides bypass the download hash check; verify the ZIP
against the SHA-256 pin in [CMake](../src/CMakeLists.txt) before extraction.
Use the legacy engine only on trusted, disposable fixtures.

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
header. Keep captures out of Git. The local listener replays each request with
session flags zero and one and compares the entire reply. The 61388 fixture
has 52 exchanges across 24 commands, including the full
display order, ties, combined filters, positive links, typed settings and archive misses.

### Private profile checks

**Use a disposable, closed copy, never a real profile.** `AssetStore` is a writable,
single-owner library. It rotates the primary index when publishing a save. A BKU
does not include packages or SQL. Keep an independent copy of the entire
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
An indexed builtin may also have an open `editing` directory with no local
override. The original checks the edit and installed paths separately
(`4A2741`, `4A27C8`). Scanning preserves the installed metadata and dependency
edges even for incomplete drafts. Reverting or losing the draft clears only
the edit path; it does not uninstall the builtin.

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
the parser and compiler interface; both Release and Lab use the retail compiler below.

**U8.** Pass the writable store to `RpcServer`, call `Tick` on the main loop, stop
readers and check `Close()` before destruction. Tests exercise updates to repair
state, ratings and typed settings and the coalesced note 0 mask. U8 held the
lookup lock for serialization. [U12](#u12-periodic-persistence) replaces this
behavior. `570180` increments IPC only on success.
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
writes and size backfill failure, shutdown failure and restart. U9 used a bounded
output stream; [U12](#u12-periodic-persistence) also exhausted a disposable volume.
No transaction spans SQL, package directories and TDX. Error-path tests are not
stock crash parity.

### Offline service checks

**Win32 builds (U13 packaging, FP6.1 server).** With the default SQLite configuration, run
`cmake --build build32-all --config Release --target TADDaemonZip TADDaemonLab`.
Both executables share the same server:

- `Release/TADDaemon.exe` checks its own name, `bin` and the adjacent `trainz.exe`
  file version (1.5.0.61388). It requires neither the lab path nor its environment.
  `Release/TADDaemon-61388-Win32-Release.zip` contains only that EXE and separate
  Russian and English instructions and comparisons with the unpatched daemon
  ([English](taddaemon/kit/Architecture.en.md),
  [Russian](taddaemon/kit/Architecture.ru.md)). Use `-Portable -DaemonHash $hash`
  for this build in the lab, on **both** clients of a shared run.
- `lab/Release/TADDaemon.exe` requires `TRAINZ_TAD_LAB` matching its own
  `.scratch/game61388/game` root. Use `-DaemonHash $hash` without `-Portable`.
  The launcher records the mode and rejects mismatched `-JoinRun` requests.

On a tester's machine, install the current Microsoft Visual C++ Redistributable
**x86**, even on x64 Windows. Close all Trainz processes, back up the original
EXE outside a **disposable offline copy**, replace only `bin/TADDaemon.exe`
there and launch the copy's Trainz or Content Manager from the game root.
Keep the matching game DLLs, TrainzUtil, prebuilt data and private UserData.
Use a short local path representable in the Windows ANSI code page. Both `bin`
and `UserData` must be writable. Each launch creates `bin/tad-<PID>-<creation FILETIME>.log`.
No repository, PowerShell or debugger is needed. The version check cannot tell
a copy from a live installation. Never use a real profile or copy test data back.

If Content Manager shows an empty list, collect the `open`, `scan` and `package`
lines from the same run. A connection or language request (102) can precede
catalogue readiness. Only `ready port=...` confirms startup. The trace reports
the selected index, SQL rebuild, elapsed milliseconds and failure stage. During
long scans the pending count grows during discovery and falls during refresh.
`kuid=-1:-1:127` means no asset was identified. Do not send profile files or
delete the database to diagnose an open failure.

`open stage=warm` means the primary TDX and existing SQL store opened without
a rebuild marker. As in `46DBCF`, this bypasses recovery. Use database repair
to discover package changes made outside the service. Missing SQL, an interrupted
rebuild or a recovered index still require scanning before the catalogue is ready.

The faulty filter reads stored flags, not a saved list of diagnostic messages.
For 37 (KUID) an editable draft takes precedence. A mounted archive can pass
without a host call. For a host-backed check (37 or 38), a parsed results log,
even an empty one, produces notice 3 before the status byte. A draft does not
change the installed verdict. See the [review cases](#fp6--independent-review).

Run the U10 task tests and `diff_repair` above without arguments in the same isolated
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
output** to the launcher. Never stage it in the installed game. The examples below
use the guarded build. Its log contains command metadata, not request payloads.
Keep the hash-checked build 61388 `bin/TrainzUtil.exe` in place. The service uses
it for `tadcommandhost` and `compile`, not as a substitute database server. For
shutdown checks use retail DX9 with the [local TNI allocator correction](../MODLOG.md#trainznativeinterface-keep-the-static-sentinel-on-the-vc80-heap).

```powershell
$hash = (Get-FileHash build32-all/lab/Release/TADDaemon.exe).Hash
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

## U12: periodic persistence

The timer is not disabled. Eligible work can save when an IPC requester has
waited **more than** five seconds, activity is older than 15 seconds (bit 0)
or 120 seconds (other eligible bits), or the last completed temporary write
is older than 120 seconds. Under load the first unsaved edit sets a separate
120-second deadline; later edits, busy work and reads cannot reset it. This bounds eligibility, not
disk completion or recovery time. The main loop must run and the previous writer
must finish. A failed operation retains its dirty bits for retry after five seconds.
Explicit flush waits, and shutdown makes a final synchronous attempt and reports
failure. The in-flight bits and edits arriving during the write are distinct even
when the same bit is set again.

The writer copies at most 256 records under the index lock, then encodes them
outside it. Under that same lock, edits mark affected blocks stale; structural
changes invalidate the whole record cache. Once all blocks are current together,
the writer captures the trailer and defers mutations until both replacement
maps are encoded. Under continuous invalidation the writer stops admitting edits
after twice the **initial** block count, then finishes the remaining blocks.
Readers keep using the live index. An edit waiting at this gate releases the
index lock; the RPC worker can serve independent lookup requests without
passing an earlier edit on the same connection. Disk I/O holds neither lock.
One writer owns the reusable encoded bytes. This is **not copy-on-write**.

The v50 body contains variable-length rows, absolute-position-dependent encoding,
and trailing tables. A new string can move every following byte. Batch dirty work
in memory, but publish a complete file: writing sparse patches to the live TDX
would expose a mixed generation. Flush and commit `cache/assets.tdx`, close it,
then replace `cache/assets.bku` with the old primary and rename the new file to
`assets.tdx` with write-through moves. Never remove the backup to make room.
Startup prefers primary, complete temporary, backup, then prebuilt. Missing or
structurally rejected images allow fallback; an access or allocation failure
stops recovery instead of publishing a smaller image over a potentially good
one. `cache/assets.sql.rebuild` requests another forced package scan until
the rebuilt index has been published. An edit held open by 208 is visible to the editor, but the
writer uses the last committed archive row until 209. There is no atomic
transaction across TDX, SQL and package contents.

For comparison run `diff_dependencies --write <new-file.sql>` in each build,
then `--reopen <other-build-file.sql>` in the other. The test reopens a copy.
Use `diff_store --full <drive-root>` only on a new disposable NTFS volume labelled
`TrainzTest`, capacity at most 96 MiB and at least 8 MiB free. It deliberately fills
that volume. Never use a system or game drive.

### U12 compatibility and recovery

- Both Win32 Release KernelStandard fixtures passed the 20 component targets,
  52 captured replies and byte-identical rewrites of both v50 images. Warm
  profile: 784,709 rows. Cold scan: 2,231 packages. The live service matched
  another 91 replies in **each** session mode and 16 file statuses. These are
  separate sets, not a count of distinct commands.
- `diff_store` exercises two queued clients: 47 waits for capture while
  22, 27 and 70 complete. The resolved KUID changes only after gate release.
  The tests also cover recovery with an unreadable primary, restoration of
  missing SQL edges on retry, and a real full 80 MiB NTFS test disk. A failed
  save retained the old image; retry and reopen succeeded. Archive edits,
  incomplete drafts, 65,534/65,535-byte package fields, deleted duplicate ACS
  sections and the 259-byte Jet path rejection have separate regression cases.
- Two private fault builds exited after 1,048,592 bytes of a write and after
  moving primary to backup but before publication. The launcher rejected
  both exits (85 and 86). The regular service read the old rating from primary
  in the first case and the new rating from the complete temporary file in
  the second. Dropping the last client without 270 saved on idle shutdown.
  Changing the same rating while the temporary file was growing produced
  two generations: 255 in backup, 5 in primary. These are process failures,
  not power-loss tests. Unpublished changes can be lost.
- SQLite 3.7.10 and 3.55.0 read each other's test files and a copy of the
  private dependency database, including ordered queries, WAL busy handling
  and a subsequent 8/8-frame checkpoint. The schema remains v2. Retail
  TADDaemon also reopened a profile written with 3.55.0, resolving a local
  and built-in asset and the captured dependency query.
- After the final Driver run, Trainz and retail Content Manager reopened the
  same profile without a reset. Both shared one daemon. In each exit order
  the remaining client stayed connected and a probe on that daemon still saw
  the expected 784,709 rows, rating, paths and dependencies. Both clients
  and the daemon exited zero. The stock daemon then reopened that same copy.
- For the x64 storage check configure `-S src -A x64` in a separate build
  directory and build `diff_scheduler`, `diff_dependencies` and `diff_writer`.
  Run the first two as above; use `diff_writer --write <new.tdx>` on each
  architecture and `diff_writer <other.tdx> <new-output.tdx>` on the other.
  Both directions and the 144,809,817- and 62,655,571-byte private inputs
  matched byte for byte. This does **not** qualify the x64 service, RPC,
  retail client or ordering of equal display names outside Win32.

### FP6 Driver measurements

Trainz 2012 build 61388, Elevated Railroad, Easy Mode. One 256-second
sample per executable, in the order shown. Use the [isolated launcher](agents/cutover.md#repeatable-game-checks).
The game, retail DX9 stack and corrected TNI matched across all three runs.
The portable ZIPs do **not** contain the TNI correction. A preliminary load
with a different mix of renderer DLLs crashed before sampling (MSVCR80,
RenderDirectX9 on the saved stack). It is excluded, not attributed to the daemon.

Restore the same closed primary, BKU and SQL from a parked copy before each
run. The input TDX had 784,709 rows. Stock reported 784,842 after startup;
both replacements reported 784,709. Accelerate briefly to 8–9 km/h, stop
at 12 m and leave the camera in place. These are not 256 seconds of continuous
movement. Sample RPC 23 on a separate flag-zero loopback connection, compare
every reply with the same captured bytes and wait 20 ms **after** each reply.
Toggle the rating via 50 at 1 s, then every 20 s through 241 s. All three
runs made 13 edits, published twice in the sample and closed with rating 5.
Exit without saving the session. Both processes exited 0 in each measured run.

| Executable (SHA-256 prefix) | D3D9 frames | Frame p95 / p99 / max (ms) | Lookups | RPC p95 / p99 / max (ms) |
|---|---:|---|---:|---|
| Stock `7b066f745b65` | 5,788 | 106.934 / 174.978 / 1547.862 | 5,426 | 16.202 / 16.624 / 1597.152 |
| Three fixes, WarmStart-Validation `f7681703a4e7` | 6,821 | 77.429 / 112.805 / 923.846 | 8,218 | 0.271 / 0.302 / 0.460 |
| FP6, extracted Release `74cf252aa311` | 8,064 | 57.157 / 89.073 / 196.604 | 8,182 | 0.283 / 11.487 / 13.280 |

The same samples below include all frames, including save windows. FPS is
the frame count divided by 256 s. RPC 23 counts cover only the paced probe,
not game traffic. RPC 50 measures the reply to each of the 13 rating edits,
not the time to persist the change.

| Executable | FPS | Frames >100 / >250 ms | RPC 23 p50 (ms) | RPC 23 >10 / >100 ms | RPC 50 p50 / max (ms) |
|---|---:|---|---:|---|---|
| Stock | 22.61 | 363 / 16 | 15.559 | 5,425 / 2 | 0.139 / 0.179 |
| Three fixes | 26.64 | 146 / 6 | 0.207 | 0 / 0 | 0.218 / 0.263 |
| FP6 | 31.50 | 66 / 0 | 0.210 | 135 / 0 | 0.225 / 0.309 |

| Executable | Temporary file appeared (s) | Worst frame per save (ms) | Worst RPC per save (ms) | Frames >100 ms outside saves |
|---|---|---|---|---:|
| Stock | 68.222 / 189.234 | 526.072 / 1547.862 | 1586.317 / 1597.152 | 358 |
| Three fixes | 121.096 / 242.315 | 235.230 / 84.959 | 0.282 / 0.293 | 144 |
| FP6 | 100.204 / 220.485 | 78.122 / 96.381 | 0.309 / 0.285 | 66 |

Use nearest-rank percentiles and the [U12 window rule](#u12-driver-measurements)
below. Align PresentMon `MsBetweenPresents` by game PID and creation time;
on this host CSV wall time was UTC+8, not the shell's UTC+4. The extra
left padding was 5 / 397.59 / 523.45 ms. These conservative windows include
frames that may precede the actual capture. The two measured FP6 snapshots
took 51.63 and 60.57 ms; writing took 220.50 and 239.98 ms.

The longest stock frame overlapped publication. The two replacement maxima
were outside those windows, at 7.644 and 210.540 s. FP6 had fewer long
frames but a worse lookup tail than the three-fix build: 135 requests over
10 ms versus none, all outside saves. The trace does not establish a cause.
Do not infer a guaranteed FPS improvement or a Content Manager startup time
from one run per version. The runs used the same starting database, not
identical live catalogues or a reset OS file cache.

### RPC 23 and idle validation

Isolated Win32 component test, not a Driver rerun. Open the same 784,709-row
TDX and SQL with no edits or saves. Send RPC 23 (`fe03000020d3060001`) over
flag-zero loopback, checking each 47-byte reply against the capture. After 64
warmups, sample for 32 s with a 20 ms pause after each reply, then for 4.3 s
without pauses. Time the round trip at the client and the index lock wait and
handler separately at the server. Nearest-rank results for the paced sample:

| Variant | Requests | RTT p95 / p99 / max (ms) | Max lock wait (ms) | Handler p99 (ms) | RTT >10 ms |
|---|---:|---|---:|---:|---:|
| A: FP6 | 1,016 | 0.1158 / 10.9325 / 11.2193 | 11.1264 | 0.0093 | 20 |
| B: skip the scan | 1,022 | 0.1059 / 0.1446 / 0.2599 | 0.0058 | 0.0096 | 0 |
| C: validation enabled | 1,023 | 0.1045 / 0.1314 / 0.2639 | 0.0540 | 0.0081 | 0 |
| C: force a scan every tick | 1,023 | 0.1130 / 0.1628 / 0.2657 | 0.0500 | 0.0109 | 0 |

All 20 slow requests in A and four more in the burst waited over 10 ms for
the index mutex during an empty scan. A scanned 35 times (median 10.839 ms).
C scanned once (10.871 ms) and skipped 35 unchanged ticks. Even with 35
forced scans (median 10.937 ms including lock handoffs), burst p99 was
0.0395 ms and the longest burst lock wait was 0.0484 ms. B and forced scans
are diagnostic controls only, not options in the executable.

The [worker](../src/taddaemon/RpcServer.cpp) remembers only a complete search
with no candidate. Row invalidation, package changes and display reordering
restart the search; a rating change does not. It drops the index lock every
2,048 rows and lets a waiting RPC acquire it before continuing. Simply yielding
between batches still gave a forced-scan p99 of 9.352 ms. The edit gate is
needed only for a candidate. [IdleValidation](../src/taddaemon/tests/diff_store.cpp)
checks retry after a missing archive and recovery after row and repair
invalidation. The timing runs had no stale candidates and do not measure host
validation cost, frame times or asset loading in game.

### U12 Driver measurements

Elevated Railroad, retail DX9, U11 TNI correction, disposable physical clone.
Accelerate briefly, stop, remain in Driver, then exit without saving the session.
Sample command 23 on an independent loopback client and change a rating with
50 about every 20 seconds. PresentMon measures intervals between D3D9 presents,
not the time spent in the daemon. One run per row; the stock sample covers
four 62-second slices, U11 covers 62 + 193 seconds, the others 256 seconds
each. Percentiles use only the sampled intervals, not startup or shutdown.

| Service | RPC p95 / p99 / max (ms) | Frame p95 / p99 / max (ms) | Worst RPC in each save (ms) | Worst frame in each save (ms) | Frames >100 ms outside saves |
|---|---|---|---|---|---:|
| Stock | 16.198 / 16.624 / 1603.520 | 78.220 / 117.898 / 912.476 | 1589.432 / 1603.520 | 912.476 / 856.644 | 130 |
| U11 | 0.293 / 0.330 / 354.516 | 57.344 / 86.294 / 371.929 | 351.676 / 354.516 | 371.929 / 123.595 | 37 |
| U11 timer suppressed | 0.282 / 0.341 / 169.432 | 100.589 / 144.257 / 987.170 | none | none | 304 |
| U12 batches, 3.7.10 | 0.283 / 0.319 / 16.467 | 57.647 / 86.837 / 562.585 | 1.073 / 0.304 | 51.784 / 61.894 | 51 |
| Same code, 3.55.0 | 0.281 / 0.321 / 16.233 | 56.793 / 84.986 / 225.986 | 0.297 / 0.347 | 55.110 / 58.432 | 31 |
| U12 before audit fixes, 3.55.0 | 0.284 / 0.314 / 15.555 | 101.097 / 141.351 / 970.258 | 0.288 / 0.266 | 92.730 / 151.100 | 320 |
| U12 after audit fixes, 3.55.0 | 0.294 / 0.326 / 0.566 | 56.848 / 87.316 / 643.524 | 0.309 / 0.312 | 102.945 / 85.823 | 65 |

Save windows span observed creation through disappearance of the temporary
file, padded by 18 ms on both sides and by the longest logged capture on the
left (5 ms if unavailable). Count any request or frame overlapping a window.
The source-only diagnostic skipped the scheduled launch, not shutdown. Its
last change was visible to clients but absent on disk until exit. No such
switch ships. The matched SQLite pair predates the audit corrections: the
large reduction in request stalls was already present **before** the upgrade.

The pre-fix run reached 9 km/h, stopped at 12 m and sampled 8,207 lookups and
6,042 frames. Two in-session publications started near 121 and 241 seconds.
Each wrote 144,809,847 bytes. Capture took 51.14 / 51.11 ms, writing took
249.22 / 238.59 ms and backup moves took 8.409 / 7.211 ms. The separate first
capture cost 399.55 ms. Five probes completed in the 151.1 ms frame, each
under 0.22 ms. PresentMon reports 0.665 ms inside the ending Present call.
The worst frame was at 24.7 seconds, well outside publication. The matched
SQLite-only comparison is **61.894 vs 58.432 ms** in save windows, not 61.894
vs 151.100. Neither a cause for that later frame nor an improvement in
overall frame times can be inferred from these single runs.

The post-fix repeat reached 8 km/h and stopped at 12 m. It sampled 8,176
lookups, 13 rating changes and 8,258 frames in 256 seconds. The temporary
files appeared at 120.946 and 241.114 seconds. Capture took 51.35 / 49.74 ms,
writing 351.65 / 347.85 ms and backup moves 9.271 / 8.528 ms. Both images
were 144,809,847 bytes and reopened with 784,709 rows and rating 5.
The first capture outside the sample took 897.26 ms, widening both windows
under the same rule as above. The 102.945 ms frame ended 39 ms before the
first temporary file appeared, overlapping the estimated capture. The 85.823 ms
frame ended 851 ms before the second file appeared. The worst frame in the
whole sample ended at 86.382 seconds, outside both saves. Lookups remained
responsive even though both writes took longer than in the pre-fix run.

### Independent audit: fixes and verification

The three reviews covered storage, clients and local packages, including
pre-U12 behavior. Numbers match the findings recorded at `af9e59b561`.

1. **Stalled replies.** Limit server sends to five seconds per frame without
   timing out idle reads. `diff_rpc` leaves a 16 MiB reply unread and checks
   delivery to the other client. This bounds a stall, not all RPC latency.
2. **Partial import.** Hold CDP rows until every member succeeds. A SQL
   savepoint keeps dependency order intact on failure. Undo installed
   directories and report rollback failures. `diff_tasks` and `diff_dependencies`
   cover conflicts and failed writes, not power loss across SQL, files and TDX.
3. **Final verification.** Reject a failed second validation before closing
   an edit. `diff_packages` checks the previous files and edges. A scan can
   still represent an installed faulty package for repair.
4. **Keywords.** Revalidating unchanged content preserves user overrides,
   including empty text. Check 54 → 37 → 21 and reopen in `diff_tasks`.
5. **Dependency cache.** Changing mappings (47/74) or marking a dependency
   faulty (62) clears stale parent results and invalidates saved blocks.
   `diff_index_tasks` checks the filter and path; `diff_tasks` reopens a snapshot.
6. **Failed dependency queries.** Do not treat an unavailable SQL result as
   an empty list. `diff_state`, `diff_filters` and `diff_info` exercise errors.
7. **Text export.** `diff_config` rejects binary keys starting with `#` or
   `//` instead of silently turning them into comments.
8. **Service metadata.** Changes by 250, 251 or 256 schedule a save without
   extra notification bits. `diff_services` reopens after each command alone.
9. **Display order.** Changing or clearing an override with 53 refreshes the
   sort when the effective name changes. `diff_store` queries 2 after each edit.
10. **Generator.** Read the author from the stored base KUID after settings
    or section updates and on startup. `diff_store` compares 106 and 59.
11. **Local URLs.** Return the directory actually checked for 230/232.
    `diff_downloads` includes an edit without an installed copy. Supporting
    that directory is an offline extension: stock `4BDD50` requires an
    installed location at `+60` or `+68`.
12. **Texture pairs.** Stage editable sources without conflicting derived
    textures. Reuse compiled bytes only when the descriptor and images are
    unchanged. `diff_tasks` also checks unchanged-only revert.
13. **Large imports and repair.** Maintain KUID lookup and live ordering
    between repair ticks instead of rebuilding the entire index per member
    or batch. `diff_tasks` checks successful import, cancellation and restart.
14. **Cold start.** Language-only clients skip package cleanup. `diff_store`
    disconnects three such clients while the profile lock remains held.
15. **Idle shutdown.** Only nonzero session flags count (`47272F`, `47286B`).
    With a flag-zero helper still connected the daemon closed after 10.00 s
    without a counted client. Close the counted socket: a four-byte prefix
    alone does not finish a request header.
16. **Command host.** 220 changes the next host's window mode, not the
    validation algorithm. `45A310` stores the flag, `459F22` selects launch
    flags 3/1 and `47B3B5` selects hidden/minimized without activation. For
    220 → 38 with 0, 1, 0, both stock and replacement spawned three different
    TrainzUtil processes with absent/present/absent main window handles.
    All six validations returned success.

The combined build passed the 20 Win32 component targets with both kernels,
52 captured replies, 91 live replies in each session mode, 16 URL statuses,
the GS success and type-error controls, and both Trainz/Content Manager
exit orders. These U12 results predate the [portable build](#offline-service-checks).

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
| U12 | [Periodic persistence](#u12-periodic-persistence) | Win32 lab qualification, independent SQLite control, x64 storage checks and [audit fixes](#independent-audit-fixes-and-verification). |
| U13 | [Standalone release qualification](../PORT_PLAN.md#u13-standalone-release-qualification) | Separate Release and Lab, relocation, repeated startup, upgrade, shared clients, Driver and packaged Win32 checks. |
