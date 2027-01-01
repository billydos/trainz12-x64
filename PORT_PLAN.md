# Trainz 2012 → 64-bit: port plan

Goal: rebuild the game process (`trainz.exe` + Jet modules) and its asset database service
(`TADDaemon.exe`) from reconstructed C++ source as x64. Keep installed add-ons working
(.ja, .im/.kin, .texture, config.txt, TrainzScript .gs) and support the original Win32
Content Manager as a client. Rebuilding Content Manager itself is out of scope.

| Component | Win32 (build 61388) | x64 |
|---|---|---|
| Jet | 19 main modules replaced; [functional parity audit](notes/JFP.md) in progress | Kernel tested in isolation; full engine pending |
| [TADDaemon](notes/TADDaemon.md) | Standalone offline service; [comparison complete through FP6](#taddaemon-functional-parity) with documented exceptions | [Storage tests](notes/TADDaemon.md#u12-compatibility-and-recovery) only |
| [TrainzNativeInterface](#11-rebuild-trainznativeinterface) | After JFP6; shutdown patch is a test control | Plugin bridge planned |
| `trainz.exe` | [RPC client](src/trainz/RpcClient.cpp) tested separately; the game still uses its own client | Game port pending |
| Content Manager | Original 32-bit client | Keep the Win32 client and test it against the x64 daemon |

Method: **incremental reimplementation inside the running 32-bit game**, the way re3 (GTA III) and OpenRCT2
were done. Each reconstructed function or module replaces the original in the real game and is checked there
before the next one. Use the same Win32-first approach for the separate daemon, comparing
each process against build 61388 before moving it to x64.

## Phase 0: infrastructure
- Auto-analyse the game modules and the unmodified TADDaemon executable separately.
- Free names applied: Jet DLL exports (12k mangled C++ signatures), MSVC RTTI (4186 classes, vtables),
  `Class::Method>` log strings, imported names.
- Headless scripts so analysis is reproducible: export function lists, call graphs, per-module progress.

## Phase 1: map
- Per module: functions, classes, vtables, who calls whom, which content formats it reads.
- Inventory of the formats add-ons use and the code that parses each one.
- Progress table: functions named / typed / reimplemented / verified.

## Phase 2: replace module by module (still 32-bit, still playable)
- Order: smallest, best-named Jet modules first (Kernel, Lexer, KernelResources, Render2DCore, Input*),
  then Render*, Interface, Water, then the trainz.exe asset client and TADDaemon together,
  followed by [Jet functional parity](notes/JFP.md), [TrainzNativeInterface](#11-rebuild-trainznativeinterface), the GS compiler/VM,
  train physics and world.
- Each rebuilt Jet module is a drop-in DLL with the **same exports**, so the original exe loads it unchanged.
- trainz.exe functions are replaced in place through a loader DLL that patches calls to the new code.
- Verification per module: game starts, a fixed test route loads, the same JetLog output, the same frame
  (screenshot diff), the same GS script behaviour on a test session. Recorded traces act as an oracle.

- Granularity: stateless classes can move one at a time; stateful subsystems move as a whole module
  (see MODLOG "Replacement granularity"). Modules not seen loaded (Lexer, movie players)
  come last or not at all. RenderDirectX9 is the second renderer (plugins.ini lists it next to OpenGL;
  the launcher picks one), so it is ported too.

## Phase 3: x64
- Build both the game and TADDaemon for x64. Keep Win32 dependencies separate for retail
  tools. Verify client discovery, requests, replies and shutdown with the x64 game and
  Win32 Content Manager against the same x64 daemon. Check field widths and alignment
  on the wire and in any shared memory, not just in files.
- Fix 64-bit hazards in the source: pointer-sized fields in on-disk structs, `int`↔pointer casts,
  32-bit handles in the GS VM, inline asm/x87 maths.
  Keep Win32 as the differential oracle. Separate x86 calling-convention adapters from math that
  deliberately leaves unrounded results in `ST(0)` (`SplineSegment::GetRatio`, `Line::Distance`,
  `Final15OrientedBox.cpp`). Replace inline assembly with native C++ or intrinsics on x64. Replay
  identical inputs and check branch choices and final bounds, not just the rounded return value.
- Swap deps for x64 builds (table in MODLOG.md).
- Replace XULRunner for online pages with WebView2 behind `IWebBrowser`. Keep the game's
  [TrainzScript HTML renderer](notes/InterfaceOverview.md#two-ways-to-display-html) separate.
- The live renderer is OpenGL: port RenderOpenGL first; it is also the natural base for a modern backend.
- Then real use of the hardware: multi-threaded asset loading, bigger caches, modern renderer backend.

## Phase 4: add-on compatibility
- Load-test every asset in the user's install (count, errors, warnings) on the original and on the port,
  compare.
- A set of sessions with scripted rolling stock run on both, compared by traces.

## Future enhancement: interface scaling

Optional, not a prerequisite for x64. Keep 100% as the build 61388 reference. Prototype
[logical UI coordinates](notes/InterfaceOverview.md#where-scaling-would-fit) on Win32 first:
at 200% a 3840 × 2160 window should lay out the UI at 1920 × 1080 without reducing 3D resolution.

- Scale canvas positions and contents together. Convert pointer input for UI hit testing only.
  Check cursor hotspots, drag operations, popups, HUD, scenario HTML and Surveyor at integer
  and fractional scales, including after a resize. World picking must stay aligned with the scene.
- Then rasterize TrueType text at the target pixel density for sharper output. Check wrapping
  and clipping against existing layouts; bitmap fonts and icons need a separate quality check.

## Status (2026-12-31)
- Phase 0: done. Phase 1: trainz.exe 65.6% of functions named, 850 TrainzScript natives mapped, Jet SDK 1.0
  headers available as a naming reference.
- Phase 1, [TADDaemon U0](notes/TADDaemon.md#u0--architecture-and-reference-cases): 13,648 non-thunk functions including
  49 recovered callbacks, 148 registered commands and three stock reference cases.
  No implementation credit for analysis or the patch.
- Phase 2, TADDaemon: [U11–U13](MODLOG.md#taddaemon--u13-win32-tester-build)
  delivered a standalone Win32 service for disposable offline profiles. Both
  retail clients can use it without the original daemon. [FP0–FP6](#taddaemon-functional-parity)
  compared the replacement with stock. The game-side replacement is separate;
  see [the client boundary](#taddaemon-and-the-game-client).
- Phase 2, Kernel_7c: **done, 256/256 exports ours**, verified by differential probes and in game (Version,
  UId, FastDynamicArray, plugin system, LZSS/BlowFish, main loop, EditItem block). The game reaches the menu
  with the original Kernel_7c removed, JetLog identical to the baseline.
- Phase 2, KernelStandard_7c: 1762/1762 exports local, including `HardwareException::GetCallStack`.
  The x86 stack walk needs a replacement for x64.
- Phase 3, Kernel_7c x64: builds as x64 against a KernelStandard stand-in; the task and EditItem probes give
  the original's output and a golden codec/container test matches the 32-bit build. 8 hazards found and fixed
  or recorded (MODLOG "Kernel_7c on x64").
- Phase 3 deps: x64 builds via vcpkg (OpenAL Soft, OpenSSL 3, libjpeg-turbo, nvtt).
  See steps 6 and 7 for the browser, Cg and SpeedTree decisions.
- Phase 2, [RenderOpenGL_7c](notes/RenderOpenGL.md#win32-cutover): Win32 standalone.
  All ten factories and both display tables are local. Elevated Railroad passed
  cab/chase, motion, braking and shutdown. Graphics-settings comparisons are separate.
- Phase 2, RenderSystem_7c U16: private `DisplayNull` + 29-entry format table, bitmap
  resource/factories, shared texture data and local vtables/RTTI are implemented. With zero
  `*_orig*` files in `bin`, the game reaches the route/session page and renders its background
  and route thumbnail. Original-first tests can still activate data mirrors. The combined
  menu and shutdown checks passed on local OpenGL and retail DX9 with corrected TNI.
  The full `diff_rs_*` pass and local-first slot checks passed. A standalone
  NullRender game launch is distinct from the existing NullRender fixture.
  See [RenderSystem](notes/RenderSystem.md).
- Phase 2, Render3DCore_7c: **2500/2500 exports local**. Standalone Win32 checks exercise portal
  traversal, stencil passes, factory registration and animation programs without the original module.
  The shader text is staged once, like export metadata. [Scope and checks](notes/agents/cutover.md).
- Phase 2, [graphics](notes/Graphics.md): Foundation (1,084 exports), Extension (186)
  and DirectX 9 (41) have no remaining forwarders. The local DX9 display and Foundation
  passed Elevated Railroad driving and shutdown. Extension was exercised through the
  plugin registry and differential fixtures, not loaded by that route. This is Win32
  build 61388 evidence, not coverage of all assets or an x64 result.
- Phase 2, [interface](notes/Interface.md): Win32 standalone. InterfaceResources (169 exports)
  and InterfaceSystem (2,022) passed paired menu, QuickDrive and Elevated Railroad checks.
  The integrated Jet run also reached Driver and exited without saving. Five private tables
  have different owners; the exported table checks do not cover that difference.
- Phase 2, [debug](notes/Debug.md): both DLLs standalone. All 19 main Jet modules now own
  their exports on Win32. The DX9 run loaded DebugInterface through Render3DCore, not
  DebugSupport. Its controller and views need the dedicated fixture. See also the
  [retail diagnostic controls](notes/DebugOverview.md). This is not a native x64 build.

## Next steps
Read `MODLOG.md` first. Refresh the README with `python -I tools/progress.py --write`.
When export ownership changes, also pass `--exports DIR` with the full set of Jet export tables.
1. ~~Kernel_7c: EditItem block + Compress/Encrypt vbtables → 256/256, probe + menu check.~~ Done 2026-10-19.
2. ~~Kernel_7c x64: build the module as x64 in a standalone test harness (no game yet) to find 64-bit hazards early.~~
   Done 2026-10-19.
3. ~~KernelStandard_7c: inventory and unit order (notes in `D:\trainz12-decomp\notes\KernelStandard.md`).~~ Done
   2026-10-19: 15 units U0-U14, replaced **top-down** (the foundation of Alloc/PString/strings goes last; MODLOG).
4. ~~KernelStandard_7c: U0 (pure-forwarding proxy, menu check) + U1 Math-1.~~ Done 2026-10-19: 34 exports,
   ~43 billion bit-exact checks, 0 mismatches, menu check clean.
4b. ~~KernelStandard_7c: the other leaf units, U2 Matrix3/4 + Quaternion, U3 small PODs, U4 sync, U5 Rand/LCRand.~~
   Done 2026-10-19: 242/1762 exports ours, each unit bit-exact against the original (NaN payloads aside; MODLOG).
5. ~~Small Jet modules: KernelResources, KernelResource, Render2DCore, InputWin32, InputSystem.~~
   Done 2026-10-21: all five ours in game. KernelResources 51/51, Render2DCore 85/85 and InputWin32 (the
   game's keyboard and mouse driver) are ours and verified against the originals (MODLOG "Step 5"; InputWin32
   also with real clicks and keys in game). InputSystem 327/327 ours and verified (2026-10-21: units U1-U8 plus
   the binding scanner; the game runs without InputSystem_7c_orig.dll). KernelResource 187/187 ours and verified
   (2026-10-21; the game runs without KernelResource_7c_orig.dll). Step 5 is done.
6. ~~Decide the menu engine replacement and the Cg path.~~ Done 2026-10-21: Mozilla only serves the online
   web dialog (the add-on HTML is the game's own renderer), so WebView2 behind an IWebBrowser adapter; Cg 3.1 x64
   runtime (MODLOG "Step 6/7 decisions").
7. ~~Choose the SpeedTree architecture.~~ Decided 2026-10-21: `plugins/TNISpeedTree.dll`
   (SpeedTree 5, 524 `.srt` trees in the test profile) stays 32-bit. The
   [TNI bridge](#11-rebuild-trainznativeinterface) is planned, not implemented.
7b. ~~KernelStandard_7c units U6-U14 (needed before x64).~~ Done 2026-10-26: U6-U13 (2026-10-21..26), U14a (the string
    classes) and U14b (the foundation cut-over: Alloc, PackedHeap(MP), PoolBlockAlloc, ReferenceCount,
    PString/PStringCache, KernelStandardInit and every data export). U14b reached 1761/1762 exports;
    U16 moved `HardwareException::GetCallStack` locally, bringing the count to 1762/1762.
8. ~~Render stack, WaterSystem and both interface modules.~~ Win32 cutover complete; see the ABI audit below.
   8a. ~~RenderSystem_7c: inventory, unit order, U0 forwarding proxy in game.~~ Done 2026-10-26: 2687 exports in
       units U1-U9 (`notes/RenderSystem.md`); every other render module and trainz.exe stand on it.
   8b. ~~RenderSystem_7c U1 (value types, vertex formats) and U4 (modifiers).~~ Done 2026-10-26: U1 939 exports,
       U4 54 more (993/2687 ours); `tests/diff_rs_u1.cpp` and `tests/diff_rs_u4.cpp` 0 mismatches, menu check clean.
   8c. RenderSystem_7c U2 + U3 (shader languages, vertex programs, combiners). U2a (symbols, registers,
       instructions, preprocessor defines; 99 exports, 1092/2687) done 2026-10-26, `tests/diff_rs_u2.cpp`. U2b1
       (ExtendedGfxLanguage and the texture combiner records; 44 exports, 1136/2687) done 2026-10-26,
       `tests/diff_rs_u2b.cpp`. U2b2a (the quick parser and the pre-parser: flex skeleton, Lemon engine, internal
       code) done 2026-10-27. U2b2b1 (the texture program parser) and U2b2b2 (the vertex
       program parser, a later Lemon with 16-byte values) done 2026-10-27. U3 split into U3a1 (VertexProgram and
       TextureCombiner; 50 exports, 1186/2687, `tests/diff_rs_u3.cpp`) done 2026-10-27, U3a2 (their managers and
       resources; 35 exports, 1221/2687) done 2026-10-27, U3b1 (VertexProgramBasic; 54 exports, 1275/2687) done
       2026-10-27, and U3b2 (CGShaderLoader/Technique/Constant, GLSLShaderBase; 48 exports, 1323/2687) done
       2026-10-27. U3 is complete. Next: 8d, U5 (geometry), split into U5a (VertexType + registry,
       VertexBufferManager, StaticBuffer, RenderingCache(+Manager), chunk hints), U5b (GeometryChunk), U5c (the
       stream chunks and GeometryChunkTemplate); notes/RenderSystem.md. U5a (VertexType and its registry,
       RenderingCache(+Manager), VertexBufferManager, StaticBuffer, the chunk hints; 97 exports, 1420/2687,
       `tests/diff_rs_u5.cpp`) done 2026-10-28. U5b split: U5b1 (GeometryChunk without the interpolation; 82
       exports, 1502/2687) done 2026-10-28, U5b2 (InterpolateChunkData / InterpolateAllChunkData /
       GetAllChunkWeights / CopyChunkData; 12 exports, 1514/2687) done 2026-10-28. U5c (the stream chunks
       GeometryChunkSingle/MultiStream, the Generic* chunks and GenericReferenceArray; 144 exports, 1658/2687,
       `tests/diff_rs_u5.cpp` part "streams") done 2026-10-28: U5 is complete. GeometryChunkTemplate has no
       exports and moves to U7 with NullMaterial, its only user. U6 (textures) inventoried and split 2026-10-28
       (notes/RenderSystem.md): U6a TextureResource + Bitmap* + BinaryTextureResourceExport (the binary .texture
       reader/writer, 131 exports), U6b AsciiTextureResource (.texture.txt, 53), U6c Texture, TextureRes,
       DisplayTexture(+Null) (137), U6d TextureManager + SharedTextureCollection (61). U6a (TextureResource +
       BinaryTextureResourceExport, 118 exports, 1776/2687, `tests/diff_rs_u6.cpp` on the install's .texture files)
       done 2026-10-28; BitmapTextureResource moves to U9. U6b (AsciiTextureResource, the `.texture.txt` resource
       over bitmap resources; 52 exports, 1828/2687, `tests/diff_rs_u6b.cpp` on the install's and generated
       .texture.txt files with stand-in bitmap resources) done 2026-11-08. U6c split: U6c1 (DisplayTexture +
       DisplayTextureNull, the API texture layer; 60 exports, 1888/2687, `tests/diff_rs_u6c.cpp`) done
       2026-11-08. U6c2 (Texture; 36 exports, 1924/2687, `tests/diff_rs_u6c2.cpp`) done 2026-11-09; TextureRes
       moves to U6d, whose TextureManager lists it works in. U6d analysis started 2026-11-09 (notes/RenderSystem.md
       "U6d analysis"): split into U6d1 TextureManager + TextureRes (possibly U6d1a containers/lifetime, U6d1b
       streaming) and U6d2 SharedTextureCollection. U6d1a (TextureManager containers and lifetime,
       TextureManager.cpp, 1945/2687, test diff_rs_u6d) done 2026-11-09. U6d1b started 2026-11-11 with the
       downsize queue, resize cancellation and async enqueue (1951/2687, diff_rs_u6d). Worker startup, Update,
       TextureRes and SharedTextureCollection function exports have since been reconstructed and differentially
       tested. Their shared data exports still come from the original DLL, and the power generators call the original
       VC80 pow import. U7 is underway: MaterialSpec, material name conversions, material state accessors, and the
       instance state (Equals, InitInstance, Rename, SetTextureDefinition, VerifyDecoratedName) and the
       MaterialManager lifetime (ctor 0x10035510, dtor 0x100355b0, Init and the table Add/Remove/Find as class
       members, our own ??_7MaterialManager@Jet@@6B@ vftable) and MaterialManager::Create (0x10035670, the
       plugin-type walk) with the static SplitDecoratedMaterialName (0x10035b80) and the six MaterialConfig
       extractors (ExtractMaterialSpec/Specs, ExtractMaterial/Materials, GetMaterial, CreateNewMaterial) are
       ported and differentially tested (tests/diff_rs_u7.cpp). MaterialResource (the ctors, dtor, assignment,
       vftable, LoadTxt and CreateInstance) is ported and differentially tested too (2026-11-19), as are
       NullMaterial::CreateGeometryChunk with its GeometryChunkTemplate<PackedVertexPNT,
       GeometryChunkSingleStream> chunk and Material::SetLightingState (2026-11-19). Current
        U7 checkpoint: 2185/2687 exports; that laboratory 32-bit build reached the main menu. A fixed driving
        session still needs a separate game check. Finish the remaining U7 work with U9
        (the five foundation methods are now ported below, but the seven shared data statics still
        need migration) and the remaining units; do not treat
       forwarding as x64 completion.
    8d. RenderSystem_7c U5 (geometry), U6 (textures), U7 (materials), U8 (layers), U9 (Display, RenderKernel).
        U8's Win32 code and virtual tables are ported (2026-11-22): 121 exports added in U8,
        bringing RenderSystem to **2306/2687** (381 forwarded). `diff_rs_u8` covers layer ordering,
        lifetime/rendering, resource viewers, SceneGraph and all seven U8 virtual tables.
        Three U8 data symbols (`Layer::layerManager` and the two LayerManager profiling records) still use
        original storage until U9 so original and ported code observe the same state. The x86 virtual tables
        still use original RTTI and pure-call entries.
        Laboratory retest: reached the main menu with U8, exited with code 0, and matched the normalized
        JetLog from the previous DLL. A first attempt closed on the loading screen and crashed on exit;
        a driving session has not been tested yet.
        U9 started: 20 Display viewport, scissor, 2D projection, clear and cull exports passed `diff_rs_u9`,
        bringing RenderSystem to 2326/2687. The five deferred Display/RenderKernel material methods
        passed the extended `diff_rs_u9`, bringing the count to **2331/2687** (356 forwarded).
         A local TrainzNativeInterface compatibility patch now preserves the CRT-owned
         tree sentinel's allocator pairing. U8 and U9 both reached the offline menu and
         exited with code 0 with the patch. The laboratory binaries were restored after
         testing. Display's color write mask, depth state and alpha blending/test state
         are now ported and differentially tested: **2352/2687** exports (335 forwarded).
         This build also reached the offline menu and exited with code 0 with the TNI patch.
         Lighting, fog, ambient state and scalar packed-color conversion are now ported:
         **2379/2687** local exports. Packed-color arrays and geometry display modes
         are now ported too: **2403/2687** local exports. Polygon offset, stencil state
         and four capability getters brought the count to **2417/2687**. Another 24
         Display capability, manager, video and frame exports bring it to **2441/2687**
         (246 forwarded at that checkpoint). Projection, view-mode handling, texture
         state and render targets bring the count to **2456/2687** (231 forwarded).
         Ten RenderKernel access and ownership methods now bring the count to
          **2466/2687** (221 forwarded). The two base Display context factories passed
          `diff_rs_u9`, bringing the count to **2468/2687** (219 forwarded). Their
          vtables still come from the original DLL. The exported SharedContext
          and NonRenderContext constructors and destructors passed `diff_rs_u9`:
          **2472/2687** (215 forwarded). The DisplayContext default constructor
          and destructor passed `diff_rs_u9`: **2474/2687** (213 forwarded).
          DisplayContext copy construction and assignment, VideoMode, VideoFormat,
          and two Streamed3Vertex default constructors passed `diff_rs_u9`:
           **2490/2687** (197 forwarded). Base `Display::Init` now passes `diff_rs_u9`:
           **2491/2687** at that checkpoint. The next batch moved another 83 exports:
           `RenderKernel::Init`, screenshot scheduling and capture, vertex values,
           Display frame and buffer operations, gamma and critical callbacks.
           DisplaySelector video and format selection then moved six more exports:
           **2580/2687** are local; 107 still forward (21 functions, 11 virtual/base
           tables, and 75 other data exports). `RenderKernel::Init` still uses the
           original `LoadRenderSystem`. Move the remaining Display/RenderKernel
           lifecycle and plugin registration before switching the shared data.
           Test vtable slots and RTTI against the original, then run the module
           with the original DLL removed. Keep shared writable data in original
           storage until its readers and writers move together.
            U10–U13 brought the count to 2677/2687. U14 closed the last ten export
            forwarders: **2687/2687 local, zero forwarded**. This is not standalone
            coverage: local code still calls private helpers by RVA and uses
            original-backed vtables, RTTI and shared state. The U13 build reached the
            offline menu and exited with code 0. U14 passed differential tests but
            still needs an in-game menu and driving-session check. Removing
            `RenderSystem_7c_orig.dll` requires a separate dependency cutover.
            Standalone cutover (U15): replace private helpers and virtual dispatch,
            then move each group of shared state with its remaining readers and
            writers. Remove the original import library last. Acceptance: no import,
            delayed import, or forwarder to the original; game loads without it in
            NullRender, OpenGL and DirectX 9, then passes an offline driving session
            and clean shutdown. Build-time parser tables and vertex recipes still
            use a pristine DLL; removing that input is a separate build milestone.
    8e. Render3DCore, Render3DFoundation, Render3DExtension, RenderOpenGL and WaterSystem.
        Render3DCore: [Win32 game checks](notes/agents/cutover.md#in-game-checks-build-61388)
        passed without the renamed original on build 61388: driving and shutdown on retail DX9
        and OpenGL, plus a stationary Moscow-Ramenskoe run on DX9. Final DX9 exits used the TNI
        allocator fix. This does not qualify the replacement display backends or x64.
        WaterSystem_7c is **done**: all 490 exports are local (0 forwarders, no import or
        runtime load of `WaterSystem_7c_orig.dll`). U7b/U8 (the material base, Bump, Ocean,
        FresWave and OneTex), U9 (WaterTile/Water/WaterTiled/WaterSurface) and U10 (the three
        managers plus `JetGetPluginsWaterSystem`) landed together. The game reaches the main
        menu and Railyard with the retail DLL removed from the lab copy. See
        [WaterSystem](notes/WaterSystem.md) for the later ABI checks and the retail
        uninitialized stack component in the vertex program constants.
   8f. ~~RenderDirectX9_7c, the launcher's other renderer.~~ Win32 cutover 2026-12-31.
       Local device, display, window, shader and draw paths run without the original DLL.
       Keep the [HAL and Driver checks](notes/Graphics.md) alongside the loss/reset fixtures.
       Real adapter loss and full-screen transitions remain unverified. Win32 uses
       d3dx9_42; x64 plan: d3dx9_43.
   8g. ~~InputDirectX_7c, the DirectInput driver (joysticks, wheels, force feedback through InputSystem's
       ForceEffect). Loaded at the menu but keyboard and mouse come from InputWin32; left out of step 5.~~
       Done 2026-11-24: the whole module is ours (1/1 export, `JetGetPluginsInputDirectX`); the game reaches the
       menu and exits cleanly with the retail `InputDirectX_7c.dll` renamed, JetLog identical to the baseline.
       The driver, keyboard / mouse / joystick devices and the DirectInput force-effect class are reconstructed
       from 0x10001000..0x10005c50, including the original's kept quirks (the scan-code table's static
       initializer, the zero axis mask in device enumeration, the property 10..12 fall-through). A real
       joystick/wheel and force feedback still need a hardware check.
   8h. ~~InterfaceResources_7c, then InterfaceSystem_7c.~~ Done 2026-12-31.
       Keep the [registry, live dispatch and scroll checks](notes/Interface.md) separate from
       the static export scan. Replace the x86-only control tail adapters before a native x64 build.
   8i. ~~DebugInterface_7c and DebugSupport_7c.~~ Done 2026-12-31.
       Preserve shared data imports and the separate-process [controller tests](notes/Debug.md).
9. ~~Rebuild the [Win32 offline asset service](#taddaemon-and-the-game-client).~~ Done 2026-12-31.
   The reference was unmodified build 61388, including periodic writes and recovery.
   [U1–U6](notes/TADDaemon.md#snapshot-checks) cover streams, transport, transaction replay,
   read-only TDX, SQL dependencies, settings and asset queries. [U7–U9](notes/TADDaemon.md#private-profile-checks)
   exercise local packages, writing and recovery in isolation. Keep validator coverage and
   failure-path comparisons separate from [U10](notes/TADDaemon.md#reconstruction-units) queues.
   [U11](notes/TADDaemon.md#u10u11-evidence-and-limits) covers the standalone lab service.
   Never write to a live profile.
10. ~~Qualify periodic saves, SQLite and the standalone Win32 tester build.~~ Done 2026-12-31.
    [U12](notes/TADDaemon.md#u12-periodic-persistence) separates snapshot capture,
    durable publication and SQLite qualification. Keep the 3.7.10 control reproducible.
    [U13](#u13-standalone-release-qualification) passed on disposable offline profiles.
11. Complete [JFP0–JFP6](notes/JFP.md) before rebuilding [TrainzNativeInterface](#11-rebuild-trainznativeinterface) as a standalone
    Win32 DLL. Qualify the x64 bridge separately in Phase 3.
12. Integrate the [RPC client](src/trainz/RpcClient.cpp) into `trainz.exe` through the
    loader DLL. Continue with the GS compiler/VM, physics and world.

## TADDaemon and the game client

The rebuilt Win32 daemon serves the original `trainz.exe` and Content Manager.
`trainz_client.lib` implements request/reply matching and notifications for
separate tests. The retail game still launches the daemon and runs its own
client code. Replacing that code requires another in-game comparison.

The [English investigation report](notes/REPORT_TADDaemon_patch_EN.md) describes
0.3–1.6 s Driver pauses every 45–90 s during index writes and backup rotation. Skipping
periodic writes eliminated gaps over 600 ms in one nine-minute run, but left unsaved
metadata at risk until shutdown. The [patched original](notes/agents/cutover.md#in-game-checks-build-61388)
was a diagnostic control for earlier Jet tests, not the reference or `TADDaemonLab`.
The original [writer already runs on a worker](notes/TADDaemon.md#write-scheduling-and-contention).
Trace the index critical section and the client's receive gate before changing scheduling.

### 9. Rebuild the service before changing it

1. **Establish the reference.** Verify the [stock SHA-256](MODLOG.md#taddaemon-build-61388-inventory)
   before every reference run. Use the isolated game and fresh copies of the same offline
   profile. Record startup, client attachment, first query, normal periodic saves, explicit
   saves, last-client exit and restart. Keep the existing patched Jet runs out of this baseline.
2. **Map both ends.** Start with one asset lookup from `trainz.exe` through
   `TADRPCServerConnection` and `TADServerTransaction` and back. Capture framing, IDs,
   serialization, ordering, cancellation, errors and disconnects. Replay the same requests
   against each daemon. Repeat with retail Content Manager and with both clients attached.
3. **Restore the asset lifecycle.** Recover indexing, KUID/version selection, filters,
   dependency and obsolete-asset queries, validation and faulty flags. Compare cold and warm
   starts, package scans, local import/update/removal, cache invalidation and database repair.
   Map download and commit queues separately; use local fixtures rather than live accounts.
   Identify code shared with the game before duplicating parsers or script support.
4. **Reconstruct persistence.** Trace a game request through the daemon while a save runs.
   Identify the waiting thread and what releases it; distinguish a blocking request from
   a shared lock or a stalled request queue. Follow `AssetIndex::WriteDatabase` through
   `assets.tdx` and `cache/assets.bku`. Independently trace `assets.sql`, schema upgrades,
   transactions and dependency updates. Establish which state can be rebuilt after a crash.
5. **Win32 acceptance.** Launch the rebuilt daemon without the original executable available
   to it. Require matching client replies, visible asset states, save triggers, on-disk
   compatibility and recovery on disposable copies. Reopen rebuilt data with the stock daemon
   and vice versa. Preserve this build as the reference for intentional changes.

- **U10–U11: Win32 offline lab checks passed.** The standalone daemon served
  Trainz and retail Content Manager alone and together, in both exit orders.
  Reopen worked both ways. Keep the [fixture limits](notes/TADDaemon.md#u10u11-evidence-and-limits):
  corrected TNI for shutdown, retail TrainzUtil for command hosting and GS,
  structural resource checks only. Preserve the stock oracle and writer lock.

### 10. Fix stalls in source, then evaluate SQLite independently

**U12: isolated Win32 checks passed; not a production cutover.** Keep the
[measurement and recovery checks](notes/TADDaemon.md#u12-periodic-persistence)
below as regression criteria. The 3.7.10 control is opt-in; the default is
3.55.0. Only the storage tests have been qualified for x64. Keep the
[audit regression cases](notes/TADDaemon.md#independent-audit-fixes-and-verification)
in the disposable-profile checks.

- **Reproduce the patch in source only after step 9.** In a controlled comparison, suppress
  only the scheduled call, not explicit saves or shutdown. Check whether stalls disappear
  and measure the unsaved work. Do not ship this experiment or patch executable bytes.
- **Keep periodic persistence.** Let frame-critical requests
  proceed during writes and backup rotation. A worker holding a lock needed by readers
  would still stall the game. Keep new changes visible and pending if they arrive during
  a write. Bound the age of unsaved changes, retain failed writes for retry, and report
  explicit save or shutdown failures rather than acknowledging unwritten data.
  Compare a consistent snapshot with batched dirty-record writes where the format allows.
  Measure bytes written and backup time, not just average FPS. Never discard the last
  recoverable copy before the next one is durable.
- **Change one variable at a time.** Start with the matching [SQLite 3.7.10 source](https://sqlite.org/releaselog/3_7_10.html)
  in the isolated reference build, checking compile options, wrappers and any local changes.
  Do not reverse engineer stock SQLite internals as game code. Once the source fix is
  measured, pin a maintained SQLite 3 release and rerun with the same schema and workload.
  [File compatibility](https://sqlite.org/formatchng.html) is not a guarantee of
  identical queries, locking or recovery. Compare result ordering, dependency lookups,
  [WAL checkpoints](https://sqlite.org/wal.html), busy/error handling and stock reopen.
  Keep the upgrade independent of any `assets.tdx` format change.
- **Prove responsiveness and durability together.** On isolated copies, replay Elevated
  Railroad with stock, stock-equivalent, diagnostic and fixed builds. Compare p95, p99
  and worst frame and request times. Correlate waits with several completed periodic saves
  and backup rotations in the saving builds. Require no frame waits on
  those operations; count unrelated streaming stalls separately. Check concurrent changes,
  disk-full errors, clean exit, client loss and daemon interruption during write or rotation.
  Reopen each copy and verify the last successful save, recovery from backup and asset
  visibility in the game and retail Content Manager. Never use a real profile.

**Deferred decision, not a U12 requirement:** consider copy-on-write only after
measuring the cost of the [current batches](notes/TADDaemon.md#u12-periodic-persistence).
A future writer could pin immutable blocks and let the first edit to a pinned
block allocate a replacement. Decide separately whether lower capture latency
justifies extra ownership, address-space pressure and worst-case allocation.
Do not change the v50 file format or the recovery contract for this experiment.

### U13. Standalone release qualification

1. Keep one server implementation. Build `TADDaemon` for independent offline
   copies and `TADDaemonLab` for the guarded fixture. Require the expected
   executable name, game build 61388 and local, non-linked profile paths.
2. Verify startup without the repository, launcher environment or a fixed
   installation name. Exercise local paths with spaces and Cyrillic characters,
   missing and wrong clients, renamed executables and retained logs after PID reuse.
3. Upgrade a disposable profile from the preceding build. Reopen on independent
   copies, check the catalogue and repeat launches. Run retail Trainz, Elevated
   Railroad and Content Manager, including shared sessions. Reject mixed lab
   and release runs. Record stock TNI shutdown separately from daemon results.
4. Build the [tester ZIP](notes/TADDaemon.md#offline-service-checks) from the
   Release executable and separate Russian and English instructions. Verify
   the extracted files and run the extracted executable. This does not authorize
   production profiles or certify untested Windows locales and user content.

### TADDaemon functional parity

**Comparison complete through FP6.** The reference was the
[unmodified 61388 EXE](MODLOG.md#taddaemon-build-61388-inventory).
`3fefa7e136` was the pre-FP replacement used for the FP1 source map, not the
post-FP6 build. The [U13 game runs](MODLOG.md#taddaemon--u13-win32-tester-build)
apply only to the builds tested at U13. A separate [three-way Driver check](notes/TADDaemon.md#fp6-driver-measurements)
compares stock, the three-fix build and the extracted FP6 Release on the same
DX9 stack. It does not requalify every U13 client combination or change the
Win32 replacement percentage or the TNI plan.
The [post-FP6 RPC 23 comparison](notes/TADDaemon.md#rpc-23-and-idle-validation)
isolates background validation on loopback, separately from Driver timings.

| Stage | Work and exit evidence |
|---|---|
| FP0 — inventory (complete) | [Reproducible stock map and limitations](notes/TADDaemon.md#fp0--functional-parity-inventory): 5,691 candidates, 5,688 C bodies (489 with warnings), three instruction-flow fallbacks. Keep the project, listings and pseudocode local. |
| FP1 — correspondence (complete) | [Static register and open questions](notes/TADDaemon.md#fp1--correspondence): all 5,691 candidates, including 148 RPC handlers and every direct handler target. Reviewed C++/test links, structural roles and unresolved ownership are distinct. No behavioral match inferred. |
| FP2 — RPC (comparison complete) | [148 command contracts](tools/tad_rpc.tsv) and [evidence limits](notes/TADDaemon.md#fp2--rpc). Payloads, results, errors, state changes, logs, recipients, ordering, cancellation and disconnects compared. Both dispatch modes checked; 24 commands have stock byte captures. |
| FP3 — asset lifecycle (comparison complete) | [Transitions and remaining differences](notes/TADDaemon.md#fp3--asset-lifecycle): mounted assets, drafts, overrides, versions, dependency caches, validation, package operations and four repair levels. Compared client state with rows, files, SQL and reopen. |
| FP4 — persistence (comparison complete) | [Recovery, publication and outstanding risks](notes/TADDaemon.md#fp4--persistence). Compared warm and cold starts, candidate selection, SQL migration, package recovery, save deadlines and dirty shutdown. Tested failed writes and interrupted recovery on copies. No cross-file atomicity claim. |
| FP5 — concurrency (comparison complete) | [Lock ownership, scheduling, client and host lifetimes](notes/TADDaemon.md#fp5--concurrency). Tested overlapping requests, cancellation and shutdown during blocked work. Compared one- and two-client RPC latency separately from historical frame intervals. No general preemption or timing parity claim. |
| FP6 — independent review (comparison complete) | [Boundary regressions and final disposition](notes/TADDaemon.md#fp6--independent-review). Rechecked the FP0–FP1 map, all RPC evidence paths and each block's side effects. Of 30 baseline discrepancies, seven specific differences were corrected; 23 have bounded exceptions. Unresolved ownership and partial contracts are not parity claims. |

For regressions, use independent processes and disposable offline profiles.
Never call back into the original daemon. Replay identical requests and compare
responses **and side effects**. Keep separate counts for identified bodies,
matched logic and tested scenarios. Track deliberate changes (snapshot locking,
SQLite version, path and transport restrictions, diagnostics) against the same
contracts. Retain warm startup, an open builtin edit and validation notices
as regression cases. A decompiler success is not a match.

## 11. Rebuild TrainzNativeInterface

**Deferred until JFP6.** Replace `bin/trainznativeinterface.dll` from
source, not the plugins that use it. The [shutdown patch](MODLOG.md#trainznativeinterface-keep-the-static-sentinel-on-the-vc80-heap)
is a control, not a reconstruction. Keep pristine build 61388 as the behavior
reference and record the allocator correction as an intentional difference.

1. **Inventory.** Classify the 369 identified functions. Trace initialization,
   plugin registration, callbacks and unload from the game and its plugins.
2. **ABI.** Record all 94 exports by name and ordinal, calling conventions,
   argument and return layouts, ownership, failure results and callback lifetimes.
   Map the [37 imports used by SpeedTree](MODLOG.md#step-67-decisions-mozilla-cg-speedtree-2026-10-21)
   to live callers. Export counts alone are not coverage.
3. **Runtime.** Reconstruct allocation, strings, arrays, streams and object
   lifetimes. Compare Win32 Release operations, errors and reference counts
   against stock in isolated processes, including allocator replacement.
4. **Engine integration.** Reconstruct scene boundaries, command streams,
   view, lighting, fog, wind and game time. Compare emitted commands and
   observable state with the same camera, assets and time.
5. **Shutdown.** Keep the global tree sentinel paired with its allocating heap.
   Run `src/jet/tests/tni_allocator_probe.cpp` on stock and patched DLLs only:
   it reads fixed RVAs. For the rebuild, test allocation ownership through
   the public callbacks without assuming those addresses. Require no sentinel
   free through the replacement callback, balanced ordinary allocations and
   clean repeated load/unload.
6. **Plugin acceptance.** Load the original `TNISpeedTree.dll` on Win32.
   Verify actual plugin calls and visible `.srt` trees on a known scene,
   not just menu startup. Compare DX9 and OpenGL, including exit.
7. **Win32 cutover.** Apply the [dispatch audit](#win32-abi-audit-before-further-cutover).
   Check imports, thunks and live dispatch. With no original or patched TNI
   available, require clean menu, Driver and shared-client shutdown in both
   exit orders. Check `trainz.exe` and `TADDaemon.exe` exit codes separately.
8. **Phase 3 bridge.** Run the original x86 plugin in a Win32 helper with a
   compatible TNI endpoint. Exchange values and command streams with the x64
   game through shared memory, never process-local pointers. Compare the same
   traces and scene with Win32, including helper loss and orderly shutdown.

## Win32 ABI audit before further cutover

Run `python -I tools/compare_vtables.py <original.dll> <rebuilt.dll> 256 --local-names` as well as
the historical comparison. The opt-in check compares decorated export names at each local code
address, accepting any shared alias. The old comparison checks only local vs imported code, imported
names and table lengths. Neither mode can prove what an object dispatches after initialization.
Treat disjoint names as leads: check folded addresses, adjustor thunks and runtime-written slots.
See the [build 61388 audit](MODLOG.md#win32-dispatch-audit) for the measured baseline.

The [December 30 pass](MODLOG.md#graphics-dispatch-and-runtime-checks) covered the Water
configuration, animation, geometry and material slots, Line/Ray/LineSegment overloads,
GenericShader loaded-state and stream selection, and cylinder/tube NaN operand order.

The [Win32 graphics audit](notes/Graphics.md#win32-dispatch-results) covers live
Light, MultiPass, RenderPrimitive, Water and both GL displays. Keep the RenderSystem
original-first mirror test separate from the local-first U11 and U13 checks.
Do not treat static scanner warnings as proof of wrong runtime calls, or the
absence of warnings as behavioral coverage. In-game Extension coverage requires
a route that actually loads it.

## Honest scale
`trainz.exe` alone has 6.69 MB of x86 and `TADDaemon.exe` another 1.87 MB before Jet.
The README weights identified non-thunk bodies, not entire executable sections or developer time.
Comparable community projects took small teams 1–3 years. Phase 0–1 are days; Phase 2 is the bulk.
