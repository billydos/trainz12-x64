# Graphics modules (build 61388)

Win32 Release, 2026-12-31. All eight graphics modules own their exports and pass
name/ordinal, forbidden original import and thunk checks. The [progress table](../README.md)
measures ownership, not behavioral or visual parity.

## Win32 fixture

Generate one TSV per original DLL with `python tools/dump_exports.py <dll> <out.tsv> <undname.exe>`.
Stage the shadow, haze and water programs with `python -I tools/extract_graphics_programs.py <game-bin> <EXPORTS>`
before building. The generator verifies each NUL-terminated input. Keep the output with
the other private [build inputs](../README.md), outside Git.

For comparison, copy the fresh DLLs, matching maps, tests and `plugins.ini` into an
isolated fixture with the three `<module>_orig.dll` controls and their dependencies.
Run each probe in its own process from that directory:

```powershell
Get-ChildItem .\diff_r3df_*.exe, .\diff_r3de_*.exe, .\diff_rdx9_*.exe |
    Where-Object BaseName -notin 'diff_r3df_bone','diff_r3df_mesh','diff_r3df_shadow' |
    ForEach-Object { & $_.FullName .; if ($LASTEXITCODE) { throw $_.Name } }
.\diff_r3df_bone.exe . 500
.\diff_r3df_mesh.exe . 500
.\diff_r3df_shadow.exe . 200
.\diff_rdx9_texture.exe . autogen
.\diff_rdx9_formats.exe . reverse
.\diff_rdx9_formats.exe . all
if (Test-Path .\rogl_texture_smoke.exe) { .\rogl_texture_smoke.exe --retail-cg }
```

Repeat with local RenderSystem and Render3DCore and neither renamed dependency. The two texture runs are
separate processes because the first texture caches device capabilities. Format support is
also cached across display initializations: run each format order in a fresh process. Copy
`RenderDirectX9_7c.map` from the **same link** as the local DLL for the private entry points.
Upload and readback use the system x86 `d3dx9_42.dll`. The optional `--retail-cg` switch
selects the original Cg loader for comparison, not a second game backend.

For hardware checks, use another fixture with **no** renamed originals. Run
`graphics_plugins.exe`, `rdx9_texture_smoke.exe` and `rogl_texture_smoke.exe` on an interactive Windows desktop.
The registry check creates and releases all three displays, checks virtual base
casts, verifies 155 DX9 slots and 161 each for StdOpenGL and XTermOpenGL, looks
up six resource factories and creates a haze material. The DX9 hardware probe uses a hidden D3D9 HAL device. It checks mip
levels and cube faces before and after cloning, device binding, back-buffer orientation,
DXT compression down to 1x1 and the final device reference count.
The [GL probe](RenderOpenGL.md#win32-cutover) uses real WGL contexts and the stock
plugin registry. Keep forwarding DLLs out of the [game fixture](agents/cutover.md#repeatable-game-checks).

## Win32 dispatch results

The final 61388 pass used 94 separate processes, including all `diff_rs_*` probes,
Render2DCore, the affected Core, Foundation, Extension, DX9 and Water callers,
registry controls and hardware smoke. All returned zero. Use matching Release
maps; run `diff_rs_u11 .` and `diff_rs_u11 . live` in separate processes.
The latter loads the rebuilt DLL first. Run `diff_r3d_u5b_final .` with the full
preload set as well as each ordinary RenderSystem fixture.

The historical PE scan covered 339 exported tables (6,127 slots). It reports 49
differences because the unloaded image does not contain all final pointers. The
live checks cover the 24 RenderSystem tables (298 slots) and 25 Core tables
(403 slots) after initialization. They check ownership, imported targets, folded
export aliases and RTTI; private destructors also need lifetime tests. Do not
count the optional `--local-names --rtti` report as green: it additionally sees
compiler aliases, import jumps, external class definitions and runtime-only tables.
See [Core](Render3DCore.md#win32-dispatch-audit), [Water](WaterSystem.md#win32-factory-and-reflection-checks)
and [RenderSystem](RenderSystem.md#win32-local-table-audit).

Elevated Railroad exercised OpenGL, RenderSystem, Render2DCore, Render3DCore,
Foundation and Water together without renamed originals. Extension was staged
but not observed loaded. Render2DCore's synthetic sprite files all took the same
failure path on both sides; that probe does not establish successful asset loading.

## Render3DFoundation

1,084/1,084 exports local. `InfluenceBone` and `InfluenceMesh` cover hierarchy creation, attachment,
hardware matrices, software vertex updates and per-array frame caching. Frame zero bypasses
the cache. The six-slot mesh table and the four `InfluenceDefinition` lifetime operations are
local. Retail copy construction can share owning arrays; it is not a deep clone. Preserve
the difference between copying, assignment and `InitInstance` when adding callers.

`ShadowVolumeGeom` handles face normals, visibility, extension vectors, edge construction
and degenerate extrusion triangles, including remaps and temporary-array ownership. Invalid
negative edge indices are skipped rather than read before the array. The remaining probes cover
geometry files and configuration, animation timing at both x87 precisions, bone loading,
volume generation, shadow passes, projectors, LOD, movie textures and tiled playback.
Shadow scissoring preserves the x87 FOV through `FPTAN`. NullRender and callback tests
are not real hardware shadow or codec tests.

Intentional safety differences: reject out-of-range frame writes and malformed UV or
influence reads; use the free shader row for four weights instead of overrunning the store;
return null on shader creation failure. The ownerless movie overload retains its new
resource before locking. Otherwise both retail and local resource managers dereference
a missing database at zero references. The player returns to its initial reference count
on close. Copying owning geometry, material and animation arrays remains shallow.

## Render3DExtension

186/186 exports local. `FlyThrough` supports named file resolution, config and spline I/O,
copying, looping and stepping. Tests compare file bytes, partial writes and failures as
well as position and quaternion bits. `AddPoint` and `ResetPointArrays` return immediately
in the original. `TestRender` attaches a red path and blue aim for each track. `SetSpeed(value, -1)`
updates the active speed without the subsequent retail write through `paths[-1]`.
Other tests exercise decal clipping, cache order, both haze materials and their render
passes. An empty haze track preserves its scale instead of copying uninitialized stack data.
The entry point registers `haze`, not `onetexhaze`. Elevated Railroad did not load this DLL.

## RenderDirectX9

41/41 exports local. Descriptor and texture lifetimes, the 21-slot texture table, device
capability cache, format selection, sampler state, registration, mip transfers, cloning and
ARGB/DXT readback are local. The Win32 `GetMipLevelSize` import uses an explicit result pointer.
The private display now probes device caps, answers extension queries, picks native or
fallback formats, runs Begin/EndFrame and handles lost devices, reset and texture-buffer
recreation. The reset tests compare resource and effect callbacks, draw/present failures
and COM order against retail. They do not prove a live adapter reset. The local display
creates the window device, negotiates modes, submits static and dynamic geometry and
restores cached state. Save the view matrix at +0x1098 before offscreen rendering:
without it, only vegetation appeared over the loading picture. The smallest compressed
mips read only the source extent even when the destination occupies a full 4x4 block.

## Win32 comparison, 2026-12-31

The 35 differential invocations passed with each dependency set. Both vtable checks
matched all 66 exported tables (1,149 slots). The optional RTTI scan still reports
seven table locations. DX9 constructs its primary display table at runtime. The five
buffer manager entries (4, 14, 15, 18, 20) jump through local thunks to the same named
RenderSystem imports as retail. The other five tables are in the owner DLLs:
RenderSystem's `Texture` and Render3DCore's `ProjectorCache`, `AlphaBlendCache`,
`ParticleVisibleBoundingBox` and `RenderSpline`. Their slot counts and targets match
across module boundaries. Do not treat the
static RTTI scan as clean, or as proof of all dynamic dispatch.

In the [isolated lab](agents/cutover.md#repeatable-game-checks), `dx9-jet31-04` and
`dx9-jet31-05` differed only in `RenderDirectX9_7c.dll`. Both used the rebuilt
Foundation, RenderSystem, Render3DCore and WaterSystem. Compare the stationary
1280x800 client area before moving. Mean absolute differences per RGB channel on
fixed regions, in 8-bit levels:

| Region | x, y, width, height | Mean | Maximum |
|---|---|---:|---:|
| Depot ground | 944, 482, 114, 88 | 0.0192 | 2 |
| Building | 905, 355, 210, 157 | 0.0113 | 2 |
| Track | 451, 374, 130, 263 | 0.0190 | 2 |
| Train | 632, 416, 179, 187 | 0.0173 | 2 |

Foliage moves even with the train stopped. Keep it out of the static score: the
tree region (290, 290, 100, 219) differed by 6.08 on average. Simulation time and
background loading were not synchronized. Compare foliage over sequences, not one
pixel pair. These samples do not imply whole-scene parity.

## DX9 quality settings (61388)

The launcher and Driver use different files. In the 88-byte version 4 `Trainz.cfg`
at the game root, Shadows is a 32-bit value at file offset `0x24` and MSAA at
`0x4c`. `Launcher.exe` offers **2 and 4** (`0x48bdf2`); it reads the controls at
`0x49021b` and `0x490293`, writes the fields at `0x4a115a` and `0x4a0f20`,
and emits `-multiSample=N` and, for unchecked Shadows, `-DisableStencil`
(`0x4a0a40`). The version 4 reader in `bin/trainz.exe` accepts 2 or 4 and replaces
other saved sample counts with 4 (`0x514136–0x514169`).

The [lab](agents/cutover.md#repeatable-game-checks) starts the game directly. Its
unmodified DX9 run selected 4 samples and 8 stencil bits, **not** the copy's saved
2 and Shadows off. To exercise other modes we used the launcher's switches in the
copy's `UserData/trainzoptions.txt` between runs, not edits to the binary file or
registry. The windowed HAL offered 0, 2, 4 and 8 samples for the selected color
and depth formats. Read the live display's cached device parameters at `+0x1998`
and stencil bits at `+0x4c`; do not infer them from the request or the menu's
current AA toggle.

Stationary Elevated Railroad, 1280x800. Each `dx9-jet31-` pair changed only the DX9
DLL. The last columns are the **largest regional mean** and **largest single-channel
error** over the four fixed rectangles above, in 8-bit levels. Exclude run 08:
the QuickDrive dialog still covered the track. Use 13 for that control.

| Samples | Stencil bits | Texture detail at load | Local / retail | Mean | Peak |
|---:|---:|---|---|---:|---:|
| 0 | 8 | High | 09 / 10 | 0.00056 | 2 |
| 2 | 8 | High | 07 / 13 | 0.00342 | 2 |
| 4 | 8 | High | 06 / 16 | 0.03196 | 3 |
| 8 | 8 | High | 11 / 12 | 0.00239 | 3 |
| 2 | 0 | High | 14 / 15 | 0.00027 | 2 |
| 4 | 8 | Low | 17 / 18 | 0.00023 | 1 |

At 2 samples disabling stencil changed the train region by 0.601 levels locally
and 0.598 with retail DX9. The peak change was 41 on both. These comparisons
hold the rebuilt RenderSystem, Render3DCore, Foundation and WaterSystem constant.

Driver → Options → Video Settings writes `UserData/settings/globalmodule.txt`,
group `<kuid:30501:1021>`. The two texture keys are easy to confuse:

- **Texture Detail** (`texture-detail` = 0 / 0.5 / 1) set the live streaming limit
  to 512 / 1024 / 2048 for Low / Normal / High. `TextureResource::Load` compares
  area with the squared limit before skipping mip levels. Changing the limit did
  not change any pixels in the four paused depot regions (17, Low → Normal → High).
  In a Low startup the menu still reported 2048; Driver reported 512 on both DLLs.
- **Anisotropy** (`texture-quality` = 1 / 4 / 5 for 1× / 8× / 16×) visibly separated
  the rails on the elevated track. At (30, 283, 138, 117) switching 1× → 16×
  changed the mean by 13.906 levels in 17. Returning to 1× reproduced the original
  patch exactly. At 16×, 17 vs 16 differed by 0.00091 on average.

Also exercised scenery Low / Normal / High, tree Low / High / Ultra and clear-weather
fog 0.2 / 1. For 5000 → 1000 → 5000 m, **wait for streaming even on pause**.
In 17, buildings and trackside detail still changed between samples 40 and 53
seconds after the first 1000 m frame. Compare the later frames at 65 and 77 s:
the left housing block, distant track, mill and terminal patches were then
unchanged. Repeat the check on returning to 5000 m. Do not score missing terrain
immediately after applying a setting or expect all distant assets and animated
trees to match between processes.

Separate fixture issue: `diff_rs_u6` passed 50 scenarios with 400 texture inputs
in the RenderSystem fixture without `plugins.ini`. Adding just the retail plugin
file enabled an LZSS save of a generated 2x8, depth-6 texture. The process exited
with `0xc0000374` after the save on both the previous and current RenderSystem
builds, with identical logs up to failure. The passing run does not cover that
compression path. None of the Driver checks saved a route or session.

## RenderOpenGL

51/51 exports local. The [OpenGL checks](RenderOpenGL.md#win32-status-2026-12-30)
cover CgFX, multi-texture and multi-stream drawing, light transforms, and switching
between the window and offscreen water targets. The [water draw ABI](WaterSystem.md#2026-12-30-water-draw-abi)
affected both backends in the OpenGL comparison. After fixing [water chunk matrices](WaterSystem.md#2026-12-30-chunk-matrix-dispatch),
both renderers completed Elevated Railroad. The [depot ground patch](RenderOpenGL.md#terrain-and-material-passes)
is textured again. Distant scenery and lighting still need closer comparison.
