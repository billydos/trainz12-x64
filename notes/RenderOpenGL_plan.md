# RenderOpenGL_7c port plan

Retail module: 274432 bytes, **51 exports**, **944 functions / 139 KB of code**,
345 imports. It consumes 178 `RenderSystem_7c` exports, 60 `KernelStandard_7c`
and 10 `Kernel_7c`; Cg stays external (`cg.dll`, `cgGL.dll`).

Reference material:

- decomp: `D:\trainz12-decomp\decomp\RenderOpenGL_7c.dll.c` (944/944, 0 failed)
- function inventory: `D:\trainz12-decomp\out\RenderOpenGL_7c.dll.functions.tsv`
- vtables: `D:\trainz12-decomp\out\vtnames_RenderOpenGL_7c.dll.tsv`
- exports: `D:\trainz12-decomp\exports\RenderOpenGL_7c.tsv`

Win32 standalone cutover completed 2026-12-31. See the [runtime evidence and
limits](RenderOpenGL.md#win32-cutover). The inventory below describes the retail
image, not a requirement for identical compiler-generated class counts.

## Function budget

```
 537  80302  Global helpers (unnamed, assigned to the unit that calls them)
 146  13612  DisplayOpenGLXTerm
   3  10711  DisplayLibraryOpenGL          (vf4 = 9765-byte GL loader)
  30   7440  DisplayTextureOpenGL
  21   6898  TextureCombinerOpenGLNV
  22   3500  DisplayInterfaceWGL
  34   2509  VertexProgramOpenGLNV
  24   1791  VertexBufferManagerOpenGLARB
  34   1413  VertexProgramOpenGLARB
  13   1285  DisplayOpenGL
   6   1275  CGShaderLoaderOpenGL
   9    888  TextureCombinerOpenGLNVfp
   3    875  DisplayLibraryWGL
   4    769  NonRenderContextWGL
  14    568  CGShaderConstantOpenGL
  12    555  VertexBufferManagerOpenGLSW
   8    512  TextureCombinerOpenGLARB
  14    435  TextureCombinerOpenGLATI
  10    293  VertexBufferManagerOpenGLPlugin
   4    188  DisplayInterfaceOpenGL
   4    179  PluginFactoryOf<DisplayOpenGL, Display>
   5    129  CGShaderTechniqueOpenGL
   7    108  VertexProgramOpenGLPlugin
   8     64  TextureCombinerOpenGLPlugin
```

Helpers belong with their callers. `implemented.txt` tracks exported symbols only.

## Milestones

### M0 — module skeleton (done)

- `src/jet/graphics/RenderOpenGL_7c/`, CMake target, proxy `.def`.
- Full Ghidra decomp generated.
- Proxy + renamed original verified in game.

### M1 — descriptors (done)

- `ContextDescriptorOpenGL`, `ContextDescriptorOpenGLWGL`,
  `DisplayDescriptorOpenGL`: 16 exports in `RenderOpenGLTypes.*`.
- `Initialize` uses `opengl32!glGetString` and interface slot 0x58.
- Verified with proxy + `_orig`; menu stable.

### M2 — GL/WGL platform layer (done for system OpenGL32)

The 23-slot WGL interface owns the display context. The worker context checks
thread ownership; texture targets switch Jet state with the WGL drawable.
System GL and context-resolved extension functions replace the retail library
wrapper. Do not load incompatible third-party GL implementations into the same
context. Test creation, sharing, switching and destruction on a hidden window.

### M3 — texture backend (done)

`DisplayTextureOpenGL` (30 functions, 7440 bytes) plus its static data
(`anisotropySupport`, `canAutoMip`, `bound`, `numObjects`, format tables).

Work:

1. Extract the format/default tables from the retail image with
   `tools/extract_data.py` (same pattern as the RenderSystem tables).
2. Port constructor/copy/destructor, `GetJetFormat`, `GetAPITexture`,
   `GetDisplay`, `GetWinInterface`.
3. Port `Create` (1174 bytes), `Load`, `SubLoad`, `SubloadFromFrame`,
   `GetBitmap`, `CheckFormat`, `Bind`, `BindTexture`, `SetBasicState`,
   `UnbindRenderTexture`, `CopyMipToMip`, `CopySamplerAttributesFrom`,
   `RefreshFromChangedSettings`, `CreateRenderContext`, `CreateInstance`,
   `Destroy`, `GetDataLost`.
4. Verify against the existing texture probes (`u6*`) and in game with the
   proxy: menu, route load, textures visible.

### M4 — display

`DisplayOpenGL` (13 functions) then `DisplayOpenGLXTerm` (146 functions,
13612 bytes).

Work order inside XTerm, by slot role:

1. constructor/destructor/shutdown and plugin-instance glue;
2. mode/format enumeration (`vf2`, `vf3`, `vf8`, `vf9`, `vf14`..);
3. state setters/getters (blend, depth, cull, fog, stencil, viewport,
   scissor, 2D/3D view);
4. `Clear`, render-target/pbuffer, swap, window resize;
5. draw paths (`Draw`, `DrawUser`, declarations, vertex streams);
6. extension/query virtuals.

The standard display passed Driver. XTerm is a negative Win32 platform probe.

### M5 — buffers, programs, combiners

- Vertex buffers: ARB and software, matching the two registered 61388 factories.
- Vertex programs: ARB (34), NV (34), Plugin (7).
- Texture combiners: NV (21), NVfp (9), ATI (14), ARB (8), Plugin (8).

Each family is a self-contained vtable. Port one family at a time, switch its
whole vtable, test, then move on. These paths are visible in the material and
geometry probes (`u5`, `u7`, `u8`, `u9`).

### M6 — Cg

`CGShaderLoaderOpenGL` (6), `CGShaderTechniqueOpenGL` (5 plus deleting destructor)
and `CGShaderConstantOpenGL` (14) are local. Link the Win32 import libraries for
the bundled `cg.dll` and `cgGL.dll`. The paired effect test and Elevated Railroad
exercise the loader. See [remaining scene differences](RenderOpenGL.md#win32-status-2026-12-30).

### M7 — plugin entry and standalone cutover

The plugin and all 51 exports are local. The isolated Driver run with no `_orig`
DLLs in `bin` passed shutdown, **not** visual parity. Do not equate these gates.
Keep the retail control separate and do not resolve retail entry points in the DLL.

## Verification per milestone

1. Build the affected DLLs and direct callers; verify name/ordinal matches with `check_exports.py`.
2. `check_thunks.py` on the module: no accidental `_orig` re-exports.
3. `compare_vtables.py` for every switched class vtable.
4. Use the [isolated lab](agents/cutover.md#repeatable-game-checks), no renamed
   originals: menu, route load, TADDaemon, clean exit and frames compared with retail.
5. Texture/geometry/material probes: `u6*`, `u7`, `u8`, `u9` where applicable.
6. Exercise the [WGL and registry probes](Graphics.md#win32-fixture) in a standalone fixture.

## Known risks

- Context-dependent pointers must be refreshed when the driver or pixel format changes.
- Keep exclusive fullscreen, device loss and legacy vendor activation separate from
  hidden-window WGL checks.
- Vtable slots are `__cdecl` in this codebase; do not introduce thiscall
  adapters.
- Keep class vtables atomic: never mix a local vtable with forwarded methods of
  the same class.
- Generate `cg.lib` and `cgGL.lib` locally; do not check in game files or effects.

## Regression gates

Keep the menu, water passes, moving train and shutdown as separate gates.
Verify both process exit codes. The [depot patch](RenderOpenGL.md#terrain-and-material-passes)
is a stationary terrain reference, not a requirement for identical moving foliage.
