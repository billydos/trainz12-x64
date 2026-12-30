# Graphics modules (build 61388)

Win32 Release, 2026-12-31. DirectX 9, Foundation and Extension run without their
renamed originals. All three pass export/import and thunk checks. The [progress
table](../README.md) measures code ownership, not behavioral or visual parity.
OpenGL remains conservatively marked partial.

## Win32 fixture

Generate one TSV per original DLL with `python tools/dump_exports.py <dll> <out.tsv> <undname.exe>`.
Stage the shadow and haze programs with `python -I tools/extract_graphics_programs.py <game-bin> <EXPORTS>`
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
The registry check creates and releases the display, checks casts through its virtual
base, verifies all 155 slots (29 inherited), looks up six resource factories and creates
a haze material. The DX9 hardware probe uses a hidden D3D9 HAL device. It checks mip
levels and cube faces before and after cloning, device binding, back-buffer orientation,
DXT compression down to 1x1 and the final device reference count.
The GL probe checks textures, an indexed draw and CgFX in a real WGL context. Keep forwarding
DLLs out of the [game fixture](agents/cutover.md#repeatable-game-checks).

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

## RenderOpenGL

51/51 exports local. The [OpenGL checks](RenderOpenGL.md#win32-status-2026-12-30)
cover CgFX, multi-texture and multi-stream drawing, light transforms, and switching
between the window and offscreen water targets. The [water draw ABI](WaterSystem.md#2026-12-30-water-draw-abi)
affected both backends in the OpenGL comparison. After fixing [water chunk matrices](WaterSystem.md#2026-12-30-chunk-matrix-dispatch),
both renderers completed Elevated Railroad. The [depot ground patch](RenderOpenGL.md#terrain-and-material-passes)
is textured again. Distant scenery and lighting still need closer comparison.
