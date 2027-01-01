# Jet interface (build 61388)

For a walkthrough of menus, scenario HTML and online pages, see
[How the Trainz interface works](InterfaceOverview.md).

Win32 Release, 2026-12-31. Both DLLs run under their original names without renamed UI DLLs.
All addresses below are retail RVAs. The export count measures ownership, not coverage of
all private functions, dialogs, fonts or languages.

## Module boundary

- `InterfaceResources_7c` registers `cursor.txt`, `icon.txt`, `bmborder.txt` and `font` at
  `0x9360`. Font creation (`0x7540`) supports resource-backed and on-the-fly faces. The module
  owns the bitmap and GDI glyph paths, pages, cache, formatting tags, line measurement, wrapping,
  clipping and drawing. It does not import InterfaceSystem.
- `InterfaceSystem_7c` imports 32 InterfaceResources symbols. It binds the resource handles to
  the desktop, event and callback paths, regions, dialogs, sprites, console and profiling overlays.
  The desktop registers an Interface task with Kernel, observes InputSystem through an input
  extension, and manages the active context, focus paths, timers, selection and drag state.
  Render2DCore supplies canvases and selection boxes; RenderSystem supplies layers and the render
  kernel. Even headless sprite and OSD tests need a real `-NullRender` kernel.
- `trainz.exe` and `DebugSupport_7c.dll` import 81 and 17 InterfaceSystem symbols respectively.
  The game exercises the menu and formatted scenario briefing through this boundary. This does
  not identify the whole game HTML renderer with these DLLs or test the separate Mozilla web dialog.

`JetGetPluginsInterfaceSystem` (`0x27040` → `0x26f90`) registers 32 region factories in order,
then the 8a font, dialog resource and desktop. The first 11 region registrations use the
`7653E000` group, the rest `7653E001`. Cluster and Custom share an ID. Do not generate this list
from `plugins.ini`: TreeView, for example, has a constructor but no such factory. Region creation
(`0x413f0`) handles the leading `I`, `Edit` and `Aux` aliases and Custom fallback. Config creation
(`0x41650`) temporarily attaches the root to a tree while applying properties.

## Win32 dispatch

| DLL | Local exports | Exported vftables | Slots | Exported vbtables |
|---|---:|---:|---:|---:|
| InterfaceResources | 169 | 9 | 164 | 2 |
| InterfaceSystem | 2,022 | 85 | 3,499 | 34 |

`check_exports.py`, `check_thunks.py` and both exported-table modes of `compare_vtables.py`
(limit 256, with and without `--local-names`) passed. All eight bytes of each exported vbtable
matched. Some base handlers share return bodies (`0x8c00`, `0x2fd0`); a shared address does
not establish that an override is missing. The live desktop probe creates all 32 factories,
compares primary and secondary table lengths, checks the complete-object cast and virtual
`IsOpaque`, then adds and releases references through the secondary base.

VC8 places the virtual `ReferenceCount` eight bytes later than current MSVC on four complete
objects. Padding their C++ fields would move derived members. `ControlLayout.asm` keeps the
compiler's subobject construction and primary RTTI, supplying the complete-object vbtable,
secondary locator, adjusting entries and deletion. Check and Radio still use the shorter tail.

| Control | ReferenceCount offset | Complete bytes |
|---|---:|---:|
| EditBox | `0x158` | `0x160` |
| Static | `0x15c` | `0x164` |
| Button | `0x184` | `0x18c` |
| Switch | `0x1f8` | `0x200` |
| Check, Radio | `0x1f0` | `0x1f8` |

The extended `--rtti` scan is **not clean** for InterfaceSystem. All 19 retail resource tables
and 163 of 168 retail system tables have local counterparts of matching length. VC8 rewrites
five vfptrs after imported construction. The replacement keeps the dependency tables:

| Object | Retail write sites | Rebuilt owner | Slots |
|---|---|---|---:|
| Canvas | `0x7d9e`, `0x80c4`, `0x2313f`, `0x231cb` | Render2DCore | 11 |
| SelectionBox | `0x116d4`, `0x4918a` | Render2DCore | 11 |
| InputUIExtension | `0xb56d`, `0xb573` | InputSystem | 4 + 2 |
| ResourceNamelessDatabase | `0xb923` | KernelResource | 5 |

The probe checks both extension vfptrs and the database vfptr after initialization against the
retail RVAs or the dependency exports. Canvas and SelectionBox lengths were checked statically.
The local image also contains compiler-generated exception tables, control subobject tables and
additional template or timer metadata. `Region` retains Rect, DLTreeNode and PluginInstance;
the shared flat four-int Rect does not expose the retail Point and Size RTTI bases. Do not assume
cross-casts to those types or identical private table addresses. This is not a native x64 layout.

## Win32 fixture

Use the [build inputs](../README.md) and fresh Release binaries. Both UI export TSVs are required.
`ORIG_UI` supplies the private 22,854-byte 8a font at `0x8fce8` during generation only. Do not
commit the extracted header. Build the probes from the repository root:

```powershell
$tests = (Get-ChildItem src/jet/tests/diff_ui_*.cpp).BaseName
cmake --build build32 --config Release --target InterfaceResources_7c InterfaceSystem_7c $tests
```

Stage the probes with KernelStandard, Kernel, KernelResource, KernelResources, RenderSystem,
Render2DCore, InputSystem, `ijl10.dll`, `Microsoft.VC80.CRT` and the stock `plugins.ini` in
isolated directories. Run each executable from its own fixture directory in a fresh process.

| Probe | UI DLLs and comparison |
|---|---|
| `diff_ui_desktop`, `diff_ui_resources`, `diff_ui_scroll` | Separate retail and rebuilt directories, normal names only. Compare stdout byte for byte. |
| `diff_ui_region_props` | Rebuilt pair plus both `_orig.dll` controls, **without** `plugins.ini` to test unregistered creation. |
| Other `diff_ui_*` | Rebuilt pair plus both `_orig.dll` controls. Check the process exit code. |
| `diff_ui_font --standalone` | Rebuilt pair only, no renamed originals. |

All 27 processes passed with retail KernelStandard and again with local KernelStandard; other
Jet dependencies above were rebuilt. For the second set the private fixture linked the same
probe objects with an embedded x86 `Microsoft.VC80.CRT` 8.0.50727.6195 dependency and a forced
`msvcr80.dll` `_getpid` import. This establishes the activation context for retail components;
copying the CRT directory alone did not suffice. The replacement UI DLLs do not import that CRT.

The probes cover CP1251 Cyrillic metrics and pixels, bitmap and TrueType fonts, resource drawing,
handle copies, sprite callbacks, OSD, region lifetime, tree order, painting, sizing, properties,
key routing, dialogs, groups, editing, controls, list and tree scrolling and desktop teardown.
`diff_ks_small` passed 11,153,648 checks, the two `task_probe` logs matched (92 lines), and
`diff_rs_u13` matched 71 lifetime, 71 closure and 30 dump checks plus 250 FIFO entries.

## Game checks and limitations

Use the [isolated lab](agents/cutover.md#repeatable-game-checks). Do not save the session.

- `ui-reference01` failed in QuickDrive with retail UI and a mixed graphics fixture:
  `msvcr80+0x1500a`, next frame `RenderDirectX9_7c+0x111a1`. This is not a passing control;
  [D059](jfp/Game.md#historical-quick-drive-failure-d059) later identified the old Water draw arguments.
- `ui-reference02` and `ui-local01` used identical retail Jet dependencies, changing only the
  UI pair. Both reached the menu, route and session previews, QuickDrive environment panel,
  return to routes, Elevated Railroad, Easy Mode, briefing, HUD, cab and external views,
  acceleration, braking and no-save exit. The local run reached 20 km/h. The banner and train
  photo crops matched exactly. The lower paragraph had the same wrapping but small pixel
  differences (maximum RGB deltas 4, 4, 3). The game ran in English; Cyrillic was tested separately.
- `ui-jet01` repeated Elevated Railroad with the local core, InputSystem, Render2DCore, both UI
  modules and the verified DX9, RenderSystem, Render3DCore, Foundation and Water binaries from
  the `dx9-jet31-05` set. Extension was staged, not observed loaded. All three successful runs
  reported `verified`, clean shutdown and zero exits for both Trainz and TADDaemon. The original
  lab DLLs and settings were restored and verified against 29 SHA-256 entries.

An 85 ms track press moved the briefing by 366 and 274 client pixels in the paired runs. In
`ui-jet01` three presses from the top moved it by 293, 273 and 279 pixels. Equal wall time is
not a deterministic scroll test. `NormalState::UpdateAutomatic` (`0xfba0`) dispatches FastLeft
on every held update; RepeatLeft waits 400 ms and then 40 ms. `Slider::LDown` (`0x451c0`) pages
outside the thumb. In both desktop probes a normal press advanced once, three fast updates
advanced one page each, and release stopped paging. The later
[game trace](jfp/Game.md#briefing-dispatch-d060) shows that the briefing uses
the EXE's own time-scaled track, not that fixed-page Jet slider.

Intentional bounds: stop a counted wrap at the end of the prefix, do not walk past a trailing
escape or a malformed bitmap sheet, bound signed OSD glyph lookups and formatted output, stop
an exhausted hotkey chain without a marker, and retain the Cluster title pointer across unlink.
The isolated retail `diff_ui_font --orig-prefix` call to `GetH(2,"AB",1,1000)` exceeded seven
seconds; keep it out of unattended comparisons. Shallow font copies, shared profile history
and the stale exported sprite pointer after final release (`0x24153`) remain lifetime hazards.

## JFP4.8

`jfp47`, `20270101T202231578737Z`: all 26 UI and Debug programs plus
standalone font. D050: the ordinary-name comparison only substituted the
pair on retail dependencies. Trying the reverse exposed nine `c0000142`
starts in twelve attempts. All six inherited EXEs lacked the documented
VC80 import and manifest. Relinked just these probes with `@crt.rsp`;
retained the same 19 audited DLL/map hashes. `jfp_run.py` now runs the
original and `local-deps` cases: retail pair on rebuilt dependencies vs
the entirely rebuilt tree. `20270101T202603748440Z`: 12 nonempty equal
comparisons, 24 processes, no renamed originals. Not a game or GPU check.

- Context callbacks 2 → 3 and one observer on restore; removed with task.
  Fixed paging 3, 6, 9, 12 then stationary. Region paint matched 628 calls
  and values plus 38,400 pixels. Real scrollers, trees and drop-downs.
  Keep the [failed mixed control and wall-time difference](#game-checks-and-limitations)
  separate (D059/60). No new briefing or HUD screenshot.
- `6350` extracted nested red and half-alpha green into the real color list.
  `2f80/3750` rendered changed, clipped pixels for text and repeated glyphs
  on grid, strip, Arial and Courier New. CP1251, cache rebuild, 14 tag cases,
  OSD 512×512 and 35 measurements passed. Not an installed localized game.
- D051–54 and D057 retain the guards above. Local only: count 1 for AB,
  width 14 at `80 db` hex (`33e58` sign-extends) and two restores without
  marker (`48ca4`). No repeat of the retail timeout. `7c07` unlinks and
  `7c09` reloads the title cleared by unlink; the saved pointer is static
  evidence, not an unsafe stock call. Same limit for malformed sheets,
  formatting overflow and independently freeing shallow copies (D058).
- [Debug](Debug.md#win32-fixture) repeated 333 interface checks, six console
  checksums, recorder observer changes, release and reload. Thirteen texture
  quads CRC `c5305df3`. `16ba` uses the pre-release count. Neither the stale
  DebugControl nor sprite address was dereferenced after release (D055/56).

## JFP5

The [historical failure](jfp/Game.md#historical-quick-drive-failure-d059)
did not recur with the [UI pair on retail or rebuilt dependencies](jfp/Game.md#reciprocal-ui-controls).
Keep the negative control: the producer of the invalid source in the old
mixed stack is unknown. A [short release and a longer hold](jfp/Game.md#input-and-briefing-d060)
produce different offsets. Even two holds with no intervening presentation
can scroll the text by different amounts. The actual held-update counts
remain unknown.
