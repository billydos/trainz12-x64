# JFP3 — KernelStandard allocation and interning

[Probe](../../tools/jfp_memory.cpp), Win32 Release 61388. Three fresh retail/local pairs
returned 0 with identical nine-line stdout including `complete`, empty stderr. These are
focused controls, not a game or shutdown test. SHA-256 prefixes: EXE `cf4631d84da575e5`,
stdout `77aeb548fc4e059e`, retail KS `cc6c944c233824e2`, local KS `d2cfab64156ce681`.

No arguments. Compile `/MD /std:c++17 /EHsc /O2 /W4 /I src\jet\include`; link
`.scratch\implib\KernelStandard_7c.lib` with `/manifest:embed @.scratch\jfp0\crt.rsp`
([VC80 control](../JFP.md#vc80-control)). Run the same EXE in separate disposable bins
with **one** ordinary-name `KernelStandard_7c.dll`, archived `ijl10.dll` and
`Microsoft.VC80.CRT`. No registry, plugins, renamed peers or import patches. Each gate
wait is bounded at 10 seconds; the focused process limit was 16 seconds. An unmet
predicate prints its location to stderr and exits 2, not a shorter successful trace.

## Ownership and the two size limits

RVA pairs are hexadecimal retail/local KS. Source locations below are in
`src/jet/core/KernelStandard_7c/` unless stated otherwise. The private JFP2.9 index
identifies the retail bodies; instruction offsets refer to PE bytes, not C line numbers.

- `Alloc::New` `1030/4a8c0`, `Delete` `1180/4a060`, `Memory.cpp:54–65,75–135`.
  The zero-size result was reusable for four bytes. Ten simultaneous 1,012-byte
  requests had class 127, the 1,013-byte neighbour class 128. All tags and alignments
  were checked, all payloads filled and checked before release. A locked `HeapWalk`
  on VC80's `_get_heap_handle` found the eleven **headers** as busy entries before
  deletion and only the first nine afterwards (bit mask `7ff` → `1ff`). This separates
  KS retention from a return to the CRT without reading freed memory or assuming CRT
  reuse order. Nine 1,005-byte requests then recovered those exact nine addresses in
  reverse order. Retail `1048–1057` bypasses the list for class 128; `11a5` and `1232`
  call the same `free` import for a large block and a full list. `11f9/4a0da` publishes
  the cached header; `1134/4a919` advances the head. This is not OS reclamation.
- `PoolBlockAlloc::Alloc` `388d0/49b20`, `Free` `389c0/4a5b0`, `Memory.cpp:593–620,647–730`.
  Three 20-byte items, alignment 16, stride 32. Returning slot 0 before carving the
  last slot gave the sequence 0,1,2,0; slot 1 retained its bytes. Retail `38948` gets
  the raw allocation, `38960` stores the displacement back to it. After the last free
  (`38a3d–38a45`) a 131-byte KS request returned that exact raw address, not an item.
- `PackedHeap::Alloc` `37120/49900`, MP `376d0/49a70`, `37760/4a480`,
  `Memory.cpp:429–461,483–492,564–590`. A live `0xffff0`-byte allocation retained both
  endpoints across a typed `std::bad_alloc` for `0xffff1`; freeing it restored empty.
  This is a size rejection, **not** induced OOM. Retail compares rounded size plus four
  at `37150`, throws at `3717f`; MP calls it at `37727`. Handler `4ec28` uses metadata
  `5936c` → `59364` → `4ec20` → `3fd20` (conditional unlock slot `+10`). Workers
  subsequently acquired the same heap, ruling out a lock left held by main here.

## Shared cache and handoff

- The process cache had 997 buckets. Two `x` runs of length 134 and 135 collided in
  initially empty bucket 976. Capacities were 136 and 152; the words at node minus four
  were packed size 160 and KS tag `2f42` respectively. Retail `397f0–3980f` selects
  the heap (`AnsiString.cpp:25–34`). A second lookup moved the shorter node to the
  front; inserting one `x` into this shared reference merged it with the longer node
  without changing its original peer. Deltas: three live references, two used nodes,
  two creations, two hits, three failed chain comparisons. Null/zero and zero repeats
  returned null; searching the populated string for `z` returned -1. Lookup `39a70/52720`,
  `GetUnique` `39b10/523a0`, `Insert` `39c10/52670`, `Ins` `3a300/524a0`;
  `PString.cpp:79–98,192–276,436–449`. Last release left the long node linked at zero
  refs; re-interning before collection recovered the same node without a creation.
- Four parked workers each held an independently interned short string and a copy:
  the pinned node reached nine refs, cache references rose by eight and hits by four.
  Copies use the shared probe header `src/jet/include/jet/PString.h:97–110,134–146`;
  interning, locks and destruction are KS calls. One worker consumed a 1,013-byte
  allocation from main. Main checked and freed all four workers' pooled and packed
  payloads and reclaimed both sets in reverse order. A one-byte packed sentinel kept
  the free chains live. This handoff is controlled, not an inference from elapsed time.
- One release event then let all four workers run 512 iterations each without a
  prescribed interleaving. Each filled and checked both allocation types across cache
  operations, alternating 133 and 134 bytes with a copy and checking identity against
  the pinned string and complete text. After join: one pinned ref, zero net live/used
  change, one new node and 2,051 hits **including** the four parked lookups. The heap
  was empty after releasing its sentinel. This tests concurrent callers, not lock wait
  duration or every scheduler order. Probe counts and chain order in this phase are
  schedule-dependent and not compared.
- `Destroy` `3a290/52100`, `CollectGarbage` `3a1c0/51b40`, `PString.cpp:123–139,327,411–426`.
  Each sweep checked all 997 cursor advances and that other buckets' turns did not
  shrink the watched chain. Three nodes became just the live pin; KS `New(176)`
  recovered the former long node. Dropping the pin and sweeping left an empty chain
  and baseline live/used counts. `nodes` stayed at +3: cumulative, not occupancy.
  A fresh lookup created node four without a hit; release and sweep again left zero.

**Concurrency limit.** Retail `39cce` and local `51d5c` increment `liveRefs` without a
lock prefix **before** entering the critical section at `39cd6/51d5f`
(`PString.cpp:240–244`). Concurrent `Create(text)` can therefore lose counter updates;
this is a shared static risk, not an observed divergence. Text creation here is serial.
Workers use `Create(ch,count)` `3a020/51e20`: enter `3a039/51e33`, insert
`3a099/51e5c`, leave `3a0a8/51e6b` (`PString.cpp:313–325`). No claim about concurrent
text-counter accuracy, simultaneous GC, allocator diagnostic totals, arbitrary heap
mixing, cancellation or process detach. See [JFP2 ownership](Ownership.md) for a
separate cross-module last-release fixture.

## JFP4.9

D016 is now an observed **retail quirk**, not a difference in the port. Run
the same `jfp_memory.exe text` in a fresh ordinary-name KS process per trial.
The optional diagnostic is separate from the deterministic no-argument pair.
Eight workers each retain 4,096 references to one pinned string. Check every
identity, exactly 32,768 hits, no new node, 32,769 node references, then drop
the 32,768 owners serially and require the node to return to one. The residual
global delta must equal the observed deficit, not a hard-coded scheduling result.

`jfp47/jfp4/accounting`: three processes per side. `liveRefs` fell short by
39, 43, 20 in retail and 46, 37, 52 locally. The ordinary locked character
control still returns to baseline. Do not compare loss rates or infer a lost
node, premature reclamation or safe concurrent GC. Changing the shared
counter protocol is outside a parity repair.
