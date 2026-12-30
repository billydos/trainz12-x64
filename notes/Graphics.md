# Partial graphics modules (build 61388)

Win32 Release, 2026-12-30. Four of eight graphics modules remain partial. The [progress
table](../README.md) measures original function sizes behind local exports, not the percentage
of a route or renderer that works. In particular, DX9's one remaining export registers the
backend and reaches most of its private code.

## Win32 fixture

Generate one TSV per original DLL with `python tools/dump_exports.py <dll> <out.tsv> <undname.exe>`.
Use the same [build configuration](../README.md) as the other Jet targets. Build the three
DLLs and their tests by name; no game installation changes are required.

For comparison, copy the fresh DLL and EXE into an isolated fixture with the matching
`<module>_orig.dll` and its dependencies. Run from that directory:

```powershell
.\diff_r3df_bone.exe . 500
.\diff_r3df_mesh.exe . 500
.\diff_r3df_shadow.exe . 200
.\diff_r3de_fly.exe .
.\diff_rdx9_texture.exe .
.\diff_rdx9_texture.exe . autogen
.\diff_rdx9_readback.exe .
```

Repeat with local RenderSystem and no `RenderSystem_7c_orig.dll`. The two texture runs are
separate processes because the first texture caches device capabilities. The upload and
readback paths use the system x86 `d3dx9_42.dll`. Keep the original display used for format
conversion in the differential fixture only.

For hardware checks, use another fixture with **no** renamed originals. Run
`rdx9_texture_smoke.exe` and `rogl_texture_smoke.exe` on an interactive Windows desktop.
The former links the rebuilt DX9 DLL, creates a hidden D3D9 HAL device and supplies display
callbacks for native format, anisotropy and texture creation. It checks pixels at two mip
levels of a 2D texture and all six cube faces before and after cloning, verifies device
binding and checks the final device reference count. It does **not** call the plugin export.
The latter exercises the OpenGL texture sources in a WGL context. Do not copy forwarding DLLs
to the [game fixture](agents/cutover.md#repeatable-game-checks).

## Render3DFoundation

74/1,084 exports local. `InfluenceBone` and `InfluenceMesh` cover hierarchy creation, attachment,
hardware matrices, software vertex updates and per-array frame caching. Frame zero bypasses
the cache. The six-slot mesh table and the four `InfluenceDefinition` lifetime operations are
local. Retail copy construction can share owning arrays; it is not a deep clone. Preserve
the difference between copying, assignment and `InitInstance` when adding callers.

`ShadowVolumeGeom` handles face normals, visibility, extension vectors, edge construction
and degenerate extrusion triangles, including remaps and temporary-array ownership. Invalid
negative edge indices are skipped rather than read before the array. Tests use NullRender;
this is not evidence that in-game shadows match. Next: geometry initialization, volume
generation and hardware/software shadow callers. The remaining mesh and animation classes
are not covered by the influence tests.

## Render3DExtension

21/186 exports local. `FlyThrough` supports named file resolution, config and spline I/O,
copying, looping and stepping. Tests compare file bytes, partial writes and failures as
well as position and quaternion bits. `AddPoint` and `ResetPointArrays` return immediately
in the original. `TestRender` and `SetSpeed` are still forwarded; investigate the retail
negative-index write before replacing the latter. Decal and haze classes remain separate work.

## RenderDirectX9

40/41 exports local. Descriptor and texture lifetimes, the 21-slot texture table, device
capability cache, format selection, sampler state, registration, mip transfers, cloning and
ARGB/DXT readback are local. The Win32 `GetMipLevelSize` import uses an explicit result pointer.
The tests cover COM event order and failures, not all adapters, loss/reset or render targets.
The remaining `JetGetPluginsRenderDirectX9` forwarder must stay out of the game until the
private display and its factories are local. No DX9 game run here used this partial DLL.

## RenderOpenGL

51/51 exports local, but private backend work remains. The [current OpenGL results](RenderOpenGL.md#win32-status-2026-12-30)
separate WGL pixel checks and the textured game menu from 3D scene acceptance.
