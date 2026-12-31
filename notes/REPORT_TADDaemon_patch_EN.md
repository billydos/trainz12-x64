# Trainz Simulator 12: The Cause of Periodic Freezes and the TADDaemon.exe Patch

> **Project note — historical experiment, not the reference build.** This is the
> English investigation report, with the in-place patching instructions omitted.
> The [reconstruction plan](../PORT_PLAN.md#taddaemon-and-the-game-client) starts
> with the unmodified executable. Never patch an installation or use a real profile.
>
> The timings below belong to the original investigation. The proposed RPC wait,
> attribution of `.tdx` writes to SQLite and crash guarantees are hypotheses to test.
> In our isolated copy, `UserData/assets.sql` has a SQLite header; `UserData/assets.tdx`
> and `UserData/cache/assets.bku` share a different header. Do not assume that a SQL
> transaction protects those files. See the [build inventory](../MODLOG.md#taddaemon-build-61388-inventory).

**Target version:** Trainz Simulator 12, build **61388** (the last official one)
**Patched file:** `bin\TADDaemon.exe` (2,269,184 bytes)
**SHA-256 of the original:** `7b066f745b6519f925a3d2e843650feb92a745be7100ea48c8d9caef2449cd2d`
**SHA-256 of the patched file:** `238557d709ab51cf8a0e44caade8159c9c64d5a7d66d68a9a005a0180fd6773a`

---

## 1. Symptom

While driving (Driver mode) the game regularly freezes for 0.3–1.6 seconds. The interval is
roughly every 45–90 seconds, irregular. It does not depend on graphics settings, hardware or
disk (confirmed on an NVMe SSD + a modern CPU). It does not get worse over a session. During
the freeze the game window is NOT flagged by Windows as "not responding" (the freeze is shorter
than 5 s, or the message pump lives on a separate thread).

## 2. Diagnostic methodology (how it was proven)

| Tool | What it showed |
|---|---|
| PresentMon (ETW, frames) | every freeze is a single inter-frame gap of 260–1600 ms; the Present API call itself takes 0.3 ms — the GPU/driver is not blocking |
| Windows Performance Toolkit (xperf, CPU profile + symbols) | during the gap the total CPU of trainz.exe **drops** (threads sitting in `ntoskrnl!KeWaitForSingleObject`) while **TADDaemon.exe burns CPU for exactly the duration of the freeze** |
| File-event dump (ETW FileIo) | in a 1.5 s freeze window — **87,885 I/O operations** against `UserData\cache\assets.tdx` (small synchronous writes) plus a rewrite of `cache\assets.bku` (143 MB) |
| Frida (syscall interception inside the daemon) | write stacks during the freeze: `NtWriteFile ← MSVCR80!fwrite ← sqlite VFS ← AssetIndex::WriteDatabase`; fsync (`NtFlushBuffersFile`) is NOT a factor (neutralizing it changed nothing) |
| Ghidra (static analysis) | function identification: `AssetIndex::WriteDatabase` @ VA `0x44AC20`, wrapper `0x44B260`, flush+backup routine `0x46B560`, the registered thunk `0x46B810` |

## 3. The cause

`TADDaemon.exe` is the background content-database daemon (started together with the game).
It statically embeds SQLite 3.7.10 (database `UserData\assets.sql`, WAL mode,
`cache_size=-524288`, `locking_mode=EXCLUSIVE`) plus Jet engine code
(`KernelStandard_7c.dll`) with the cache file `cache\assets.tdx`.

The freeze mechanism:

```mermaid
sequenceDiagram
    participant G as trainz.exe (frame thread)
    participant S as TADDaemon: scheduler
    participant W as AssetIndex::WriteDatabase
    participant DB as assets.tdx / assets.bku (file DB)

    Note over G,DB: Gameplay: changes accumulate in the DB (faulty flags, asset statuses)
    G->>S: changes registered (global 0x629090 = "pending writes")
    S->>W: registers task-thunk 0x46B810 → launches the flush
    W->>DB: ~87,000 small synchronous IOs over 0.3–1.6 s (B-tree/SQLite WAL) + .bku rewrite (143 MB)
    W->>W: CPU 0.3–1.6 s (B-tree/memcpy inside the daemon)
    Note over G: all game threads wait (KeWaitForSingleObject) — the frame stalls
    W-->>G: transaction finished, daemon replies
    G->>G: the frame continues
```

In other words: **the game blocks its frame on a periodic commit of the content database.**
The GPU idles during the freeze and the disk is not the bottleneck (the I/O is small but
synchronous and frequent). It is an architectural trait of the "32-bit Jet + file database +
synchronous RPC from the frame thread" combination — not a configuration or hardware issue.

Additional observations:
- freeze duration = the total cost of the daemon's transaction (CPU+I/O): from ~0.3 s
  (a small batch of changes) to ~1.6 s (a full flush + rotation of the 143 MB `.bku` backup);
- fsync does not matter: neutralizing `NtFlushBuffersFile` did not shorten the freezes;
- the LAA patch of trainz.exe is unrelated to this problem (memory is not the issue).

## 4. The patch

### The idea
Only the periodic flush invocation is neutralized — 8 bytes of the thunk at
`VA 0x46B810` (**file offset 0x6B810**). The thunk is the single point through which the
scheduler launches the background flush during play.

```
Original (8 bytes):  E8 4B FD FF FF 33 C0 C2    ; call 0x46B560; xor eax,eax; ret…
Patch:               31 C0 C2 04 00 CC CC CC    ; xor eax,eax; ret 4; padding
```

### What is NOT touched (important)
- `AssetIndex::WriteDatabase` itself is left unchanged;
- the other **three** direct calls of the flush routine (`0x46C288`, `0x46DA3D`, `0x46DB59`) —
  the shutdown/save paths — keep working: **on a normal game exit the database is saved in full**;
- SQLite WAL integrity is untouched (we removed only the periodic invocation, not any
  durability mechanism).

### Consequences / trade-off
- During play, database changes accumulate in the daemon's memory and are written in one
  batch on exit. Effectively, the game simply stops flushing the database every 45–90 seconds.
- On a **hard crash** of the daemon/game (not a normal exit) the session's buffer of unwritten
  DB changes is lost (faulty flags, stats) — the database itself stays consistent; at worst,
  Content Manager re-checks a few assets on the next launch.

### Reproducing the comparison

Use the hashes above to distinguish the two builds. Keep them separate. Wait for
both processes to exit normally before switching builds in the [isolated game
copy](agents/cutover.md#in-game-checks-build-61388). Start each trial with the
same disposable data. Stopping the daemon can discard pending metadata.

### Verification (how we tested it)
PresentMon over 9 minutes of driving: gaps >600 ms — **0** (before the patch: 1078 and 1575 ms
regularly, every ~45–60 s). Micro-stutters of 120–460 ms remain (see §6).

## 5. Finding the offset on other builds

The offset `0x6B810` is valid for the file with SHA-256 `7b066f74…49cd2d` (build 61388).
For another file, locate the thunk signature manually:

1. Find the string `AssetIndex::WriteDatabase` in `.rdata`; the code reference to it marks the
   function containing the reference (`__thiscall` convention, `ret 4`).
2. Find the thin wrapper that calls WriteDatabase (in 61388 — `0x44B260`).
3. Find the "flush + backup rotation" function that calls the wrapper (in 61388 — `0x46B560`;
   it contains `Jet::File::Rename/Unlink/Exists`).
4. The thunk you need is a tiny function of the form
   `E8 xx xx xx xx 33 C0 C2 04 00` (`call <flush>; xor eax,eax; ret 4`) with exactly **one**
   constant reference from the task-registration code. In 61388 that is file offset `0x6B810`,
   bytes `E8 4B FD FF FF 33 C0 C2`. The stub is always: `31 C0 C2 04 00` (+ `CC` padding).

Tools: Ghidra (statics), Frida (intercepting `NtWriteFile` in the daemon with stack capture —
it instantly shows WriteDatabase as the source of the writes).

## 6. What this patch does NOT fix

- **Micro-freezes of 120–460 ms** — a separate class: content streaming/decoding (`.ja`
  archives, textures) on trainz.exe's own frame thread. The daemon is not involved
  (verified: with zero daemon activity the micro-gaps persist).
- Long route loading and the first-frame hitch after a long pause are engine norms.

## 7. FAQ

### 7.1. Won't the daemon's memory overflow from the accumulated changes?

No — the growth is bounded by kilobytes-to-megabytes per session, not by "a flush worth" of
data. Two different volumes must be distinguished:

- **The cost of the flush** (what took 0.3–1.6 s every 45–90 s) is the serialization of the
  **entire** state: a full B-tree pass over `assets.tdx` (~87,000 IOs) and a full rewrite of
  the `assets.bku` backup (143 MB). That price is paid for *rewriting the whole database*,
  not for the volume of new data.
- **The changes themselves** are records like "asset X's status changed". A change costs bytes:
  a flag in an existing B-tree record plus an entry in the change list. Even in an extreme
  scenario (re-validation of tens of thousands of assets per session) this is single-digit
  megabytes.

So the patch defers the **delta** (bytes), not the **serialization batch** (143 MB). On exit,
the exit-flush serializes the whole state once — exactly as before.

Supporting facts and honest caveats:
- the daemon is a 32-bit process with a working set of ~300–340 MB (measured across hour-long
  sessions; no upward drift observed);
- the SQLite cache already lives in memory, capped by the daemon's own PRAGMA
  (`cache_size=-524288`, i.e. 512 MB) — the patch does not change that; the database was
  already memory-resident before the patch, and changes update existing records;
- the accumulated buffer's lifetime is **one game session**: the daemon starts and dies with
  the game, and on a normal exit everything is written to disk.

Frank disclaimer: no multi-hour soak test was performed. If you want to be careful, watch
TADDaemon's working set in Task Manager; for a 32-bit process the alarming level is a steady
approach to ~1.5–2 GB (we are orders of magnitude away from it).

### 7.2. Won't the game see stale asset states?

No. The game reads statuses through the daemon from **RAM**, and after the patch RAM remains
the freshest version of the state (status updates still happen — they are just not serialized
to disk every cycle). Only the **file on disk** lags, until the exit-flush. Content Manager,
opened after a clean game exit, sees exactly the same state as before the patch.

### 7.3. What exactly is lost on a hard crash?

Only the current session's meta-changes (faulty flags, validation statuses, config-cache
population). The content itself, routes and sessions are not affected at all (they are written
by their own mechanisms). The database remains transactionally consistent: the write happens
as one batch through WAL on exit; a "half-written" database cannot occur. The practical effect
for CM is an extra re-check of a few assets on the next launch.

Note: **killing the game** (Task Manager) is not the same as a daemon crash — on losing its
client the daemon exits gracefully with its own exit-flush (observed in the log: "Flushing
Trainz Asset Database…"). Loss is only possible if TADDaemon itself is killed/crashes, or on a
power loss.

### 7.4. Why does the game touch the database while driving at all?

TADDaemon is not an "installer" — it is a runtime database service: as content streams into
view it validates assets on demand (`ValidateAssetTask`, faulty-flag bookkeeping), populates
the parsed-config cache `.tdx` and writes status counters (`"…assets changed states"`). The
design goal is a single source of truth shared by the game and CM, and a fast next start. What
is broken is not the accumulation of changes but two assumptions: the game **synchronously
waits** for the flush on the frame thread, and the flush is a **full** transaction (the whole
database + the whole backup) rather than an incremental write.

### 7.5. Do DLS downloads / content installs matter?

No direct impact on the patch: installs and downloads go through other daemon branches
(seen at runtime — `copytempsrc…`, commit queues) which the patch does not touch. Freshly
installed content merely increases the volume of meta-changes in the first sessions (the cache
is empty), which lengthened the freezes before the patch and just means a slightly larger
in-memory buffer until the exit-flush after it.

## 8. Credits / tools

Diagnostics: Windows Performance Toolkit (xperf/-symbols), PresentMon 2.6, Sysinternals
(ProcMon/procdump), Frida, Ghidra 12.2, WinDbg.
The full investigation trail (ETL, CSV, stacks, addresses) is retained by the author.
