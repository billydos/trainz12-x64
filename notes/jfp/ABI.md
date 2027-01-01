# JFP2 — Win32 ABI, dispatch and lifetime, build 61388

**Survey, not qualification.** Same 19 DLLs and link maps as [JFP0](../JFP.md). Addresses are
module-relative hex, slot indices are zero-based. See [differences](../../tools/jfp/differences.tsv)
and [observations](../../tools/jfp/observations.tsv). No engine change or game run. An analyzer
exit of zero means that the evidence was collected, not that the two sides are equivalent.

## Repeat

Use the JFP0 isolated files, VC80 control `crt.rsp` and an x86 MSVC developer `cmd` at the
repository root. Do not copy a renamed original into the live fixture. Raw output belongs
under `.scratch/jfp2`, not in source control. The `link` step must consume the response file.

```bat
python -B tools/jfp_inventory.py
python -B tools/jfp_map.py
python -B tools/jfp_review.py
python -B tools/jfp_signatures.py
python -B tools/jfp_layout.py
python -B tools/jfp_rtti.py
cl /nologo /std:c++17 /EHsc /O2 /MD /W4 /I src\jet\include /Fo.scratch\jfp2\jfp_live.obj /c tools\jfp_live.cpp
link /nologo /manifest:embed .scratch\jfp2\jfp_live.obj /libpath:.scratch\jfp0\build KernelStandard_7c.lib Kernel_7c.lib InputSystem_7c.lib RenderSystem_7c.lib @.scratch\jfp0\crt.rsp /out:.scratch\jfp2\jfp_live.exe
python -B tools/jfp_abi.py
```

Run the separate instructions in [Layouts](Layouts.md), [WaterABI](WaterABI.md),
[Ownership](Ownership.md) and [Startup](Startup.md) for compiled layouts, the controlled
Bump draw, mixed owners and process exit. Do not merge these configurations. In particular,
the Water comparator exits **1** on the observed D006 difference, after both children succeed.

## 2.1 — calls, results and adapters

`signatures.tsv` has one record per executable export name, including aliases. The public
spelling gives 7,667 cdecl, 3,055 thiscall, four stdcall and 17 undecorated signatures not
classified. A cdecl non-static member normally has the receiver at `[esp+4]`, not ECX.
The bounded x86 walk finds equal RET immediates for **10,132 / 10,743** names, none unequal
and **611 unresolved**. It follows direct branches within a section, assumes calls return,
stops at unknown tails, and caps each entry at 4,096 instruction starts. This does not
establish final ESP, EAX, register use, EH behavior or the order and meaning of equal-size
arguments. Private virtual bodies are not all exports; see D014.

- 595 by-value UDT declarations: both sides have 80 extra-word candidates and 40 matching
  simple hidden-buffer stores; 440 are only caller-pop candidates on both sides. The rest
  include one-sided store witnesses and incomplete decodes. SpriteInstance::GetPosition
  (Render2DCore `26a0/3210`) loads `[esp+8]` and stores through it. The scan also sees 94
  constructor names with an extra word on both sides. Do not infer the virtual-base flag
  without checking the caller; see [two actual construction paths](Ownership.md).
- 728 differing MAP spellings, including 80 convention changes in the declarations. 65 use
  fastcall adapters. The other 15 are UI and RenderKernel cdecl-labelled assembly/naked
  entry points: e.g. Button `5a20/3c16`, `ControlLayout.asm:29–44` consumes ECX and returns
  with `ret 4`. A linker name alone is not evidence that a cdecl call occurred.
- KernelStandard `Rand::operator()(float)` `3c500/56470` takes ECX, returns via ST(0) and
  pops four bytes. Retail `3c545–554` uses x87; local `564ce–df` multiplies in SSE2 double
  and reloads a double with FLD. The `double` adapter avoids a final float rounding, not
  proof of equal intermediate precision in all FP modes. No FP code or tolerances changed.
- **D006:** the retail AlphaMaskCache caller submits two Bump records and clears all counts.
  Stack size agrees; receivers, matrices and opacity do not. Five different events per draw,
  15 of 38 lines across the direct and two cache draws. This is separate from D007 and the
  normalized `diff_ws_u8a` output. [Raw witness and limits](WaterABI.md).

## 2.2–3 — object layout and this adjustment

[Layout inventory](Layouts.md): 1,732 source constraints, 687 in fixtures. Non-fixture rows
include 756 literal size and 214 offset constraints, 21 expressions, 52 alignment directives
and two pack sites. No literal alignof checks in that set. Separate compiler probes check
nine alignments and compare selected fields with instructions in five constructors.

`rtti.tsv` and `rtti-bases.tsv` compare COL, hierarchy attributes and ordered base descriptors
including PMDs. Of 921 retail RTTI labels, 507 matched, 290 differed, 124 were retail-only;
66 more were local-only. Separately, 517 export labels yield 307 equal hierarchies, 161
different and 49 without a local static locator. Do not add these overlapping counts.
Region `+a0`, tables `61490/639b8`, retains the ReferenceCount PMD `(0,44,4)` in decimal
but omits Point and Size locally. Matching offsets do not guarantee equivalent cross-casts.

`adjustors.tsv` compares recognizable leading adjustments followed by jumps. Among 26,043
static pairs, 80 fixed and 382 dynamic forms matched; 14 were retail-only, one local-only,
16 had different dynamic fixed terms and 25,550 were unclassified. All 16 are OpenGL vertex
program entries (ARB `+48`, NV `+84`). ARB slot 3 `20990/1908f` subtracts vtordisp on both
sides, plus `2c` locally. Retail `1ee36` then reads at `−44`, local `190db` at `−18`:
the same effective offset for this load. Do not generalize to the other instructions or
slots, or change the thunk without analyzing its tail.

## 2.4–5 — address splits and live tables

`splits.tsv` covers 96 split retail addresses: 74 code groups have equal observed cleanup
across every name and 12 have an unknown member. The ten data groups are **23 vbtable
names**, not writable shared application globals. `vb.tsv` compares 183 signed words across
91 exports: two per name plus the second virtual displacement of VertexProgramBasic's
primary table. All sampled words matched after loading. RenderSystem Display, Material and
NullMaterial have no local file payload for these words; live second words are `f00`, `9c`,
`a0`. No assumption that equal values restore pointer identity or cover private vbtables.

`tables.tsv` preserves 1,438 original labels. The 244 differing static labels comprise 118
same-label candidates, 49 recovered via an export at the same retail address, three display
factories, 28 labels found only in another local DLL and 46 with no corresponding label.
The latter two classes remain unpaired. The rebuilt parser tables for VertexProgram,
TextureProgram, GfxLanguageQuick and GfxLanguagePre expose only the first of ten detected
retail positions each. No reads past the shorter static tables.

`jfp_live` loads normal names in two fresh processes, validates paths, constructs and releases
DirectX9 and both OpenGL displays via registered factories, and records actual table and target
owners. Most tables are read from the initialized image, **not** from live class instances.
Raw probes are `retail.live.log` and `solo.live.log`. `live.tsv` retains both direct and
resolved addresses (up to eight leading E9/FF25 jumps, no arbitrary code execution), matching
export names and a narrow leaf shape. Body means unclassified. A shared alias is a candidate,
not proof of the particular override. Different CRT owners are counted too.

| Live result | Label-slot rows |
|---|---:|
| Same unique name and owner | 16,712 |
| Shared name at a folded address | 7,342 |
| Owner only | 3,498 |
| Owner changed | 126 |
| Same owner, different recognized body shape | 243 |
| External on both sides | 1 |
| Unpaired (403 other-owner labels, 700 absent, 36 parser positions) | 1,139 |

27,922 of 29,061 rows are paired. Deduplicating by retail module/table RVA/index gives
17,600 of 18,739 positions, 847 of 921 tables with at least one pair. This is address
coverage, not a count of calls, classes or matches. The 232 static name conflicts are 127
unique positions. Of those 232 rows, 214 compare `xor eax,eax; ret` with an AL-only zero
(82), plain return (83), external target (19), x87 zero (6), out store (10), or changed
cleanup (14). These differences depend on the caller's return contract. An additional 46
static-candidate rows changed shape without any name conflict.

- All 1,023 dynamic rows populated (298 RenderSystem, 403 Render3DCore, 322 OpenGL); the
  DirectX9 factory additionally supplied 155 positions at local `18b6c`. GL primary tables
  were `2a0c4/2a34c`. All five DirectX9 VertexBufferManager name conflicts reached common
  exports after resolving jumps, four folded. GL manager slots 14/15 change owner but
  both end in empty returns. No frame or device was opened by this audit.
- Of the dynamic rows, two changed owner: MultiPassBumpChunkT2/T slot 42 moves from
  Render3DCore `2d060/2cc40` to RenderSystem `3eb80/3eb60`, returning the same `29/27`
  hex constants. Two GL slot-5 shape warnings are a framed versus frameless false return
  (`b5e0/28b0`); the classifier deliberately does not remove arbitrary prologues.

### Confirmed dispatch differences

- **D010:** ForceEffectDirectX table `99ac/71f0`. Retail slot 2 inherits ForceEffect::IsValid
  (`6036` → InputSystem `f520`, valid byte `+84` and child list `+80`); slot 5 `1000`
  tests `(flags & 3) == 1` at `+8c`. Local `4100` puts that test in slot 2; slot 5 `5989`
  reaches base `IsLoaded` (`61c0`, false). A real base constructor with no device, no
  children and controlled derived storage yields valid for flags 0,1,2,3 in retail, only
  for 1 locally. Loaded is true only for 1 in retail, never locally. Restore the base
  table before the base destructor. No live effect creation or device calls.
- **D011:** DirectXJoystick `9af4/7340`, slots 7–11. Retail `44f0/45f0/4630/4660/46a0`;
  local `5905/590b/5911/5917/591d` import InputDevice's null/empty methods. The receiver
  fixture has one 16-byte capability, empty effect list, a device command recorder at
  byte offset `58` and flag `+2c8` off then 8. Disabled: no list or commands. Enabled:
  retail returns type 7, mask 18 decimal and commands 2,1,4,8,32,16 for stop, reset,
  pause/resume and mute/unmute. Local returns no list and no commands. Free the retail
  descriptor via KS Alloc::Delete. No real device, active effect teardown or input events.
  The abstract InputDeviceDirectX slot 18 also changes from purecall to false; no invocation.
- **D012:** real ModifierHost and Modifier base constructors, slots 2/7/8/10 and 8. Retail
  `1dec0` leaves the caller's `12345678` intact and returns null. Local `23f50` zeroes
  `[esp+8]`'s pointee and returns the pointer, not a matching empty function. This does not
  prove use of the base implementations by a game object. InputDriver[3] and BoneModifier[8]
  have similar static stores at local `6030` and `cbc0`; no call verdict for those.

### D014 — cleanup warning, not a demonstrated stack failure

Retail base bodies use plain RET. Local `ret 4` occurs in ResourceBin 1/5 (`85a0/63b0`),
CGShaderLoader 4/5 (`1dec0/317c0`), WaterManager 2/4/6 and WaterMaterial 24/28. Local
WaterManager 0 and WaterMaterial 23 use `ret 20` decimal. The latter Water base family
uses retail `15db0` versus local `69a0/6c00/b880`. CGShaderLoader::GetShader `97ca–d0`
loads slot 4, pushes one argument and sets ECX. This is compatible with a typed thiscall
override; it does not prove selection of the base stub. No mismatched call was forced.

## 2.6–8 — lifetime, ownership and termination

- [Six isolated ownership graphs](Ownership.md): 26 observations each, identical. Real driver
  retention, nested scalar last release, library reference and allocator reuse. **D015**:
  different intermediate vtordisp and ordinary destructor stores remain unqualified for
  unwind and non-scalar deletion. [Constructor evidence](Layouts.md).
- [Leaf reload and 19-module teardown](Startup.md): both leaf runs returned to nine KS
  references. **D013:** all 17 load prefixes isolate the extra fourteen references to
  RenderSystem attachment and identify the retained nodes before KS exit. No leak claim
  beyond that observation point.

Next: JFP3 should cover actual allocation and exception paths, cache lifetime, loader waits
and controlled scheduling. Keep the display, water and input findings for subsystem probes;
real game selection and hardware remain untested. Do not turn the unresolved rows into passes.
