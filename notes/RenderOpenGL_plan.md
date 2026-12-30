# RenderOpenGL_7c port plan

Retail module: 274432 bytes, **51 exports**, **944 functions / 139 KB of code**,
345 imports. It consumes 178 `RenderSystem_7c` exports, 60 `KernelStandard_7c`
and 10 `Kernel_7c`; Cg stays external (`cg.dll`, `cgGL.dll`).

Reference material:

- decomp: `D:\trainz12-decomp\decomp\RenderOpenGL_7c.dll.c` (944/944, 0 failed)
- function inventory: `D:\trainz12-decomp\out\RenderOpenGL_7c.dll.functions.tsv`
- vtables: `D:\trainz12-decomp\out\vtnames_RenderOpenGL_7c.dll.tsv`
- exports: `D:\trainz12-decomp\exports\RenderOpenGL_7c.tsv`

The game must stay launchable after every milestone. Until the final cutover
the module builds as a proxy: local classes are listed in `implemented.txt`,
everything else forwards to `RenderOpenGL_7c_orig.dll`.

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

Do not port the 537 Global helpers as a block. Each one is pulled in with its
first caller; mark it in `implemented.txt` only when that unit compiles.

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

### M2 — GL/WGL platform layer (in progress; base wrapper and GL table done 2026-11-24)

The base `DisplayInterfaceOpenGL` is local: constructor, extension-list test
(`HasExtension`/`IsExtensionSupported`) and the retail stubs. The GL table and
the WGL backend are next.

Classes: `DisplayInterfaceOpenGL` (4), `DisplayInterfaceWGL` (22),
`NonRenderContextWGL` (4), `DisplayLibraryWGL` (3),
`DisplayLibraryOpenGL` (3; `vf4` is the 9765-byte loader).

Work:

1. Define the interface layout and a local **GL function table**
   (`OpenGLFunctions`) resolved from `opengl32.dll` and
   `wglGetProcAddress`. Group it: core 1.1, multitexture, FBO/pbuffer,
   DDS/compressed, anisotropic, shader/ARB paths.
2. Port `DisplayInterfaceOpenGL` base and `DisplayInterfaceWGL` context
   creation/destruction, window/DC/RC handling, extension queries.
3. Port `NonRenderContextWGL`.
4. Port `DisplayLibraryWGL`, then the `DisplayLibraryOpenGL` loader in the same
   groups as the table. Keep the two tables in sync.
5. Test: proxy + `_orig`, create a context, open the menu, read back the GL
   strings, no leaks/crashes. Compare `glGetString`/extension lists with the
   original in one process.

Risk: `vf4` names several hundred pointers; a missing one must fail loudly at
load, not as a null call later.

### M3 — texture backend (done 2026-11-24, pending differential/game check)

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

At the end of M4 the game must render through our display in the proxy run.

### M5 — buffers, programs, combiners

- Vertex buffers: ARB (24), NV (34), SW (12), Plugin (10).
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
6. At M2/M4 add a temporary GL call trace (`glViewport`, `glClearColor`,
   `glClear`, draw counts) to compare our display with the retail one.

## Known risks

- The GL loader is the largest single function; a missed pointer is a null call
  much later. Resolve all pointers at context creation and log missing ones.
- Windowed WGL, direct and copy-backed colour targets have hardware checks.
  Exercise shared contexts, depth textures, fullscreen and loss/recreation separately.
- Static format tables must be extracted, not guessed.
- Vtable slots are `__cdecl` in this codebase; do not introduce thiscall
  adapters.
- Keep class vtables atomic: never mix a local vtable with forwarded methods of
  the same class.
- Generate `cg.lib` and `cgGL.lib` locally; do not check in game files or effects.

## Next actions

1. Compare terrain draws against the original backend at the same Elevated Railroad
   starting camera. Check the selected material, shader inputs, stage constants, sampler
   units and blend state. White tiles are still visible with verified UV and colour arrays.
2. Compare distant trees, lighting and fog independently of the train material. Use
   the [WGL checks](RenderOpenGL.md#win32-status-2026-12-30) before launching Driver.
3. Keep the menu, water passes, moving train and shutdown as separate gates.
   The window disappearing does not prove a clean exit; check the primary dump too.
