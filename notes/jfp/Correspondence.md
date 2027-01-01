# JFP1 — retail-to-source correspondence

This is the static inventory for the [JFP0 Win32 cohort](../JFP.md), not a claim that every
private method is understood. No full decompilation is needed. From the repository root with
`pefile` and Capstone (observed 5.0.7), run:

```powershell
python -B tools/jfp_inventory.py
python -B tools/jfp_review.py
python -B tools/jfp_map.py
```

Keep `.scratch/jfp1/` private. `summary.tsv` partitions the 19 modules; `boundaries.tsv` joins
cross-module Jet transfers. Each `<module>_7c/` contains the following TSVs. Addresses are
module-relative hex, not process pointers. Only compare local addresses against the DLL and
MAP hashes in `.scratch/jfp0/scans/abi.tsv`. Rebuild cleanly after changing inputs. The
[reviewed contracts](../../tools/jfp/correspondence.tsv) are the small maintained layer; the
machine inventory is regenerated, not hand-edited.

## 1.1–1.2 — entries, exports and aliases

`functions.tsv` preserves each of 20,219 Ghidra entries exactly once. Of these, 1,381 are
thunks: 1,335 jump through IAT slots and 46 jump directly. `thunk_target` is the IAT entry
if `thunk_import` is set; otherwise it is a code RVA. Five registration exports are thunks.
18,838 non-thunks = 9,028 directly exported bodies + 4,575 EH labels + 5,235 internal entries.
A map size is a byte count and not necessarily a contiguous interval.

`exports.tsv` resolves all 12,057 names through original ordinal and spelling, rebuilt PE,
`.def` aliases, the matching MSVC link-map symbol **at the rebuilt RVA**, and the compile
object path from Ninja. Paths start at `src/jet/`. `symbols.tsv` includes other link-map
symbols owned by project objects. A translation unit is not a source-line claim; templates,
inline functions and header bodies may belong to multiple objects. `imports_by` describes
normal/delay imports of the archived consumers, not observed calls.

- 10,743 names point into executable sections (9,033 addresses). 1,314 names point elsewhere
  (1,298 addresses), including 517 vftable and 91 vbtable names. Neither group counts as
  ordinary callable code merely because it has an ordinal.
- 641 retail addresses have multiple exported names. 96 of those groups point to more than
  one rebuilt address (86 code, 10 data). Preserve every alias and every ordinal. Check
  identity-sensitive uses of split addresses in JFP2 before accepting them as benign.

## 1.3–1.4 — private bodies and dispatch

The 5,235 internal entries have a structural `category` and a separate `link`. The strongest
available link is shown first; other evidence columns are retained. The categories are not
additive with link counts. For this snapshot:

| Link | Internal entries | Meaning |
|---|---:|---|
| `reviewed` | 6 | Explicitly registered contract, including partial or failed scenarios |
| `slot-candidate` | 1,560 | Unique table label and slot gave at least one local pointer; not verified dispatch |
| `mention` | 602 | Source comment cites a matching number; verify the module and intent before accepting |
| `unlinked` | 3,067 | No such link. Not evidence of a missing implementation |

Among unlinked entries, 1,917 have an example literal path from an export or table entry,
687 more have relocation references and no such path, and 463 have neither. Prioritize
resource ownership, live callbacks and initialized dispatch over isolated helpers. The largest
unlinked groups are InterfaceSystem (608), RenderOpenGL (346), RenderSystem (342) and
Render3DFoundation (309). `internal-unresolved` is a narrower structural class (309 across
all modules), not a synonym for unlinked. Inline and split matches require evidence from
the enclosing caller, not an arbitrary nearest address.

`slots.tsv` keeps 29,061 static observations under 1,438 export/RTTI table labels and 8,566
historical rename observations separately. The latter can repeat a target and lack the
subobject offset. Static rows: 25,811 candidates, 232 name conflicts, 1,023 possible dynamic
slots, 1,959 positions in missing tables and 36 missing positions in existing tables. Scan
limit: 256 per label, bounded by the next table and raw data. Do not equate any count with
unique virtual functions. Factory hints span 112 distinct retail targets; roles are inferred
from interface families. Verify the live owner and `this` before use. `address_refs` records
relocated absolute pointer sites, not proof of callback registration.

## 1.5 — lifetime and missing entries

Keep constructor/destructor spellings on every export and role hints in `lifetime`. The
original has 1,137 constructor and 568 destructor export names. Flag-gated delete patterns are
candidates. All 4,575 named EH funclets have one or more x86 registration parents; 360 have
several. Parentage follows the relocated handler stub, `__CxxFrameHandler3`, FuncInfo and
unwind/catch maps, never adjacency. Water `19380` belongs to `efb0` (short frame, FuncInfo
`21454`). InterfaceSystem `53800/5380a` belong to `6d40` via the taken branch to the `6da0`
registration (FuncInfo `692e8`). This identifies registrations, not every possible exception.

`outside-map.tsv` keeps 1,001 distinct additional addresses outside the original denominator:
906 CRT initializer targets, 67 teardown candidates, five reviewed private entries (four
KernelStandard report routines and a KernelResource thread callback) and 23 branch targets.
A branch target can be a detached block, not a new function. Inspect `.life_basis` or the
outside-map evidence for the registration and owner. No guessed function spans are added.

## 1.6 — callers and side effects

`edges.tsv` contains 47,944 decoded transfer sites: 17,861 direct mapped transfers, 16,974
IAT transfers, 13,080 unresolved indirect transfers and 29 transfers outside the map. Only
reachable instruction starts within the map entry's bounded decoding window and byte budget
are followed. Computed targets, detached chunks and exception-only paths can be absent.
`example_path` is one literal route, not a complete runtime stack. `boundaries.tsv` resolves
15,035 IAT sites to 1,358 distinct Jet DLL/symbol pairs, preserving source and destination
RVAs. `api_hint` groups literal imported operations for review; a potential wait, release,
write or notification is not an observed effect. The caller notes below trace actual arguments
and compare observable state. Do not infer indirect targets from an operand displacement alone.

## 1.7 — targeted instruction and differential review

- [Kernel](Kernel.md): D001 was a fixture error. D002 remains a stock round-trip difference.
- [KernelStandard and KernelResource](Core.md): D003/D004, conditional D005 and distinct D008/D009.
- [WaterSystem](WaterSystem.md): D006 is a static argument mismatch; D007 is confirmed by
  unnormalized comparison. No on-screen claim. Keep the eight failed comparisons visible.

No engine behavior was changed. The next ABI audit should start with the live Bump boundary,
shared exported data, secondary bases, thunk adjustments and the unresolved slot conflicts.
The three reports and the open private queue constrain any later claim of parity.

The numbers above are the JFP1 snapshot. [JFP2](ABI.md) adds reviewed input slots and
shutdown routines, including a separate off-map texture-name array destructor. Regenerating
the crosswalk consumes the newer ledger; “reviewed” includes confirmed missing overrides.
