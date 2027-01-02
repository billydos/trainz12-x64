# Jet Functional Parity — Win32 Release 61388

JFP qualifies the reconstructed Jet as a reference **before** TNI or x64 work.
The [approved plan](../JFP_PLAN.md) owns scope, stage exits and the correction cycle.
Replacement, absence of an import, initialized ABI, instruction review, a witnessed
contract and a game result are independent claims. The [replacement progress](../README.md)
is not a parity percentage. The early Jet SDK is a vocabulary reference, never a 61388 ABI.

## JFP0.1 — controls

[originals.tsv](../tools/jfp/originals.tsv) pins 46 members of `Trainz Simulator 2012 Build 61388.rar`
by relative path, byte count and SHA-256. `trainz.exe` has fixed file version 1.5.0.61388.
The 22 `_7c.dll` hashes also match the independent `archive-audit-61388` tree. Use the archived
TADDaemon (`7b066f74…`) and TNI (`4fb23729…`) as stock identifiers, not whatever is in a working
`bin`. Neither is launched here. `version` is the PE fixed field, not a localized display string;
`imports` lists distinct lower-case module names, not call counts. No DLLs, generated shader
text, private maps, binary analysis dumps or raw test output belong in Git.

The 19 mapped DLLs have 12,057 export names, 1,314 outside executable sections and 9,033
unique executable RVAs counted per DLL. Of these addresses 9,028 match non-thunks and five
match thunks. The maps contain 18,838 non-thunks and 1,381 thunks. Of 9,810 non-thunks
without a direct export, 4,575 have an EH name prefix (`Unwind@`, `Catch@`, `Catch_All@`).
The remaining **5,235** are classification candidates, not missing implementations. Keep
EH cleanup attached to parent contracts. `vtnames` records renames, not a full slot census.
Lexer, DSMoviePlayer and VFWMoviePlayer are external. In particular VFW is registered in
`plugins.ini` and imports Foundation; neither fact proves playback. InputDirectX is in scope
but has no dedicated differential target. `tni_allocator_probe.cpp` is outside the Jet build.

## JFP0.2 — one binary cohort

Start in the repository root in an x86 MSVC developer shell with Ninja, Python 3.11+ and
`pefile`. Use a fresh `.scratch/jfp0/build`. Extract just the manifest paths under
`.scratch/jfp0/originals/Trainz Simulator 2012/` using 7-Zip, preserving the CRT directory.
Do not extract over an existing game. Follow the [build instructions](../README.md#-building-32-bit-drop-in-modules)
for the export TSVs, import libraries and static-md vcpkg tree. The following PowerShell
commands use the local paths of the baseline; adjust the two dependency roots as needed.

```powershell
$j = "$PWD/.scratch/jfp0"
$b = "$j/originals/Trainz Simulator 2012/bin"
$e = "$j/exports"
python -I tools/extract_animated_lit.py "$b/Render3DCore_7c.dll" "$e/AnimatedLit.inc"
python -I tools/extract_graphics_programs.py $b $e
cmake -S src/jet -B "$j/build" -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_SHARED_LINKER_FLAGS=/MAP `
  "-DEXPORTS:PATH=$e" "-DIMPLIB:PATH=$PWD/.scratch/implib" `
  "-DVCPKG_X86:PATH=$PWD/.scratch/deps/vcpkg_installed/x86-windows-static-md" `
  "-DORIG_KS:FILEPATH=$b/KernelStandard_7c.dll" "-DORIG_IS:FILEPATH=$b/InputSystem_7c.dll" `
  "-DORIG_RS:FILEPATH=$b/RenderSystem_7c.dll" "-DORIG_UI:FILEPATH=$b/InterfaceSystem_7c.dll"
cmake --build "$j/build"
python -B tools/jfp_inventory.py
python -B tools/jfp_review.py
```

For a correction run, set `$env:JFP_COHORT = 'jfpfix'` (use a new name for each
cohort). JFP tools then write under `.scratch/jfpfix/jfp0` through `jfp3`. Keep
`$b` pointing at the verified JFP0 originals; set `$j` to the new `jfp0`, copy
`exports` there, set `$e` accordingly and repeat the configure and VC80 steps.
Reuse only unchanged DLL/MAP/DEF sets and unchanged test programs from the frozen
cohort; rebuild modified targets and callers. Re-run inventory, JFP1 maps and
JFP2 signatures before live dispatch. Never pair an old local RVA with a new DLL.
Use the corresponding private paths for manually compiled probes. Unset the variable
with `Remove-Item Env:JFP_COHORT` before using the baseline or Ghidra workflows.

The audit checks retail hashes, Ghidra function-map hashes, TSV ordinals/RVAs/names, owned
symbols, x86 binaries and same-link DLL/MAP timestamps. In `scans/abi.tsv` check IAT jumps and
table candidates separately from fatal export, forwarder and normal/delay `_orig` import
failures. A scanner exit 1 **with a reported candidate** remains an open finding, not a tool
crash or a pass. Raw scanner output is retained beside the summary. Scans are retail-centric,
limited to 256 slots per table, and cannot prove live ownership, conditional calls or dispatch.

Initial cohort: source `595294f` (Jet unchanged), MSVC 19.52.37032.0 `/O2 /Ob2 /DNDEBUG /MD`,
Win32 Release, 19 DLLs, 19 matching DLL maps, 168 executables. All export checks passed.
KernelStandard's `File::Path::Add`, `Date::Str`, `Time::Str` jump through CRT imports, not Jet.
The exported-table scan saw 10,322 retail slots. Differences: 52/517 labels, 77/517 with
local names, 244/1,438 with names and RTTI. Modes overlap. Same counts as preflight; this
is not independent proof of each candidate. The `diff_rs_u6b` build reports C4172 at the
cast helper and C5056 at the array comparison; review the probe before relying on unobserved paths.

## JFP0.3 — probe catalog

[Core/input](../tools/jfp/core.tsv), [KernelStandard](../tools/jfp/standard.tsv),
[RenderSystem/2D/water](../tools/jfp/render.tsv), [Render3DCore](../tools/jfp/core3d.tsv),
[other graphics](../tools/jfp/graphics.tsv) and [UI/debug](../tools/jfp/ui.tsv) partition the
168 executable targets, not the contents of an old fixture. Each row specifies the primary
owner, arguments (`-` means none), fixture, witness and limitations. The runner expands
`{bin}` to a disposable directory and `{assets}` / `{textures}` to the isolated game's root /
`UserData` for corpus reads only. A case needs a positive witness for its stated path.

```powershell
python -B tools/jfp_run.py diff_krs task_probe diff_rs_u11
# All catalog entries and secondary modes:
python -B tools/jfp_run.py
```

Use a trusted local build, an interactive desktop for HAL/WGL, x86 `d3dx9_42.dll` and the
isolated `.scratch/game61388/game` corpus. No game process is started. Each child has its own
bin, cwd and TMP/TEMP. Only System32 is on PATH. The ordinary Win32 probes use the normal-name
replacement and renamed retail peer on retail dependencies; special probes can also have
compiled-in code or extra preloads. UI and Debug are indivisible pairs. `paired` compares
nonempty file output or stdout byte for byte in two processes with normal names. `solo` and
standalone fixtures stage all 19 replacements without renamed originals. `--retail-cg` is a
separate explicit control. No claim that every staged DLL loaded. `plugins.ini` is present
except for `diff_ui_region_props` and explicit `noreg` runs. `cfgp_probe` is diagnostic;
`golden_kernel` produces a reference, not a comparison. The hanging retail prefix case is
excluded. `diff_ks_window` uses a private desktop; `diff_ks_thread` creates a local ping child.
Do not run two full series concurrently. The 180-second process bound is not a timing oracle.

`runs/<UTC>/` retains exact EXE hashes, arguments, exits, wall times, stdout, stderr, pair files
and the DLL/MAP hash set. Nonzero, timeout or unequal pair returns failure; **exit-zero does
not award PASS**. Review optional branches, logs, hidden skips and diagnostic counters. Never
replace an earlier observation with a later run under a different loader configuration.

### VC80 control

KernelStandard uses an already loaded VC80 runtime. Copying the assembly alone is insufficient
for some local-first and all-local probes. The separate control links the **same test OBJ files**
with the archived x86 `Microsoft.VC80.CRT` 8.0.50727.6195 dependency and forces `_getpid` from
`msvcr80.dll`, following [the UI fixture](Interface.md#win32-fixture). Never substitute the loose
8.0.50727.42 file. To re-link selected EXEs after saving the first run, leave DLL flags unchanged:

```powershell
@('LIBRARY msvcr80.dll','EXPORTS','_getpid') | Set-Content -Encoding ascii "$j/crt.def"
lib /nologo /machine:x86 "/def:$j/crt.def" "/out:$j/crt.lib"
$dep = "type='win32' name='Microsoft.VC80.CRT' version='8.0.50727.6195' processorArchitecture='x86' publicKeyToken='1fc8b3b9a1e18e3b'"
"`"/manifestdependency:$dep`" /include:__imp___getpid `"$j/crt.lib`"" | Set-Content -Encoding ascii "$j/crt.rsp"
cmake -S src/jet -B "$j/build" "-DCMAKE_EXE_LINKER_FLAGS=@`"$j/crt.rsp`""
cmake --build "$j/build" --target diff_ks_alloc diff_r3d_u11
python -B tools/jfp_run.py diff_ks_alloc diff_r3d_u11
```

Use an empty `-DCMAKE_EXE_LINKER_FLAGS:STRING=` and rebuild the affected EXEs to restore the
base cohort. Re-scan if any DLL or map changed. Do not mix stale test programs into a full run.

## JFP0.4 — accounting

- [Correspondence](../tools/jfp/correspondence.tsv): seed only. Key by stable contract ID,
  module and original RVA relative to the archived image. Allow split, folded and inline
  relations. Source files are relative to `src/jet/<group>/<module>_7c`. A static pointer
  into an unmapped function is unresolved, not evidence that the map is exhaustive.
- [Observations](../tools/jfp/observations.tsv): one scenario, configuration, dimension,
  probe and run per row. Distinguish implementation, independence, ABI, instruction review,
  differential and game evidence. Count PASS, FAIL, PARTIAL, BLOCKED and UNTESTED separately;
  exclude only justified N/A. No record means no claim. A matching rejection cannot cover a
  successful path. Keep historical failures and record the changed dependency or fixture.
- [Differences](../tools/jfp/differences.tsv): distinguish reconstruction and fixture bugs,
  retail quirks, intentional departures and suspicions. Include decision and reopening criteria. Never count
  ASLR aliases, shared bodies, repeated assertions or multiple comparison modes as new logic.
  For a resolved bug set `fix_commit` to the verified commit prefix and `verification_run`
  to the replay ID. Use `-` for both when unresolved or not a repair. Keep the negative
  observation and add PASS evidence for each failing contract in that replay. The review
  checks links and verdicts, not the adequacy of the witness or Git history.
- [Process baseline](../tools/jfp/baseline.tsv): one initial outcome per catalog case, not a
  whitelist. A later control is additional evidence. Invalidate affected verdicts on changes to
  the binary, dependencies, caller, assets, hardware settings or witness. Preserve raw runs locally.

## Stage evidence

1. **[JFP1](jfp/Correspondence.md):** address and evidence inventory complete. Unlinked
   private bodies and candidate-only matches remain open; the inventory is not qualification.
2. **[JFP2](jfp/ABI.md):** Win32 ABI survey complete, not qualification. Preserve the
   unpaired private tables, ambiguous cleanup, teardown and dispatch findings through JFP3–4.
   [JFP2.9](#jfp29--local-ghidra-library) supplies the searchable retail bodies for this work.
3. **[JFP3](jfp/Loading.md):** core survey with ordinary-name allocator, string, file,
   plugin/task, resource worker, contention, bitmap, texture and exception probes. Matching
   lock cycles are not evidence of safety. Keep D002–5, D008–9, D013 and D016–17 visible.
4. [JFP4–6](../JFP_PLAN.md#jfp4--subsystems) include consolidation gates JFP4.9
   and JFP5.9. Fix confirmed reconstruction defects **before leaving each stage**,
   not at the next consolidation. Preserve the negative controls in all three registers.
   [RenderSystem](jfp/RenderSystem.md) records the first JFP4 exit, including
   the distinction between ordinary-name, paired and no-context driver checks.

## JFP4.2 — Render2DCore

Use the [JFP4.1 cohort](jfp/RenderSystem.md) (`JFP_COHORT=jfp41`), unchanged
Render2DCore `35641120ba8f`, Win32 Release. Rebuild target `diff_r2d` with the
early VC80 dependency; executable SHA-256 prefix `ae558c125c60`.

- `python -B tools/jfp_run.py diff_r2d`: `20270101T193132330158Z`. D028:
  the old input omitted the version and used `Texture "..."` rather than Jet's
  `Texture = "...";`. Zero of 2,000 files loaded; this did not prove that the
  parser needs the game. With versioned assignments, two additional mandatory
  controls returned 0 for `Sprite` and 1 for `Other`. Of 2,002 total files,
  1,326 loaded; both DLLs agreed on results, names, attributes and calculated
  size. SelectionBox, Canvas, sprite and resource checks: 124,806 total, zero
  differences. The paired test uses recording display and texture objects.
  At `159d`, 16 rectangles retained clipped fragments (first `0,18,5,2`),
  the 17th collapsed the tile to its clipped area `0,0,24,20`.
- `python -B tools/jfp_core.py sprite material`: `jfp4/run-b_04apmv`.
  [Standalone probe](../tools/jfp_sprite.cpp) in separate ordinary-name
  processes, no renderer patch or substitute. The logical name `ui/good.sprite`
  selects the physical `.sprite.txt` via KR `46c0/2370`; passing the physical
  name directly is not that path. `Open` at `3510` rejected the wrong root,
  recovered on a different resource, resolved the relative 8×4 atlas and
  unlocked it. Reopening on a second instance raised the reference count by
  one and dropping that instance restored it.
- Right-edge `UVI = 2,1,6,2` became `(0.25,0.25)–(1,0.75)`. Extending one
  pixel beyond kept explicit UV; omitted UVI selected the full atlas. Hidden
  rendering left the texture pointer untouched. Visible rendering selected unit
  zero, produced four white vertices from `(-0.125,0.75)` to `(0.375,-0.25)`,
  restored prior test and blend settings and also exercised the plain path.
  Removing the sprite entries released the texture and restored manager count.
  Six observations matched plus completion; the four material controls matched
  again. No GPU pixels or shipped route assets were evaluated.

## JFP3-FIX

The original JFP0–3 evidence in the module notes predates these fixes.
The [register](../tools/jfp/differences.tsv) links the selective commits. The private
cohort `.scratch/jfpfix` uses the JFP0 inputs and early VC80 control. Rebuilt the five
changed DLLs plus Kernel and 19 consumer programs in Win32 Release. Reused the other
13 DLLs with their own maps. SHA-256 prefixes: KS `85dd6bfdc1ef`, KR `809f1b379021`,
RenderSystem `d354f431d80f`, InputDirectX `6de18c29da81`, WaterSystem `b2669b091b2e`.

- `jfp_inventory`, `jfp_map`, `jfp_signatures`, `jfp_layout`, `jfp_rtti` and `jfp_abi`:
  46 inputs, 19 DLLs, 12,057 export names, no forwarders or renamed-original imports.
  The three KS CRT jumps remain scanner findings. Static candidate counts are 52/517,
  76/517 with names and 239/1,438 with RTTI, not behavioral failures or coverage.
  Ordinary-name live capture joined 29,061 slots, including unpaired entries, and all
  91 vbtable prefixes agreed. D014–16 are still questions, not resolved by these totals.
- `jfp_core` run `run-vozqwer9`: all seven traces equal. D009 now observes `used=1`
  before the permit wait, both releases and restored permits. The ninth distinct claim
  still blocks eight releases on both sides (D005). Queue, memory, scheduler, bitmap and
  texture controls also matched. See [reports and frames](jfp/Errors.md#jfp3-fix).
- `jfp0/runs/20270101T185645287016Z`: 21 recorded modes of 18 programs, all zero exits
  or equal pairs. Verified the 92-line task pair; KS handler/log/thread, KR system,
  888 successful bitmap loads, RenderSystem U4/U6d/U7/U11 (including 24 live tables,
  298 slots), InputSystem device/force, graphics registration and Water U1/U5/U7/U8a/U9.
  Separately `diff_ks_window . 5` matched 953 checks. The old 500-case timeout stands.
- [Water draw](jfp/WaterABI.md): 15/38 differing events on the old DLL, 0/38 after
  correction. [Water matrices](WaterSystem.md): 2,206 checks, no normalization or
  mismatches. D018: retail `14120/5850` call material slots `+c8/+cc`. Dual recorders
  saw all four calls on the display in JFP0, all on the material in retail and local,
  none on pass one. D019: retail `5180` sums terms 1,3,2,0 on row zero but 3,2,0,1
  on rows 1–3. With the three-axis fixture the old helper returned `-1.600000143`
  instead of `-1.600000024` at word 12. The corrected helper matched all 16 words
  against the retail routine. This is not a GPU or in-game submission test.
- [Input](InputDirectX.md): predicate, capability, command and lifetime witnesses
  matched. Six [ownership graphs](jfp/Ownership.md) each matched 26 observations.
  `jfp_live` also verified D012: `ModifierHost` 2/7/8/10 and `Modifier` 8 leave
  `12345678` untouched and return null in EAX. Never consume that as success.
- [Detach](jfp/Startup.md): both leaf traces, all 16 intermediate prefixes from
  Kernel through InterfaceSystem and the full graph ended with the same nine references
  by text and multiplicity. JFP0 retained 23 on the full graph. Attach counts still
  differ; active renderer shutdown is not covered.

## JFP0.5 — measured baseline (2027-01-01)

The initial 176 cases (`JFP0-A`, `20270101T155641705598Z`) plus three additional DX9
format-order/autogen cases (`20270101T160729629716Z`) cover 168 programs, **179 modes and
188 child invocations** including nine pairs. The process ledger preserves 149 zero exits,
eight identical pairs, 20 nonzero exits, one different pair and one timeout. This is not a
functional score. In particular:

- **19 of the 20 nonzero cases exited zero under the VC80 control**, with identical DLL hashes:
  ten KernelStandard cases, four standalone variants, golden_kernel, graphics_plugins, DX9
  smoke and both WGL modes. Control IDs are in the ledger. Do not equate loader failure with
  a behavioral mismatch or merge the two configurations. On the observed Radeon RX 7800 XT
  (driver 32.0.32031.5009), HAL checked 2D and cube textures with zero remaining device refs.
  WGL reported 320/1,920/24 pixels with zero errors and local/retail CgFX success. This is not
  a game screenshot comparison. `diff_rs_u11 . live` checked 24 tables and 298 slots.
- **D001 at JFP0 (resolved in [JFP1](jfp/Kernel.md)).** `diff_kernel_uid_version` reported 20,000 UId::Write mismatches from
  round 600,000 even with VC80. In fixed `uid-controls/` (`JFP0-UID`), relative and absolute
  bin arguments both failed with a minimal environment, both passed with the inherited one.
  The same relative invocation with `JFP_PAD` set to 4,096 `X` characters also passed. Console
  suppression alone did not change it. The fixture compares return, length and bytes as a
  single predicate. No attribution to an engine defect yet.
- **D002 reproduced.** The 2,732-line plugin pair differs only at lines 2,723–2,724: same
  compressed lengths and hashes, retail returns zero and local restores 20,000 bytes. Keep
  the unequal result. Separately, `diff_lzss` reports 42 corrupt-stream differences outside
  its main mismatch count. The task and edit-item pairs matched 92 and 307 lines; the latter
  actually created its manager. All six UI and Debug pairs matched.
- `diff_ks_window . 500` timed out at 180 seconds. A separate five-scenario private desktop
  control produced 953 checks and zero mismatches; it does not close the 500-scenario case.
  Previous activation races are documented in MODLOG. No foreground interaction is required.
- `diff_krs` originally exited zero at 211,546 checks with `no Resource::resourceSystem`.
  Both KernelResources DLLs import the Resource constructor from **normal-name** KernelResource.
  The repaired probe resolves that owner and fails on a missing symbol. `JFP0-KRS`
  (`20270101T160331947923Z`, repeated in the DX9 supplement) recorded 1,000 generated TGA
  attempts, 888 loaded and 219,530 checks with no mismatches. Scaling still returns null.
- `diff_r2d` rejected all 2,000 sprite files. `diff_kr_system` compared 79,773 results without
  active worker coverage. `diff_ks_filesub` read 2,964 archive entries and 107,469,230 bytes
  per side. `diff_rs_u6` used 400 files both with a working LZSS round trip and without the
  registry; `u6b` found 360 real and 240 generated descriptions. These are corpus-dependent.
- NaN payload differences are reported separately for KernelStandard math2 and four Render3DCore
  cases in the ledger. Keep their precision exclusions explicit. The 305-line golden output
  is a local reference, not an x64 result. No controlled game runs were performed.

JFP0 establishes the denominator and reproducible controls, not Win32 qualification.
The [JFP1 crosswalk](jfp/Correspondence.md) preserves these outcomes and adds scoped evidence
for private targets, lifetime, caller boundaries and disputed contracts.

## JFP2.9 — local Ghidra library

Open `build32-jfp29/Jet61388.gpr` in Ghidra. Keep its sibling `Jet61388.rep/` together
with it. This is a new project from 19 hashed Win32 61388 originals, not a recovery of
the upstream author's project. Back up the entire closed project **privately** before
cleaning build trees. Neither the project nor `.scratch/jfp29/` belongs in Git.

### Lookup

Start with `.scratch/jfp29/index.tsv`. The key is **module + RVA**, not the absolute
address: all 19 image bases are `10000000` hex. `c_line` through `c_end` are one-based
inclusive lines in `.scratch/jfp29/<module>.dll/<module>.dll.c`. Example: Kernel `17d0`
is `Jet::UId::Write`, lines 751–777 in this export. To extract one entry by VA:

```bat
python -B tools/extract_funcs.py .scratch/jfp29/Kernel_7c.dll/Kernel_7c.dll.c @100017d0-100017d1
```

- `origin=map` or `outside`: `jfp1_line` points into `.scratch/jfp1/<module>/functions.tsv`
  or `outside-map.tsv` respectively. `new` means neither contained that entry.
- `local_objects`, `mentions`, `reviewed_source` and EH `parent_objects` use paths relative
  to `src/jet/`. Keep `link` and `contracts`: an address comment, owner or slot candidate
  is not proof of implementation. `slots` includes historical observations. `exports` keeps
  aliases rather than picking one symbol for a folded body.
- `inside` points to `owner_rva` and that body's lines, **not** to another function.
  `thunk` records an import or target instead of inventing C. `warnings` means output
  exists but the decompiler reported problems; `emitted` does not mean correct code.
  `issues.tsv` records these diagnostics, failures, missing entries, contained addresses
  and map/ABI differences. Keep per-module `failed-flow.tsv` for failed instructions.
  `summary.tsv` has original and dump SHA-256 values.

### Scope and limits

The index has 21,225 keys: 20,219 historical entries, 1,001 extra JFP1 addresses and five
new bodies reached through initializer thunks. Ghidra recorded 21,198 functions including
1,387 thunks. All **19,811** other entries produced C (17,415 without captured diagnostics,
2,396 with warnings). No failed or missing entries in the final export. The first 60-second
attempt timed out at RenderSystem `11f00`, Display::CreateVertexTypeObject (38,054 bytes);
the 300-second limit produced a full block. Keep the 10,290 original instruction rows in
the local `first-pass/failed-flow.tsv` as diagnostic evidence, not a current failure.

All 23 previously unassigned jump destinations and four historical Render3DCore entries
were inside bodies. For `BackgroundResource::CallCallbacks` at `ef90`, Ghidra and REA
identify five ranges totaling 345 bytes. The old map split off `f030/f06e/f0b0/f0f2`;
conditional branches at `efe6/f03a/f078/f0ba` reach them, and `f0fa` branches back to
`efd0`. Do not split out those blocks or merge the intervening catch handlers. Four other
body sizes differ: InputSystem `10830`, KernelStandard `19880/48420`, RenderSystem `2e830`.
Retain the historical maps unchanged.

The scripts restore 2,886 vtable labels including thunks and add 981 missing entry points
without forcing splits. Comparing saved declarations with JFP2 caught 37 cdecl members
misread as thiscall (nested templates and an operator); the public decorated-name set
now supplies those spellings. At 8,995 of 9,033 public code addresses the convention
and, for cdecl members, explicit first `this` match. **22 mixed** receiver/convention
groups have no single safe choice, and 16 other addresses have no known convention.
This does not validate all types, imported prototypes, hidden returns or argument order.
The loader reported relocation markup conflicts and warned about cached MSVCR80 exports.
Use original instructions and isolated execution for disputed behavior, not pseudocode alone.

### Rebuild

Use the JFP0 verified files, current `jfp_map.py` and `jfp_signatures.py` output, Ghidra
12.2 and a 64-bit JDK 25. Close the GUI project. Start in a fresh checkout with neither
output directory present; never overwrite a project containing manual work. Ghidra rejects
dot-prefixed project path components. From the repository root in `cmd.exe`:

```bat
set "HEADLESS=D:\Program Files\Ghidra\support\analyzeHeadless.bat"
python -B tools/jfp_ghidra.py import "%HEADLESS%"
python -B tools/jfp_ghidra.py annotate "%HEADLESS%"
python -B tools/jfp_ghidra.py export "%HEADLESS%"
python -B tools/jfp_decomp.py
```

Stop on errors. `annotate` uses verified CRT roots, reviewed entries and teardown
candidates, not unassigned jumps. `export` reopens the saved project read-only with
analysis disabled. Repeat only the last command to refresh source links from regenerated
JFP1 tables without invoking Ghidra. Do not mix artifacts from different runs.

## JFP4.5

`jfp43b`, run `20270101T200428424564Z`. The hash gate refused an incidental
DX9 relink before launch. The replacement was isolated; the original audited
DLL and same-link map were restored by SHA-256 from `jfpfix`. No engine edits.
All 17 `diff_rdx9_*` modes matched, including reverse/all formats and autogen.
These include simulated loss, 98 mode cases, 8 device setups and 251 frame
cases, not physical monitor changes. Registration checked 155/161/161 slots.

- Hidden HAL reset succeeded between two full 2D and cube passes; zero final
  device references. This is a real device reset, not induced loss.
- WGL: 764 modes, 100 formats, IDs 2/44 for requests 0/4. Both recreations
  per request matched actual GL samples and eight stencil bits. Shared worker,
  direct and pooled PBuffer, depth, conversion, restoration and readback passed.
  320/1,920/24 pixels, zero errors. ARB activated; NV unavailable. Both CgFX
  paths passed. GL is compiled into the probe, not the retail display DLL.
- Both smoke logs matched byte for byte with retail RenderSystem substituted
  (`jfp4/driver`), including its selector. Exclusive fullscreen and physical
  loss were not forced. Driver camera, distant lighting, fog and image quality
  require the isolated JFP5 game pair; [earlier observations](RenderOpenGL.md)
  are not fresh captures.

## JFP4.9

**Decision: ready for controlled JFP5 comparisons, not qualified as the game
reference.** No outstanding confirmed reconstruction defect. Of 60 registered
differences, 20 port and six fixture defects have linked fixes and replays,
13 are retail quirks, 16 are intentional bounds or safety choices, and five
remain suspected. The [observations](../tools/jfp/observations.tsv) retain
negative controls, including current failures; these are not coverage rates.

Subsystem evidence: [RenderSystem](jfp/RenderSystem.md), [sprites](#jfp42--render2dcore),
[3D Core](Render3DCore.md#jfp43), [Foundation and Extension](jfp/Foundation.md),
[display drivers](#jfp45), [water](WaterSystem.md#jfp46),
[input](InputDirectX.md#jfp47), [interface and debug](Interface.md#jfp48).

### Exit replay

`JFP_COHORT=jfp47`, Win32 Release. Use the same signed-off DLL/MAP pairs
as `jfp0/scans/abi.tsv` and the VC80-linked UI pair executables, not a local
incremental build from an unrelated cohort.

- `jfp_run.py` run `20270101T203009215658Z`: 25 successful modes. UID/version,
  RS U3/U6/U6b, R2D, R3D U3/U3b/U8, WS U8a/U9, IS device, IW32 and all six
  reciprocal UI/Debug pairs. U3: 17 lists and 58 programs; removing trainz.exe
  or emptying the inputs in **throwaway** copies returned 2 with distinct
  diagnostics. U6: 300 cases each with and without registration.
- `jfp_core.py memory slots errors bitmap texture shader stream tex_bitmap dirty volume sprite bind observe`
  matched 13 traces in `jfp4/run-tzxzv8xp`. Separately, [water](jfp/WaterABI.md)
  matched 38 events in each of three graphs. The [private report](jfp/Errors.md)
  matched `assert=0 fault=1 repeat=0 complete` with filters `1e920/32890`,
  blocked dumps and no external reporter. D004/22: keep PE/header and initial
  frame validation, path and handle safety. EIP, 50 saved frames, cycle break,
  unknown address and overflow were checked, not corrupt memory recovery.
- `jfp_abi.py` repeated initialized slots, 91/91 vb prefixes, modifiers,
  keyboard, mouse, joystick, disabled and enabled effects. Abstract device
  slot 18 reaches CRT handlers; no pure call. [Ownership](jfp/Ownership.md)
  `witness-kkgokiiu` matched six graphs. [Startup](jfp/Startup.md) `tmpdc7jkds9`:
  nine equal pre-KS references and matching node multiplicities at every one
  of 17 prefixes and full teardown. No renamed originals in these graphs.

### Residual decisions

- D014. Follow the loaded targets in `jfp2/live.tsv`, not just table labels.
  ResourceBin Cache/Instant slots 1/5, DX9/GL loaders 4/5, Generic/OceanSim
  managers 0/2/4/6, FresWave/OneTex/Bump/Ocean materials 23/24/28: 28 concrete
  positions. Direct return cleanup matched: 22 pop four bytes, six pop twenty.
  Generic `b204/ee84` and OceanSim `c234/f9e4` also tail-jump through slot 24
  on non-null material. Eleven **base** entries still differ. No unsafe base
  call; reopen for a real base receiver and capture ESP around the call.
- D015. After the InputDriver base call, DirectX retail `212e..2151` and local
  `27ab..27cd` replace the displacement with `d−14` hex; Win32 `1194..11b7`
  and `22cb..22ed` use `d−10`. Both read the vbtable, not the transient word,
  with no intervening call. Complete and derived scalar releases match.
  [Ordinary destructor, unwind and vector deletion](jfp/Layouts.md) need
  evidence of actual use before changing MSVC-generated stores.
- D016 is now an [observed shared accounting race](jfp/Memory.md#jfp49);
  both violate the global count invariant. D002 remains a **different**
  `plugin_probe` pair (`20270101T203254634022Z`): lines 2723–24 only,
  identical compressed sizes and hashes but stock returns zero and local
  decodes 20,000 bytes. D005 reproduces eight releases waiting on the ninth
  distinct claimant in both isolated processes. D017 reproduces empty primary
  refusal after 12 bytes, valid cube 220 bytes. No change to stock algorithms.
- Keep the [registered](../tools/jfp/differences.tsv) protections (D025/26,
  D033–38, D047, D051–54, D057); do not run unsafe stock cases. D027: both
  classify Null format zero as 20 and reject it. Observe the actual caller
  and conversion link **before** replacement; never force the unchecked path.
  D059/60 require a controlled game pair, not more NullRender repetitions.

### Integration matrix specified at JFP4.9

For each allowed cell use the [isolated runbook](agents/cutover.md#repeatable-game-checks).
Pin identical stock TNI and daemon, known-good bindings, offline profile and
asset snapshot, cache temperature, resolution, settings, route and camera.
Record both processes' loaded hashes, sampling gaps and exits. Restore by hash
between cells after both processes exit. No real profiles or route saves.

| Order | Same-backend comparison | Required evidence or stop |
|---|---|---|
| 1 | DX9 retail vs retail, then WGL retail vs retail if supported | Establish repeat noise, menu, loading, shutdown, timing and memory. Stop on unstable control. |
| 2 | DX9 retail vs 19 local; repeat separately on supported WGL | Same scenes, settled Quick Drive water sequence, distant light and fog, actual samples/stencil, frame times. Do not mix the failed D059 graph. |
| 3 | Elevated on each stable pair | HUD and briefing at equal update counts (D060), motion, braking, long consist, unload, reload and no-save exit. Moscow stationary only if included. |
| 4 | Narrow a differing boundary only after ownership review | Keep UI and Debug pairs intact. No split heaps, registries or statics. Stop on unexpected loaded paths, unsafe input, crashes or hangs; preserve logs. |

No integration, TNI, daemon, x64, fullscreen or physical-device qualification
is implied. Unresolved high-impact questions remain blockers for JFP6 sign-off.

## JFP5

See the [isolated game matrix](jfp/Game.md) for the controls, replay,
measurements, exceptions and unexercised cells. Unlike the proposed
matrix above, both sides use the **same corrected TNI**, checked against
the archived input, and the stock daemon with periodic writes enabled.
Only the Jet graph changes inside a pair. This is not a test of pristine
TNI, an alternative daemon, the installed game or x64.

The [historical failure](jfp/Game.md#historical-quick-drive-failure-d059)
was an old Water draw ABI error, not a UI control. The [briefing](jfp/Game.md#briefing-dispatch-d060)
uses the game's time-scaled track. Keep the [slow WGL water cycle](jfp/Game.md#slow-water-modulation-d061)
distinct from the repaired DX9 flash.

JFP5.9.1–5: [archive storage](jfp/Game.md#archive-ownership-d062) corrected;
[full DX9 and WGL pairs](jfp/Game.md#final-paired-replay) repeated with
the archived daemon. The [WGL profile](jfp/Game.md#wgl-profiling-d063)
separates MainTask stalls from extra viewport time, not the cause of the
historical extreme. D063 remains open. JFP6 remains a separate decision.

JFP5.10: [viewport measurements](jfp/Game.md#viewport-cost) put most
of the measured cost in camera traversal. [D064/65](Render3DCore.md#jfp510-culling)
corrected two floating-point edges. All [six full replays and two stationary
controls](jfp/Game.md#jfp510-replay) passed without hooks; two
[diagnostic starts](jfp/Game.md#diagnostic-failures) failed. Hold approval
pending independent resolution of D063 and D066/67.

JFP5.11: [external profiling](jfp/Game.md#external-profiling) completed
12 clean starts without attaching. The [shared EXE search](jfp/Game.md#shared-trainz-stall)
accounts for a repeatable CPU burst on both APIs, not every long frame.
The [decision](jfp/Game.md#external-replay-decision) retains D063/66/67
and does not authorize JFP6.

JFP5.12: [fixed-view WGL](jfp/Game.md#fixed-view-controls) retained
65/68 matched windows. The [window-thread cost](jfp/Game.md#matched-frame-cost)
was higher on the corrected graph in both orders (D068). The
[presentation gaps](jfp/Game.md#sparse-control-and-presentation-gaps)
are not a one-to-one measure of Jet frame time. D063/66/67 remain open.

JFP5.13: [subsecond controls](jfp/Game.md#subsecond-controls) separate
multi-update PM intervals from post-frame waits. The [largest sampled
cost increase](jfp/Game.md#sampled-frame-cost) is in Core, with an
isolated [sphere recomputation penalty](Render3DCore.md#jfp513-bounds-cost).
Six clean exits; D063/66/67/68 remain open.

JFP5.14: [packed bounds rotation](Render3DCore.md#jfp514-bounds-rotation)
matched retail on both orientation setters. [Core-only replay](jfp/Game.md#bounds-replay)
reduced median paired thread CPU by 1.38%. A separate full retail pair
still showed +2.11% on the local graph. No D068 closure or JFP6 approval.

JFP5.15: [residual IP samples](jfp/Game.md#residual-core-samples)
and [same-input controls](Render3DCore.md#jfp515-residual-cost)
separate the six-plane loop, nonempty bounds updates and shared
helpers. The cost of marking descendants depends on tree shape.
No new mismatch or game launch; D068 remains open.
