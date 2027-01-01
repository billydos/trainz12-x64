# WaterSystem_7c: inventory and unit order

714 functions, 490 exports. Decompiled source studied: `D:\trainz12-decomp\ghidra` decompile of the module
(IDA Hex-Rays dump with the project's names: `WaterSystem_7c.dll.c/h` next to the installed original). Sources:
`src/jet/graphics/WaterSystem_7c/`, header `src/jet/include/jet/WaterSystem*.h`.

Replacement order: leaf classes first, the managers last (the managers own the module state and call everything
below them; the module is replaced unit by unit the same way as RenderSystem_7c, `notes/RenderSystem.md`).

## Units

| Unit | Classes | Code addresses | Exports | Status |
|---|---|---|---:|---|
| U1 | FrameAnimation, PNoise, WaterGrid<float>/<Vector2> | 10001010..10002120, 100050C0..10005130, 100086A0..10008780, 10015CE0, 10091D0 | 40 | ✅ ours (2026-10-26) |
| U2 | WaterManagerConfig, AnimProp, MaterialProp, TileProp, PhysicsProp | 10002A90..1000AA70 | 36 | ✅ ours (2026-10-27) |
| U3 | DisplacementHull | 10001030..10001080, 10015CE0 (dtor fold) | 6 | ✅ ours (2026-10-27) |
| U4 | WaterAnimation, WaterAnimationPN | 10003440..100056F0, 10004890, 10004A80..10004FE0 | 24 | ✅ ours (2026-10-27) |
| U5 | WaterGeometry, PhysicsWaterGeometry, WaterGeometryAnimation, WaterGeometryVS | 10002130..10002A00, 100055B0..10008320, 100088E0..100091E0 | 33 | ✅ ours (2026-10-27) |
| U6 | WaterTextureAnimation | 10003490..10016C70 | 13 | ✅ ours (2026-10-27) |
| U7a | WaterBumpMaterialPlugin, WaterOceanMaterialPlugin, WaterMaterialFresWavePlugin, WaterMaterialOneTexPlugin (lifetime, IsSupported, vtables) | 10007240..10007340, 10012900..10012F00, 10013E60..10013F20, 100159D0..10015AD0 | 22 | ✅ ours (2026-11-23) |
| U7b | WaterMaterial base and the factories' CreateInstance | 10003530..10003700, 1000D080, 1000D220 | ~13 | ✅ ours (2026-11-24) |
| U8 | WaterBumpMaterial, WaterOceanMaterial, WaterMaterialFresWave, WaterMaterialOneTex | 10005710..10006B20, 1000D290..10011930, 10013040..10013800, 10013FD0..10015410 | ~150 | ✅ ours (2026-11-24) |
| U9 | WaterTile, Water, WaterTiled, WaterSurface | 10003700..10003F20, 10015C10..10015D00, 100171A0..10017810 | ~40 | ✅ ours (2026-11-24) |
| U10 | WaterManager, WaterManagerGeneric, WaterManagerOceanSim, JetGetPluginsWaterSystem | 100092A0..1000CB90, 100162F0 | ~35 | ✅ ours (2026-11-24) |

All module state (statics, vtables and the shader strings `aVswatermat*`/`aPswatermat*` at
100207A0..10039004) is local as of 2026-11-24; the generated .def has no forwarders.

## U1 notes (the classes done so far)

- **FrameAnimation** (0x18 bytes, POD): `{numFrames, currentFrame, time, sampleRate, period, deltaFrame}`.
  `ctor(sampleRate, period)`: numFrames = period*sampleRate, rest zero. `Update(dt)`: time += dt;
  currentFrame = (int)(sampleRate*time) % numFrames (truncation toward zero); deltaFrame = frac(sampleRate*time)
  (double floor, as the original). The dtor is a shared no-op (0x10091D0, identical-code folding with other
  empty bodies); `GetSampleRate` shares its body with `WaterGrid::GetData` (0x1008750).
- **PNoise** (0x383C bytes, POD, no vftable): Perlin noise. Layout: numOctaves (+0, =4 after the ctor);
  perm[1..256] (+4); the ctor fills 256 random unit gradients per dimension (1D at +12340, 2D at +8228,
  3D at +2060), Fisher-Yates-shuffles the permutation, then wraps every table twice for wrap-around hashing
  (perm +1028, 1D +13364, 2D +10276, 3D +5120; the 2D/3D wraps are entry-shifted copies). The hash chains are
  1-based (`perm[0]` is numOctaves itself; the last cell's "next" hash reads it via the byte-truncated index —
  original quirk, kept). Noise1/2/3 = classic Perlin with the 1985 smoothstep; Turbulence* = fBm (octaves from
  the field; Turbulence3 doubles x and y but **not** z — original quirk, kept). The tables come from CRT
  `rand()`, so the object is only reproducible from the same seed.
- **WaterGrid<T>** (0x10 bytes): `{vftable, width, height, data}`; the only virtual is `Initialize(const Size&)`
  (allocates, no init); the dtor frees via Alloc::Delete; `operator=` returns void (original signature). Element
  at `data[x + y*width]`. Instantiations: `float` and `Vector2`. The allocation guard is MSVC 2005's array-new
  overflow idiom (bytes u32-wrapped, -1 when >= 2^30 for float, 2^29 for Vector2).

## U2/U3 notes (done 2026-10-27)

- **Layouts**: AnimProp 0x60 {PString animName, Size animSize, 8 floats/ints of timing and scale, Perlin and FFT
  sections, void* frameData (WANI bytes, shared on copy)}; MaterialProp 0x50 {name, RI 1.3333, three Colors,
  lightDir, fres, opacityTex, opacityAmount}; TileProp 0x24 {reserved float (never set), tileName, Size
  {2,2}, Vector3 scale, Vector2 uvScale}; PhysicsProp 0xc {waveSpeed 100, viscosity 0.5, deltaTime 0.02};
  WaterManagerConfig 0x160 {managerName, surface+detail AnimProps, MaterialProp, TileProp, PhysicsProp,
  cubeTextures[6] of interned empty strings}; virtuals: slot 0 Load(ConfigData&, db, path), slot 1
  Load(PString&, db).
- **Keys**: the config keys are interned PString statics the original creates at load (init function
  0x100198e0..0x10019cc0); ours are static PStrings with the same strings (not exported).
- **The db lookup**: both DisplacementHull::Initialize and the config Loads call db's vtable slot 3 by its raw
  shape, a __cdecl (db, Node** out, const PString& name) -> const PString* (shared helper CallDbSlot3 in
  WaterSystemInternal.h; ResourceDatabase's virtuals are __cdecl with `this` on the stack, slot 3 =
  GetFileName, whose by-value PString return slot the caller reuses).
- **AnimProp::LoadFile(File&)**: "WANI" binary; any other magic reads as failure so LoadFile(PString) falls
  back to parsing a .txt config (the "DetailAnim" key). The fallback config parse only runs when the binary
  read fails or the file does not open.
- The config ctor's detail-anim resolution: a relative name is tried under the config's own directory (through
  the db when one is given), then resolved through the db as-is; the name is used as-is when absolute, when it
  starts with \ or /, or when the config path is empty.

## U4 notes (done 2026-10-27)

- **Hierarchy**: WaterAnimation : PluginInstance (+ protected PluginBase for the lookup); WaterAnimationPN :
  WaterAnimation. The vtables, vbtables, vtordisps and the adjustor thunks are the compiler's, from the same
  class shape; the layout is WA 0x24 {vftable, vbptr, pluginFactory, Size, animMaxHeight, vtordisp,
  ReferenceCount} and PN 0x3870 {WA part, frameCount, frameCapacity, frames, numFrames, PNoise, vtordisp,
  ReferenceCount}.
- GetXYFrame is a null stub in the original (folded with other "return 0" bodies at 0x10015db0); Init is a
  "return true" stub (0x10013f10). CreateInstance looks the factory up by groupUid and calls its slot-3
  CreateInstance raw (VCall), then releases it, as the original.
- PN renders each frame by sampling TurbulenceTiledD over the grid (period 10, looping in z every 25 — the
  original multiplies by the float 1/25 constant 0x3d23d70a instead of dividing), then rescales the heights
  into +-animMaxHeight (CalcAnimation). The grids are Jet::Alloc objects (JET_HEAP_OBJECT added to WaterGrid).
- groupUid = 2D54F63B-FF0A-4877-9561-0BBC3E2AC6DB, ANIM_NAME = "WaterAnimationPN", the factory id =
  E43947F9-6280-4141-B8BC-8847196B62AF (RegisterWaterAnimationFactory, called by U10's JetGetPluginsWaterSystem).

## U6 notes (done 2026-10-27)

- WaterTextureAnimation 0x18 {FastDynamicArray<Texture*,13>, scale, maxHeight, Size}: per-frame bump textures
  from the animation's height grids, or one raw ARGB buffer (CreateAnimationTexture). The vftable: the two
  Initialize overloads, CreateAnimationTexture, Destroy (the dtor calls Destroy).
- The texture objects carry the ORIGINAL's Texture vftable (the game calls their virtuals): the ctor is the
  imported RenderSystem one, followed by the original's explicit vftable write, done through a linker
  /alternatename onto the imported ??_7Texture@Jet@@6B@. The RenderKernel's texture manager is reached via its
  raw vtable slot 38 and the DisplayTexture's slots 1/3 (make/fill) are called raw through VCall.
- RenderSystemShell.h: WaterSystem's local view of the RenderSystem classes it needs (Texture for now; grows
  with U5/U7/U8) — everything imported by name from RenderSystem_7c.dll.
- CalculateBumpMap: 127.5-scaled normals; the gradients wrap at the edges, the dx lags one sample behind (the
  original's behaviour), the centre is clamped to +-maxHeight into alpha, and the float math follows the x87
  rule (the 1/maxHeight division in double, 127.5/sqrt in double).

## U5 notes (done 2026-10-27)

- WaterGeometry 0x40 {GeometryChunk, WaterMaterial*, Size, Vector3 scale, boundsMin/Max, radius}: the chunk is
  made through the material's raw vtable slot 46 (CreateGeometryChunk) with a StandardChunkHint, the vertex
  arrays through the chunk's slots 49/47 (the {stride, pointer} pairs of items 1, 4, 15, 16), the indices via
  GeometryChunk::GetIndexArray, the upload via slot 4 and Render via the material's slot 14. The vftable: the
  two Initialize overloads (simple first), Render, Update (no-op), Destroy (protected).
- PhysicsWaterGeometry 0x7c: three w*w height buffers, the wave coefficients ((4-8c)*k, (speed*dt-2)*k,
  2c*k with c = speed^2*viscosity^2/scale.x^2, k = 1/(speed*dt+2)) and a static cos-wave flavour selected by
  the bool; Update writes the heights plus the wave attributes (items 24/25) and pings the buffers. The time
  accumulator is a module static. Displace(hull,...) overlays negative heights.
- WaterGeometryAnimation 0x1c {geometry, frames, xyFrames, currentFrame, width, height, scale 0.25}: Create
  samples the animation's frames (its vtable slots 1 and 2) into WaterGrids and morphs the chunk in Update
  (the original's quirks kept: the last row reads past the grid, the right neighbour wraps to the row's second
  element). The default scale comes from `0x3e800000` at `0x1001F1D8`; the earlier local `0.1` was wrong.
- U5 tail: constructor, copy constructor, assignment and destructor are local. The default constructor zeros
  `geometry`, `frames`, `xyFrames` and `currentFrame` but leaves `width` and `height` untouched; the copy
  constructor copies them. Copy construction uses the chunk-level append helper at `0x10004670`; assignment
  uses the clear-and-chunk-copy helper at `0x10004460`. Assignment has no self-assignment guard, so
  self-assignment empties both arrays. `FastDynamicArray::AppendChunks` default-constructs unused slots; the
  original leaves them `0xcd`. Local destruction calls geometry vtable slot `+4` with flag `1`, as the
  original does; the local compiler's plain `delete` calls the same slot without pushing the flag.
  `diff_ws_u5` exercises constructor, copy, assignment and self-assignment against the original DLL with
  patched `Alloc::New`/`Delete` and fake non-static `__thiscall` destructors; 4 scenarios, 0 mismatches.
- WaterGeometryVS 0x48 {frequency, material}: the vertex-program variant fills the attribute items 24/25 with
  cos/sin border waves and rand-based interior terms (rand()/32768), the gradients, and all (0,0,1) normals.
- The PackedVertexPCT record is a local shell (4 corners, 24 bytes each: position, color 0xffffffff, texCoord);
  RenderKernel stays opaque (its +124 member feeds the chunk's slot 4, its +148 the TextureManager).

## U7a notes (done 2026-11-23)

- Each factory is 0x20 bytes: vptr at 0, then the imported `MaterialPlugin` base (UId at 4, empty PString at
  0x14, two pointers at 0x18/0x1c). The base stays the original's; local ctors pass two zeroed 0x10-byte
  objects from one shared zero buffer and then write the derived vptr. Local copy/assign forward to the
  imported base copy/assign; local dtors write the derived vptr, then call the imported base dtor.
- The four published vftables are mirrored in dedicated sections. `WaterMaterialStatics.cpp` copies all six
  slots and the RTTI locator from `WaterSystem_7c_orig.dll` at load. Slots 0, 1 and 3 stay the original's
  `AddReference`, `ReleaseReference` and bare `CreateInstance` IAT thunks. Slot 4 becomes the local
  `IsSupported`: Bump/Ocean check bytes 0x211 and 0x212 of the Display, FresWave/OneTex always return true.
- Bump, OneTex and Ocean get local deleting destructors in slot 2. They call the imported base dtor once for
  flag 1 and once per element for flag 2, using `base[-1]` as the element count, then call `Alloc::Delete`.
  FresWave's slot 2 stays the original's: its lifetime exports are still forwarded in this batch.
- `diff_ws_u7` loads the original first so the mirror initialiser can read it. It patches the imported base
  methods, plugin-type thunks and bare `CreateInstance` in both modules, compares allocation logs and object
  bytes and checks the mirror words. The four ordinary virtuals use `__cdecl` with the factory on the
  stack; only the deleting destructor uses `__thiscall`. At RVA `0x15a70` the display is `[esp+8]`.
  The earlier `__thiscall` probe passed the fallback string there and could disagree even on identical DLLs.

## U7b: WaterMaterial state (2026-11-23)

- 18 direct state exports are local (196/490). The water, light and ambient colors
  start at `+0xa4`, `+0xb4` and `+0xc4`; the light direction starts at `+0xd4`;
  the reflection flag is at `+0xe0`. The float setters preserve the original x87
  copy behavior. The base UV getter zeroes its hidden Vector2 return buffer.
- `diff_ws_u7` reported 83 checks with zero mismatches, including the U7a factory
  tests. The new checks call the exports directly; the original still owns virtual
  dispatch. Remaining: lifetime, vtables, `InitInstance`, geometry creation,
  and the four factories' `CreateInstance` methods.

## Complete (2026-11-24)

All 490 exports are local. `build32-final\Release\WaterSystem_7c.dll` is 215,552 bytes;
`check_exports.py --forbid-dll WaterSystem_7c_orig.dll` reports 490/490 names and ordinals,
no import, delay import or export forwarder to the original, and the string
`WaterSystem_7c_orig.dll` no longer occurs in the DLL.

- **U7b**: `WaterMaterial` lifetime/state and all appended virtuals. The initial slot
  rotation was superseded by compiler-generated material tables (see below). The four factory
  vtables are hand-built from the imported `PluginType::AddReference/ReleaseReference` and
  `MaterialPlugin::CreateInstance` addresses; RTTI locators are intentionally absent.
- **U8**: Bump, Ocean, FresWave and OneTex, including their local chunk templates, off-screen
  textures, vertex programs/combiners, cube-map textures and the two remaining factory
  `CreateInstance` bodies. `WaterAnimation` was corrected to the retail virtual order
  `Initialize, GetFrame, GetXYFrame` (U10 reported the rotated table).
- **U9**: `WaterTile`, `Water`, `WaterTiled`, `WaterSurface`; `WaterTiled` derives `Particle`
  (not `Water`) per RTTI and the assembly.
- **U10**: the three managers, their statics, vtable/vbtables and
  `JetGetPluginsWaterSystem` with the retail UIDs and registration order.

Verification: clean Win32 Release build (`build32-final`); U1 `diff_ws_u1` 140,001 checks, 0 mismatches, U5 4 scenarios, U7 71 scenarios,
U8a 447 checks, U9 35 checks, U10 66 checks - all 0 mismatches. A no-original lab copy loads
the module, calls `JetGetPluginsWaterSystem`, reaches the main menu and renders the Railyard
3D scene; the lab DLL was restored afterwards.

U8a final exactness pass: `CalculateLerpTexture` now binds the `DirectX` PString through
ExtendedGfxLanguage slot 0x1c, writes the `texSize` local constant (0x5c), binds the frame pair
on stages 0/1, sets/clears depth and render target, and drives RenderSquare exactly as
0x10006840/0x10015060. `SetupVertexProgramConstants` follows the full camera-basis/flip/view
chain and the 0x14/0x2b uploads. **Correction from [JFP1](jfp/WaterSystem.md):** the copy
at 0x100064b4 is not an uninitialized read. A changed ESP was missed. Both Bump and Ocean
lost the initialized first word; the historical test normalized four words at 0x2b.
[JFP3-FIX](JFP.md#jfp3-fix) restores the full basis, row-specific sums, material
receivers and draw arguments. The current test compares all twelve words.
`SetDisplayState`/`ClearDisplayState` match 0x10006070/0x10006160 and
touch no fog/blend fields (the original touches only display +0x3c and the material's own
program/texture pointers). Ocean `RenderChunk` gained the missing 0x2f854 frame gate, display
0x54 and Setup call. The chunk buffers allocate/upload through display 0x104/0x108 and buffer
manager 0x20/0x2c; `CreateArray` leaves +8/+c as allocated like the template ctor.
`diff_ws_u8a` is now 447 checks, 0 mismatches.

2026-11-29, slot 11 after the Render3DCore wave-5 rename: `WaterMaterial` must NOT override the base's slot-11
virtual. The retail water vtables (0x1001e4b4 and the concrete tables) point slot 11 at the base
`Material::GetNumPasses` imported from `RenderSystem_7c.dll` (IAT thunk 0x1001799e, shared by all five water
materials), so the local `ReservedVirtual11` override is gone and the compiler tables inherit the base entry.
Slots 2/9/10/18..22 on the base table likewise inherit the RenderSystem implementations.
Concrete materials can override these entries, notably FresWave's slot 22.
`diff_ws_u7` stays 71 scenarios, 0 mismatches.

### 2026-12-30: live dispatch

The declaration order now puts the extra `CreateGeometryChunk` at 46, without a table copy
or rotation at startup. The concrete material tables retain compiler RTTI. This does not
give the four separate factory tables RTTI. U8a checks factory instances, FresWave and OneTex
dispatch including the inherited slots, missing detail textures and refraction state.
U1 and U5 exercise the two Load and Initialize overloads and the WaterGeometry family;
U9 distinguishes the const/mutable Particle pairs via Water and WaterTiled. The 13 standalone
U5 checks run without the renamed original. See the [audit](../MODLOG.md#graphics-dispatch-and-runtime-checks)
for the tested configurations.

### 2026-12-30: water draw ABI

The original calls display `+0x10c(display, format)` and pops only eight bytes.
The four remaining arguments belong to `+0xe4(display, type, 5, 2, vertices, 4)`:
a triangle fan with two primitives. Passing them to the lookup instead left the
renderer reading address `5` as vertex data. Both the local and retail OpenGL
crash stacks led back to the same local water caller, not two independent driver bugs.

Bump and Ocean use PT (4); FresWave interpolation uses PCTT (35), with both UVs.
The water colour and light passes use PCT (19) with the converted colour at +12.
The detail pass wraps to frame zero, blends through stages 0/1 and restores the
previous blend, light and depth flags. The light pass uses additive blending and
restores both factors. `diff_ws_u8a` now checks the draw arguments **and** compares
all four PT records with retail. It passed 1,222 checks with each RenderSystem;
this is not differential coverage of every FresWave pass.

### 2026-12-30: chunk matrix dispatch

The retail OpenGL control failed at `glLoadMatrixf` with a null argument. The
stack contained the local FresWave batch caller, not the earlier PT quad fault.
Display `+0x54` takes the **model-view matrix**, not the optional vertex program.
In retail FresWave `+0xf46f`, `+0xfce5` and `+0x10058` all load a matrix from
the current entry of the array at `[ebp+0x64]`. Its separate `RenderPrimitives`
export shares the return at `+0x91d0`; it is not the OneTex indexed path.

OneTex `+0x13520`, `+0x135f0` and `+0x13720` call the **material's** slots
48/49 with the display, not the display's slots with the viewport. For lighting,
the camera transform precedes the chunk, the model-view follows the light list,
and opacity includes the chunk factor. The program goes to geometry submission.
U8a compares these calls against retail and exercises the local FresWave batch
with two distinct matrices and no program. U8a/U7/standalone U5 passed
1,291/83/13 checks with each RenderSystem. The table reports retain the same
flagged slots; shared return aliases now include FresWave `RenderPrimitives`.

### Win32 factory and reflection checks

The manager factory at `0x15dc0` registers two vertex programs and four texture
combiners. Stage the six private inputs with `tools/extract_graphics_programs.py`
before building. U8a enters through `JetGetPluginsWaterSystem`, compares the
factories, dispatches all five FresWave passes and checks both reflection matrices.
The four material type getters return the corresponding undecorated type nodes;
the live check compares the address and text rather than relying on folded names.
Both dependency configurations passed 2,130 checks. This covers calls and state,
not pixel equivalence of water on every device.

### 2026-12-31: FresWave flicker in Quick Drive

The original stage initializers at RVAs `1A992–1A9CB` and `1AA64–1AAAD`
push four references right to left. Reading them in push order made DX9
select `TFACTOR` (the changing frame blend weight) instead of `TEXTURE`.
An entire stretch of water pulsed at once, even with no diagnostics showing.
The stage descriptions now use constructor argument order. The animation
clock, shader programs and renderer options are unchanged.

`diff_ws_u8a` compares the color and alpha operations and operands of all ten
stage pairs and checks release. The preceding DLL failed only that comparison.
The corrected one passed 2,137 checks with both retail and local dependencies;
U7 passed 111 scenarios and standalone U5 passed 13 checks in each. All 490
exports are local. FresWave's 50+2 material slots and six plugin slots match;
the local-name audit still flags aliases on WaterAnimation, WaterManager and
the WaterMaterial base. Private RTTI differences elsewhere remain.

In the DX9 Municipal Transit Railroad Quick Drive starting view, dismiss the
panel, leave the camera still and take 40 consecutive window captures. Average
the green channel of 66 water pixels per frame (`x=421..701` step 28,
`y=192..242` step 10 in the 1282×827 capture). Compare the largest absolute
change between adjacent averages, on the 0–255 scale:

| Stack | Largest step |
|---|---:|
| Before fix, Driver statistics on or off | 46.48 |
| Before fix, only the two debug DLLs returned to retail | 46.48 |
| Only WaterSystem returned to retail | 0.23 |
| All local, corrected WaterSystem | 0.24 |

This checks the reported synchronous flash, not frame-by-frame identity.

## JFP4.6

`jfp43b`, `20270101T200902074710Z`: U1 28,027 checks, U5 26 scenarios and
13 standalone checks, U7 111 scenarios, U8a 3,246 checks and U9 100. U5–9
also passed with local RenderSystem and Core (`jfp4/wateralt`). The
[draw recorder](jfp/WaterABI.md) now matches all 38 events for retail,
Water-only substitution and all-local ordinary names. Camera, model and lights
remain distinct, including null lights and opacity 0.375. U8a keeps the full
Bump/Ocean constants and compares 40 actual detail-pass calls on a two-texture
clock, including wrap, four weight components and draw order. These are calls,
not pixels. No zero substituted for an indeterminate value.

D043: `diff_ws_u9 . WaterTiled 0` originally showed only free A0, side 1
showed A0 and A1. The filter removed **all** A1 frees. Track Water-owned
blocks at the Core allocator boundary too. Both the 36-byte tile and 220-byte
box are released on each side; no filter or outstanding allocation remains.

Recomputed the above flash metric on nine archived 40-frame series in
`game61388/run-debug-*` (top-down 32-bit BMP, `000` to `039`, green at BGRA
offset 1). `jet01/off`, `jet01/on`, `retail01/atsea` each give 46.4848;
`water01/settled` 0.2273; `fixed01/settled` 0.2424. Water hashes in start
manifests: `b0adcda0ffe6`, `594aeb406592`, `94065960ff03` respectively.
Other views are not interchangeable. `flash46.json` keeps per-frame averages
and sample hashes privately. These are not new frames of `b2669b091b2e`;
repeat with the current DLL at the JFP5 Quick Drive gate.

## JFP5

The [current 40-frame series](jfp/Game.md#water-sequences) on both backends
did not reproduce the archived DX9 flash. A separate [minute-long control](jfp/Game.md#slow-water-modulation-d061)
found a coherent water brightness cycle on **both** retail and rebuilt
OpenGL. Its pattern repeats near five seconds while the background stays
steady. Do not mask this with a large per-pixel tolerance, or change the
original effect as a parity fix. The short [measurement tool](../tools/jfp_water_frames.py)
reports neighbouring steps and reversals, not that longer cycle.
