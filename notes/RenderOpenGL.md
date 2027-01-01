# RenderOpenGL_7c

Port plan and milestones: `notes/RenderOpenGL_plan.md`.

OpenGL backend of the Jet renderer. Retail module: 274432 bytes, **51 exports**,
**944 functions / 139 KB of code**, 345 imports. It consumes 178
`RenderSystem_7c` exports, 60 `KernelStandard_7c` and 10 `Kernel_7c`; Cg comes
from `cg.dll` / `cgGL.dll`.

Reference decomp (944/944 functions, 0 failures):
`D:\trainz12-decomp\decomp\RenderOpenGL_7c.dll.c`.
Function/vtable inventory:
`D:\trainz12-decomp\out\RenderOpenGL_7c.dll.functions.tsv`,
`vtnames_RenderOpenGL_7c.dll.tsv`.

## Classes

- `DisplayOpenGL` (13 functions) and `DisplayOpenGLXTerm` (146): the standard
  WGL display and the alternative rejected on Win32. `DisplayTextureOpenGL` is 30 functions; the base
  `DisplayTexture` is 0x38 bytes and the OpenGL fields start at +0x38
  (`GLuint` at +0x38, DFormatId at +0x5c, flags at +0x60/+0x61/+0x68).
  `GetDisplay` reads base +0x0c; `GetWinInterface` reads `display + 0xf00`.
- `DisplayInterfaceOpenGL` (4), `DisplayInterfaceWGL` (22),
  `NonRenderContextWGL` (4), `ContextDescriptorOpenGL(WGL)` and
  `DisplayDescriptorOpenGL` (size 0x20, context pointer at +0x1c).
- Registered vertex buffers: ARB and NoHardware (software).
- Shaders/combiner: `VertexProgramOpenGLARB/NV/Plugin` (34/34/7),
  `TextureCombinerOpenGLNV/NVfp/ATI/ARB/Plugin` (21/9/14/8/8),
  `CGShaderLoaderOpenGL`, `CGShaderTechniqueOpenGL`,
  `CGShaderConstantOpenGL`.
- `JetGetPluginsRenderOpenGL` registers two displays, two buffer managers, two
  vertex programs and four texture combiners.

## Win32 cutover

The build 61388 display tables at RVAs `0x2d09c` and `0x2d354` each contain 161
methods. `graphics_plugins` checks both runtime tables and both reference bases
against the retail and standalone fixtures. XTerm has no WGL interface; the
standard display owns the window context. Feature selection follows the 33
records at `0x39d10`, not just the presence of a driver function pointer.

`rogl_texture_smoke` exercises the plugin registry, ARB and client memory buffers,
nonzero index offsets, XTerm emission, projection and clip planes, readback,
DXT1/3/5 compression, PBuffers and a shared context handed between threads.
It exercises program translation separately from hardware activation. The local
and retail Cg controls use separate processes. The complete display test does
not require `RenderOpenGL_7c_orig.dll`.

Three isolated OpenGL Elevated Railroad sessions reached Driver, switched to cab
and chase, accelerated to 12 km/h, stopped, and exited without saving. The last
session used the corrected live RenderSystem tables, stopped at 28 m, recorded
60 distinct moving client frames and 4,888 PresentMon events. PresentMon labels
these DXGI; the loaded backend was verified by module name and hash. Trainz and
TADDaemon exited with code 0 each time.

The two exported tables match. The optional hidden RTTI sweep still flags 12
tables, including runtime displays, compatibility loader classes and equivalent
import jumps. This is not a one-to-one reconstruction of the retail loader:
incompatible third-party `GLLib` replacements fall back to system OpenGL32.
Exclusive fullscreen, induced device loss, legacy vendor hardware and image
parity across graphics settings are not covered by this pass.

## Win32 status (2026-12-30)

The local backend showed the textured main menu in the build 61388 fixture, both before
and after the texture changes below. With local Render3DCore and WaterSystem, changing
from retail to local RenderSystem did not reproduce the earlier white menu. These runs
used corrected TNI. The loaded module was RenderOpenGL, even though PresentMon reported
DXGI. Trainz and TADDaemon exited with code 0. The earlier white menu has not been
attributed to a specific change.

`rogl_texture_smoke` checks actual uploads and RGB readback in a WGL context: 320 2D
pixels, 1,920 cube pixels and 24 1D pixels, with no mismatches or GL errors. The bind
target at +0x58 is distinct from a cube image face. The tests include mip/face limits,
partial updates and both Bind slots. The DLL no longer installs a diagnostic exception
handler or writes draw traces and texture dumps to fixed paths.

The driver keeps a 65,535-index buffer returned by manager slot 6 (`trainz+0x5765d0`).
It calls `ReleaseReference` unconditionally at `trainz+0x576884`. Returning null passed
the menu check but crashed on exit from Driver. Slots 5/6 now allocate vertex/index
buffers; the WGL test checks an indexed draw through display offset `0xe8`, the upload
offset, reuse and final release.

The effect factory at display offset `0x154` uses the shipped Cg runtime. Command 513
calls loader slot 1; the old loader always rejected it. The loader owns one effect and
shares a context. Jet calls `Release` for cached objects and slot 3 for the effect;
this is not the deleting destructor. Constants use slots 7/8 for column/row matrices,
9 for a single array element and 10 for the row-major array. The bundled `cg.dll`
advances the input by the destination offset for the array operation. `rogl_texture_smoke`
and its `--retail-cg` control check a small independent effect, names, cache hits, matrix
values and actual blend state transitions with both versions of RenderSystem.

**Elevated Railroad:** with local RenderSystem, Render3DCore, WaterSystem and OpenGL,
the train moved, stopped and exited without saving. No renamed originals were present.
The first buffer fix alone left a rejected command 513 and 16,596 unknown vertex-format
reports. Both were absent with CgFX. The first CgFX run used for comparison
reached 12 km/h and stopped at 33 m.

**Visual parity is still open.** The original control showed textured ground, trees
and train, then faulted inside `atioglxx.dll`. A second dump with local GL exposed
the same malformed [water quad call](WaterSystem.md#2026-12-30-water-draw-abi) on
both stacks. After correcting that call, the scene loaded but flickered grey while
the HUD stayed visible. The previously missing render-target switch let water
passes clear and redraw the main surface.

The WGL test now uses `+0x10c` to get built-in vertex types, a two-stage PCTT fan
and indexed draw, normalized GeoStT1 attributes, SPCT streams with a zero dirty
flag, and a repeated pass. `+0xf4` takes the index count **before** the dirty flag.
The client UV selector is independent of the active texture. Stages are compiled
into display lists and restore the active texture after playback. Light updates
temporarily load the view matrix and `+0x94` restores the model-view matrix.

At `+0x1d0`, switch the WGL drawable and the Jet state at `+0x54` together.
Dedicated buffers share texture names, not array, matrix or light state.
The hardware test clears two 8x8 targets and reads all pixels back after returning
to the window. It also checks the window pixel, subsequent reuse, the four low
colour-mask bits and independent depth write/test. This does not cover every
shared-context configuration, depth texture, fullscreen mode or device loss.

The first PBuffer drive reached the exit dialog but failed on teardown. A target
can have a Jet context without ever becoming active. Its arrays are still null;
retail checks each before `Alloc::Delete` (`+0xe5a0`). The WGL test now destroys
an unused target and checks texture deletion and the original current context.

The corrected Win32 Release run reached 13 km/h and stopped at 33 m. Trainz and
TADDaemon exited with code 0; no matching exception or unknown graphics commands.
The grey overlay did not recur in the six QuickDrive samples or in motion. The
train roof, trees and depot were visible, but that build still had white ground.

At that milestone both exported tables passed the name check, but the optional
RTTI sweep flagged 57/65 tables. See [current results](#win32-cutover).

### Terrain and material passes

The 61388 blend switch (`+0x9080`) only enables or disables blending. Materials
can set factors **before** enabling it. Setting a standard alpha pair again on
enable discarded that choice. The two tables at `+0x38a18` and `+0x38a3c`
both map index 7 to zero. Cull mode (`+0x8fc0`) changes winding without also
switching the culled face. Offset selectors 0/1/2 mean point/line/fill, 5 all.
Wireframe (`+0x18c` in the display table) changes both faces.

The WGL test draws zero-alpha red additively over blue and checks for magenta,
then verifies opposite winding rejects the next draw. It checks copied mip
levels and cube faces, independent writes, and both transparent and opaque
texels after copying a DXT1 block and destroying the source. All four
RenderSystem/Cg combinations passed. Both vtable reports match the earlier runs.

**Elevated Railroad, Win32 Release.** With the [water matrix fix](WaterSystem.md#2026-12-30-chunk-matrix-dispatch),
the two final runs used identical local RenderSystem, Render3DCore and WaterSystem
DLLs. Only RenderOpenGL differed. Compare the stationary Driver camera after
streaming, not the first QuickDrive frame: terrain and distant meshes can still
be loading. On the 1280x800 client, the depot ground patch `[944,1058) x [482,570)`
went from 74.68% near-white pixels (all RGB channels at least 225) to 0%, as in
retail. Mean absolute channel error against the same retail patch dropped from
127.11 to 2.79 on the 0–255 scale. This measures the combined changes, not a
single isolated fix. The horizon `[555,1094) x [120,208)` still differed by 6.92;
the runs were not frame-locked. Check distant scenery, filtering and fog separately.

Two 60-frame bursts yielded 60 distinct client images each, at 28.38 samples/s
stationary and 27.58 in motion. Inspection of the largest three-frame changes
showed moving track detail, not the grey overlay or white tiles. Gaps reached
97 ms; these are compositor samples, not game FPS or proof of flicker-free output.
The local train reached 14 km/h and stopped at 34 m. Both runs exited without
saving, with Trainz and TADDaemon at 0 and no game exception.

## Earlier display reconstruction

The module still builds as a standalone 51/51 export drop-in and the local display opens in the
game. This pass replaced the hand-built slot table with the module's own 152-slot `Display` table
from `RenderSystem_7c.dll`, then filled the renderer slots by byte offset:

- `0x00` init, `0x04` the local render-kernel's pre-open probe, `0x18` name, `0x1c` extension
  support, `0x28` max anisotropy, `0x30` shutdown, `0x34` open;
- `0x50`/`0x54`/`0x58`/`0x5c`/`0x68`/`0x6c`/`0x70` matrix stack and projection;
- `0x80` texel offset, `0x98` texture factory, `0xa0` active texture unit;
- `0xd0` clear, `0xd4`/`0xd8` colour/depth readback, `0xe4`/`0xec`/`0xf0`/`0xf4` draws;
- `0x104`/`0x108` static vertex/index buffers, `0x150` descriptor;
- `0x180`..`0x240` the whole render-state block: viewport/scissor, clear values and masks,
  depth/stencil/cull/blend/alpha, fog, materials, lights, polygon offset, texture modes and
  texgen, plus `0x244`..`0x25c` pre-open, video-format reset/select and finish;
- `0x260`..`0x280` the XTerm extension slots.

The display object uses the retail layout: PluginInstance at `+0xf98` (base) / `+0xfa0`
(XTerm), factory at `+4`, ReferenceCount at `+0xfa0` / `+0xfa4`, descriptor at `+0xf78`.
Draws use client vertex arrays built from `VertexType` items (position/normal/colour/fog and
`Texture0..7`), with single-stream and multi-stream entry lists; static buffers keep CPU data and
the buffer manager uploads/copies through the RenderSystem geometry slots.

Two RenderSystem cutovers were needed and are in the tree:

- the exported `Display::CreateTexture` now dispatches to vtable slot `0x98` instead of the null
  factory (`RsDisplayCreateTexture` in `DisplayState.cpp`);
- `RenderKernel::LoadRenderSystem` probes vtable slot `0x04`; the display answers true, so the
  kernel proceeds to `Init`/`Open`.

Verification in this pass:

- Win32 Release builds, `51/51` exports, no `_orig` import or forwarder.
- The game reaches the JET window, `Init -> PreOpen -> Finish -> Open`, frames are presented.
- In this earlier run the window stayed white. Draws executed (static/dynamic batches with valid
  vertex types, positions, colours and indices), but **no `Display::CreateTexture` call is made**,
  so every UI quad samples an unbound texture and the menu is white. Railyard was not verified
  with this module.
- The WGL context is created in `PreOpen` on the main JET window (after the windowed host it
  landed on a second, invisible JET window); `EndFrame` always swaps and makes the context current.
- `Texture::Bind` now goes through `GetDisplayTexture()`; this is the correct lazy-load path, but
  the UI still does not reach it. A committed run with the retail `RenderOpenGL_7c.dll` next to the
  rebuilt RenderSystem showed the full menu and Railyard 3D scene; those screenshots belong to the
  retail renderer, not to this module.
- Remaining: find which Render2D/TextureManager path bypasses `Display::CreateTexture`, then Cg,
  vertex programs, texture combiners and a route/driving session. The lab install was restored to
  the retail `RenderOpenGL_7c.dll`.


## Original port order

1. `DisplayDescriptorOpenGL`, `ContextDescriptorOpenGL(WGL)` — done.
2. `DisplayInterfaceOpenGL/WGL` + `NonRenderContextWGL` (WGL context and GL
   function table). This must come before the texture class: the retail
   `DisplayTextureOpenGL::Create` calls module-level GL pointers
   (`DAT_1003c100` etc.), which `DisplayLibraryOpenGL` fills in. Our copy needs
   its own table.
3. `DisplayTextureOpenGL` (GL texture object, format table, static bound
   list).
4. `DisplayOpenGL` then `DisplayOpenGLXTerm` (the 146-slot windowed backend).
5. Vertex buffers, then vertex programs/combiners/Cg.

The retail `DisplayTextureOpenGL::Create` is 1174 bytes and needs the GL
function table from the interface, so unit 3 cannot be tested in isolation
before unit 2 exists; keep the proxy until then.

## Earlier in-game window facts

The live `JET` window is 1029x663 (client 1024x640) at the default launch,
with hidden `NVOpenGLPbuffer` helper windows. `-Width=1280 -Height=800` did
not change the client size. The white menu area is not `ClearLayer` or
`Canvas` (neither is called); `LayerManager::Render` runs with 2-4 layers,
including retail `IView3D`. The next useful trace is the GL call stream from
`IView3D`/`DisplayOpenGLXTerm`.

## JFP5

The [isolated game comparison](jfp/Game.md) uses the loaded OpenGL DLL,
not the DXGI presentation label. Compare the same camera **after**
streaming. The [slow modulation](jfp/Game.md#slow-water-modulation-d061)
appears with stock and rebuilt graphics; do not confuse it with the older
whole-scene grey overlay. The game's actual sample and stencil counts
remain unobserved, distinct from hidden context checks.
