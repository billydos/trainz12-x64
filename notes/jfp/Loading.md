# JFP3 — core behavior, queues and resource consumers (Win32 61388)

**Survey, not an engine fix or a release gate.** Addresses below are retail module RVAs
in hex. See the [JFP ledger](../../tools/jfp/observations.tsv), [allocator and strings](Memory.md),
[tasks and plugin lifetime](Scheduler.md), [errors](Errors.md) and [texture handoff](Texture.md).
The [earlier slot analysis](Core.md) gives instruction addresses and ownership of the locks.

## Repeat

Use the JFP0 Win32 Release DLLs, maps, `crt.rsp` and archived originals, in an x86 MSVC
developer `cmd` at repository root. No game, debugger or original-name redirect. Run:

```bat
python -B tools/jfp_core.py
```

Optional positional probe names: `memory scheduler queue slots bitmap texture errors`.
The runner checks DLL hashes, builds only the requested probes, and creates a fresh ordinary-name
bin and temporary directory per side. It discards these after exit. See
`.scratch/jfp3/run-*/<probe>/{retail,local}.{out,err}` and `trace.diff`. Exit **1** means
at least one unequal completed trace; a missing completion marker, invalid setup, timeout or
unsuccessful child raises an error instead. Inspect the log, not just the exit code.
Current differences: one row in `slots` (D009), three in `errors` (D003/4/8).
The other five pairs matched. The `slots` experiment deliberately ends its own isolated
child with the nine calls still blocked. It is not a shutdown test. The `errors` diagnostic
requires no debugger; do not attach one or substitute a real crash path.

[Startup](Startup.md) remains the separate D013 process-detach control. Re-run `all`
to compare node multisets, not high-water marks. [ABI](ABI.md) covers the separate mixed
ownership and virtual-slot cases. Do not mix the ordinary-name processes with the older
paired-DLL tests. Use `jfp_map.py`, `jfp_review.py` and `jfp_decomp.py` after ledger edits;
no repeat of Ghidra auto-analysis is required.

## Live worker, cancellation, failure and eviction

`jfp_queue.cpp` registers one file-backed test `ResourceType<Payload>` through the EXE's
`JetGetPlugins` export. Only the data format and observers are probe code. The plugin
registry, database, path substitution, File, Resource::Lock, heap, worker, completion
list, observer dispatch, bin and timers are the respective real DLLs. The queue is not
simulated by calling `Load` manually. No private DLL function is invoked by RVA.

1. Start ResourceSystem with caching enabled. Pause twice; enqueue 26 resources twice
   each through Cache. Resolve a semicolon fallback to `42.jfp` and lock it while queued:
   one synchronous success and one observer. Destroy a second database containing queued
   `55.jfp` after its external release. Its item is destroyed, not read. One resume does
   not release the worker. Remaining queue count 26.
2. Release the outer pause. A single thread other than the main thread performs all 26
   reads, in descending priority (empty file, value 98, then 24 through 1). Wait for the
   last load event **and** reacquire the work mutex before checking published state.
   No successful background observer has fired yet. KR `7e70 → 7c90`, `7d84/7d9a` call
   TemplateLoad and queue completion; `8090/8140/8250/8310` insert, remove, age/select
   and claim. KS `20d50` returns bytes divided by the last argument: `(4,1)` gives four
   for a full payload. Empty read fails in Load; value 98 fails later in LoadComplete.
3. Lock one preloaded item before Update. The remaining 24 completions drain in batches
   **6,5,5,5,3**, matching KR `72a0`'s quarter/minimum-five rule. Both rejected resources
   return 7 on a later lock and never notify. A late successful observer fires immediately.
   Twenty-five published items account for 100 bytes, including the fallback.
4. Release all except the fallback. Under a zero-byte budget the first positive update
   bins five. Look up one inactive item: same address, immediately available, four remain.
   Advance simulation time by 20 seconds; four destructors run, five other objects enter
   the bin. Dump unused resources: all 28 creations balanced, counters zero. KR bin
   `3090/31f0/32a0` and `Resource.cpp:705,735,767`. This exercises the derived cache,
   not the questionable ResourceBin base stubs in D014.
5. Three more databases overlap enqueue, reads and Update without fixing an interleaving.
   Each has 24 background loads, 24 completions and 24 observer calls; all payloads and
   final counts are checked. Do not infer exhaustive race coverage, preemption of an
   in-flight file read, or ordering among equal priorities. The cancellation above is
   specifically a still-queued item removed by database teardown.

## D005 and D009 — controlled schedules

`jfp_slots.cpp` uses public Lock calls on probe resources whose Load callbacks wait at
barriers. `ResourceSystem` layout is **Win32 only** (`+28` first slot, `+c8` table,
`+d4` semaphore). Windows Wait Chain Traversal queries only the child threads. A timeout
is a failed experiment, not evidence of blocking.

- **D009:** First hold an extra recursion of slot zero during its first failing Load.
  A second claim of the same resource blocks on that slot, with the original thread
  observed as owner. Let the first claim fail and clear used. While retaining the extra
  recursion, take all eight available permits, then release the recursion. The second
  thread now holds the slot and is blocked. At that point the first slot's used byte
  is **1 retail / 0 local** (`75bf → 75c3` versus local `7817 → 7820`). Return the
  permits. Both calls finish with codes 1 then 7 and used cleared. Artificial starvation
  exposes the ordering; no claim that another game thread exploits that window.
- **D005:** Next start eight distinct loads, one at a time through the callback barrier.
  All eight used bytes are set, there is no permit, and the table is initially lockable.
  A ninth caller blocks with the table now held. Release the eight callbacks. Each of
  their threads is observed waiting on a critical section owned by the ninth thread.
  No ninth callback, no available permit and no table acquisition. This is the predicted
  cycle in **both** builds, not a local-only regression. The independent background queue
  does not establish that the game reaches nine simultaneous foreground locks.

## File and asset evidence

The JFP0 early-VC80 controls are separate: `diff_ks_filesub` opened both real `.ja`
archives and read 65,536 payloads (1,228,330 checks); `diff_ks_file` 439,478 checks;
`diff_ks_configparser` 18,000 documents; no reported mismatch. `diff_ks_ioslave`
completed 1,000 cycles. `task_probe` matched 92 output lines. `plugin_probe` still differs
on exactly two of 2,732 rows, the known LZSS self-streams at levels 1 and 5 (D002).
Use **fresh** `python -B tools/jfp_run.py diff_krs` for the corrected KRS test: 888/1,000
loaded and 219,530 checks. A stale early-VC80 KRS executable did not exercise those loads;
it is not a second positive control.

`jfp_bitmap.cpp` instead creates real resources by extension. With a streaming limit of two,
KRS `2010` and KS `b740` reduce a 4×4 ARGB TGA to a 2×2 bitmap. All four filtered pixels,
pitch and size match. `crop.bmframe.txt` (`1a90/19d0`) references that same bitmap with
area `(1,0,1,2)`; nested lock and unlock propagate. `tint.colour.txt` (`2320/2690`)
paints only the right column `ff112233`. Both text files use the versioned Jet grammar.
**D017:** a 3×4 input at the same limit reaches the unsupported power-of-two path. Both
sides return successful Lock with a null bitmap. This is not a generic 32-bit format failure
or proof that all callers handle null. See [Texture](Texture.md) for a separate, real
binary TEX mip handoff. No GPU, frame, user asset or game integration was tested.
