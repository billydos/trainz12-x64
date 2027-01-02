# Render3DCore_7c: reconstruction plan

Status (2026-12-29): **2500/2500 exports local**. The Win32 replacement no longer needs
`Render3DCore_7c_orig.dll` at runtime. See the [standalone checks](agents/cutover.md) for what they
cover and the distinction between the extracted animation shader and executable code.

The [build 61388 in-game checks](agents/cutover.md#in-game-checks-build-61388) covered driving
Elevated Railroad on the retail DirectX 9 and OpenGL backends, plus stationary cab and free-camera
views on Moscow-Ramenskoe in DirectX 9. The final DX9 runs used the separate TNI shutdown fix;
OpenGL exited cleanly with stock TNI. These were route checks on the December 29 build.

The December 30 [dispatch audit](../PORT_PLAN.md#win32-abi-audit-before-further-cutover)
corrected the Plane/Sphere and Particle overloads, portal and primitive table lengths,
separate-normal append, strict cylinder/tube NaN selection and the
[GenericShader paths](agents/tails3.md). The latest menu runs used local WaterSystem
with either retail DX9 or local OpenGL, both versions of RenderSystem and corrected TNI. They do
not repeat the route checks or establish parity for all shaders.

Sources: `src/jet/graphics/Render3DCore_7c/`, header `src/jet/include/jet/Render3DCore.h`, test
`src/jet/tests/diff_r3d_u1.cpp`. Decompiled from the pristine `D:\trainz12-decomp\bin\Render3DCore_7c.dll` with the
Ghidra project (`ghidra_scripts/DecompileAt.java`, `DumpAsm.java`); the Jet SDK RC1 headers (`Plane.h`, `Camera.h`,
`Line.h`, `Sphere.h`, ...) are a naming/layout reference but not a layout guarantee (TS12 changed some fields, e.g.
`Sphere`'s radius sits at +0x10 after the vftable, while the SDK header's order alone would say +0xc).

## The module

- 958,464-byte DLL, 458 KB of code, 3,168 non-thunk functions, 2,500 exports.
- Imports (dumpbin): `KernelStandard_7c` (the most), `Kernel_7c`, `KernelResource_7c`, `RenderSystem_7c` (320
  exports), `DebugInterface_7c` (3 data flags: `boundingVolumeMask`, `globalBoundingVolumes`, `portalState`),
  `MSVCR80`, `KERNEL32`.
- Downstream imports of this module (MODLOG "module dependencies"): `trainz.exe` 431 exports, `Render3DExtension` 134,
  `Render3DFoundation` 108, `WaterSystem` 80, `RenderSystem` 22.
- Role: the core 3D runtime above RenderSystem: scene graph (particles, cells, portals, mirrors), camera/viewport,
  lights, culling and bounding volumes, spline/primitive math, material implementations and their plugins, render
  caches and blend sorting, render primitives/debug geometry, and the concrete `GeometryChunkTemplate` catalogue.
- 802 of the 3,360 Ghidra functions are unnamed (`Global`, 48.9 KB): helpers, template bodies, thunks. They are not
  exports and are reached by RVA/virtual slot, so they move with the classes that use them, not as a unit.

Largest named classes (exports / functions / code bytes / address range; generated from the export TSV and the Ghidra
map):

| Class | Exports | Functions | Code | Range |
|---|---:|---:|---:|---|
| `Camera` | 83 | 80 | 33 KB | 100097f0..1001a460 |
| `GeometryChunkTemplate<...>` (all instantiations) | 0 | 289 | 28 KB | 1000ca00..10076078 |
| `OrientedBox` | 37 | 33 | 12 KB | 10003480..1004b600 |
| `MultiPassRenderState` | 22 | 21 | 12 KB | 1002d360..1003c900 |
| `GeometryChunkNmlTemplate<...>` | 0 | 157 | 12 KB | 1000cd20..1005f030 |
| `ViewPort` | 68 | 65 | 11 KB | 1000a960..10075f2e |
| `Particle` | 104 | 96 | 10 KB | 10006d80..10075f22 |
| `MultiPassBumpMaterialPlugin` | 19 | 19 | 9 KB | 1002f0a0..10039910 |
| `MultiPassOneTextureMaterialPlugin` | 18 | 16 | 8 KB | 10037670..10039620 |
| `RenderBox` | 15 | 14 | 8 KB | 10050440..1006a020 |
| `ReflectiveMaterial` | 30 | 21 | 7 KB | 10027b00..1005aea0 |
| `MultiPassNoTextureMaterialPlugin` | 16 | 16 | 7 KB | 10034b90..100369a0 |
| `Plane` | 44 | 40 | 7 KB | 10004fe0..10055780 |
| `SplineSegment` | 23 | 19 | 6 KB | 1000f7b0..100703b0 |
| `Polygon2D` | 37 | 23 | 6 KB | 1000a870..100587a0 |
| `AlphaBlendCache` | 48 | 46 | 6 KB | 10001090..10075ef8 |
| `Polygon` | 34 | 33 | 5 KB | 10054e60..100571b0 |
| `Ellipsoid` | 21 | 18 | 5 KB | 10021630..10025420 |
| `RenderPrimitive` | 35 | 32 | 4 KB | 10021cc0..10068e50 |
| `Cell` | 21 | 21 | 4 KB | 10012d30..1003f220 |
| `GenericShaderMaterial` | 29 | 28 | 4 KB | 10026200..100276e0 |
| `ParticleBoundingVolume` | 33 | 28 | 4 KB | 10006710..10052da0 |
| `AxisAlignedBox` | 34 | 27 | 3 KB | 10003170..1000e2c0 |
| `NoTextureMaterial` | 27 | 22 | 3 KB | 1000bf60..10076270 |

142 classes are visible in the exports. The small classes at the end of the list (lights, 2D shapes, materials'
helpers) are not less important: they are shared by the larger ones.

## Units and order

The table records the original unit boundaries. Partial counts are historical, before the integration
passes below. They are not a count of remaining forwarders.

| Unit | Classes / contents | Exports | Status |
|---|---|---:|---|
| U0 | proxy target, `.def` forwarding, build and test harness | - | ✅ 2026-11-24 |
| U1a | `AxisAlignedBox` core (constructors, bounds, corners, clamp, containment, sphere test) | 25 | ✅ 2026-11-24 |
| U1b | `Plane` (41 of 44; `Clip`/`Split` need Polygon, `Intersect(Plane)` returns Line) | 41 | ✅ 2026-11-24 |
| U1c | `OrientedBox` and `AxisAlignedBox` tail | 42 | Best-fit search, angle and volume helpers are local. |
| U1d1 | `Line`, `LineSegment`, `Ray`, `Line2D`, `LineSegment2D`, `Circle2D`, `Polygon2D` (163/175; 3 vtables, 3 solids tests and 5 polygon/line separations forward) | 163 | ✅ 2026-11-24 |
| U1d2 | `Polygon`, `Sphere`, `Ellipsoid`, `Ellipse`, `Cylinder`, `Cone`, `Circle`, `Box` (113/129; matrix/line/plane-dependent tests forward) | 113 | ✅ 2026-11-24 |
| U2 | splines: `BSpline`, `BezierSpline`, `CardinalSpline`, `HermiteSpline`, `TCBSpline`, `Spline`, `SplineSegment`, `SplineDefinition` | 131/131 | `GetRatio` local, including its unrounded x87 return; resource/config exports in tails2/3 |
| U3 | particle bounding volumes: `ParticleBoundingVolume`, `ParticleAxisAlignedBoundingBox`, `ParticleBoundingSphere`, `ParticleOrientedBoundingBox`, `ParticleVisibleBoundingBox` | 89/101 | ✅ 2026-11-24 |
| U3b | bounds tail: AABB/Sphere/OBB `IsWithinView` and renderable methods | 12/12 | ✅ 2026-11-24 |
| U4 | caches and sorting: `AlphaBlendCache`, `UnsortedAlphaBlendCache`, `AlphaMaskCache`, `MaterialChunkCache`, `GenericMaterialChunkCache`, `ParticleFXCache`, `ProjectorCache` | 55/129 | 🟡 object-local done; singletons/tree rebalancer later |
| U5a | materials and plugins: `Material`, `NoTexture`, `OneTexture*`, `Gloss`, `Reflective`, `Billboard`, `AutoTex`, `ColorOneTexture`, `MVHSelect`, `GenericShader` | 196/374 | 🟡 state/lifetime/plugins done; render/chunk paths wait on U6 integration |
| U5b | MultiPass family: `MultiPassRenderState`, `MultiPassLightRender`, materials/plugins/chunks | 44/254 | 🟡 leaves done; second pass after U5a/U4/U6 |
| U6 | geometry chunks: `GeometryChunkTemplate` / `GeometryChunkNmlTemplate` instantiations and `GenericGeometryChunk*` | 13/13 | ✅ 2026-11-24; 58 template instantiations header-only |
| U7 | lights: `Light`, `AmbientLight`, `OmniLight`, `ParallelLight`, `SpotLight`, `CubeMapLight` | 95/95 | ✅ 2026-12-03; the four `BatchCalculateDiffuse` bodies and the `ParallelLight` closure are local |
| U8 | `Camera`, `ViewPort`, `DebugViewPort` | 159 exports | Both viewports and all portal/warp constructors are local. |
| U9a | `Particle`, `ParticleAlias`, `ParticleStructure`, `ViewPortParticle`, `ITree<Particle>` | 149/149 | Embedded volumes use local vtables. |
| U9b | attachment, cell, portal, location, corona and modifier families | 209 exports | Cell and portal traversal, stencil operations and cameras are local. |
| U9b2 | bone/skeleton modifiers: `BoneModifier`, `BoneBlender`, `SkeletonModifier` | 64/64 | Local including the influence loop, insertion and particle switches; host list from RenderSystem |
| U10 | render primitives: `RenderPrimitive`, `Render2DPrimitive`, `Render3DPrimitive`, `RenderBox`, `RenderSphere`, `RenderPlane`, `RenderLines`, `RenderTube`, ... | 166/230 | ✅ 2026-11-24; geometry build/collision paths forward to U5/U6 |
| U11 | `BackgroundLoadingThread`, `BackgroundResource`, `Facility`, `JetGetPluginsRender3DCore`, exported singletons/statics | 49/167 | 🟡 background threads/resources done; plugin entry/statics later |

## U0/U1a: what is ours now

`src/jet/graphics/Render3DCore_7c/AxisAlignedBox.cpp`, header `include/jet/Render3DCore.h`, test
`tests/diff_r3d_u1.cpp`.

- Layout: `{Vector3 min; Vector3 max;}` = 0x18 bytes, no vftable.
- 25 exports: default/min-max/contiguous/strided/copy constructors, assignment, `SetMin`, `SetMax`, `GetMin`,
  `GetMax`, `Zero`, `IsEmpty`, `Maximize`, `Minimize`, `GetCenter`, `CalcCorners`, `Clamp`, `IsWithin` (Vector3,
  box, six planes), `TestCollision` (box, sphere), `operator==`, `operator!=`, `CalcBoxLimits` (protected).
- The other 9 `AxisAlignedBox` exports still forward: the `OrientedBox` constructor/maximise/test, the
  `Cylinder`/`Ellipsoid` tests, the three line tests, and `GetMinMaxCollision`.
- ABI: ordinary members of the original are **`__cdecl`** (the mangled `QAA`; the assembly reads `this` from
  `[esp+4]`), while constructors and the assignment are `__thiscall` (`QAE`). A by-value `Vector3` return puts the
  hidden return slot at `[esp+8]` after `this`; the differential test must call those through a member-function
  pointer, not a free-function pointer, or the hidden slot lands on the wrong side.
- NaN/comparison order is the original's: the assembly uses `COMISS` + `JBE`, so a NaN keeps the **left** operand.
  This matters in `Maximize`, `Minimize`, `CalcBoxLimits`, `Clamp` (a NaN coordinate clamps to `min`, not NaN) and in
  `TestCollision(Sphere)` (a NaN centre gives distance 0, not NaN). All are covered by the test's awkward-value
  rounds (signed zero, infinities, quiet and signalling NaNs).
- `CalcCorners` writes eight corners: the min-z face in `min, max-x, max-xy, max-y` order, then the same on max-z.
- `IsWithin(const Plane* const)` expects the six frustum planes as `{normal, d}` (0x10 bytes each); it picks the
  corner farthest along each normal and rejects the box only when that corner is strictly behind the plane.
- `IsWithin(box)`/`TestCollision(box)` are strict overlap on every axis: touching faces do **not** collide.
- `TestCollision(Sphere)`: `Sphere` is polymorphic, vftable at +0, centre at +4, `radius` at +0x10; the SDK header's
  field order is not the TS12 layout.

Verified: Win32 Release, `diff_r3d_u1` 29,000 checks, 0 mismatches over 1,000 rounds (every 7th an awkward-value
round). No game check yet; this unit does not affect the menu path.

## Build and test

```
cmake -S src/jet -B build32 -A Win32
cmake --build build32 --config Release --target Render3DCore_7c diff_r3d_u1
```

Prepare a test directory with the renamed original and our DLL (keep the game install untouched):

```
copy <game>\bin\Render3DCore_7c.dll <testdir>\Render3DCore_7c_orig.dll
copy build32\Release\Render3DCore_7c.dll <testdir>\Render3DCore_7c.dll
diff_r3d_u1 <testdir> 1000
```

`Render3DCore_7c_orig.lib` has not been generated yet because no U1a code calls a forwarded export. When a unit
does, generate it like the other modules:

```
python tools/gen_implib.py D:/trainz12-decomp/exports/Render3DCore_7c.tsv Render3DCore_7c_orig D:/trainz12-decomp/implib <lib.exe>
```

and add `"${IMPLIB}/Render3DCore_7c_orig.lib"` to the target.

## Risks and open questions

- **802 unnamed functions (48.9 KB)**. They are not exports, so a unit that needs one must decompile it and either
  implement it locally or call the original by RVA until the owning class moves. Do not count them as done when an
  export is forwarded.
- **Shared statics and vtables.** Caches, material registries, plugin tables and `RenderPrimitive::lights` are
  exported data. They stay original-owned until every reader/writer moves together; `DataMirrorList`-style mirrors
  are the pattern from RenderSystem U15.
- **Template catalogue.** U6 has 446 template functions and no direct exports of its own; its symbols exist because
  materials and the game instantiate them. It is ABI-sensitive and should follow RenderSystem's geometry units.
- **RenderSystem dependency.** 320 imports; RenderSystem still needs its original for private helpers and RTTI. A
  Render3DCore unit that calls one of those helpers is not standalone even when its exports are local.
- **Float determinism.** Camera, spline, bounds and multipass code are x87/SSE-order sensitive. Keep operand order
  from the assembly (the project already has `sse_lift.py` for the hard cases).
- **Concurrency.** `BackgroundLoadingThread`/`BackgroundResource` own a thread and a state machine; defer to U11 and
  test lifecycle separately.

## Cross-module notes

- **Render3DFoundation**: imports 108 Render3DCore exports; animation/geometry resources and `SplineResource`/
  `SplineDefinition` ownership must be split. Runtime spline maths (U2) belongs here; resource load/save can stay in
  Foundation.
- **Render3DExtension**: imports 134; decals/haze rely on scene traversal, camera and caches. Do not change cache
  ordering or singleton semantics without checking it.
- **RenderOpenGL / RenderDirectX9**: backends consume Display/Material/Geometry contracts through RenderSystem;
  Render3DCore's material and chunk units must not assume a specific backend's state model.
- **WaterSystem**: imports 80; if it needs material/chunk facilities beyond its local shell, prefer the shared
  RenderSystem contract over duplicating a runtime class.
- **trainz.exe**: 431 imports; the game is the main consumer of camera, scene graph, particles and primitives. A
  U8/U9 cutover needs an in-game check, not only a differential test.


## Wave 4 (2026-11-24)

The parallel wave 4 merged: U4 caches (129/129), U5a materials (241/374), U5b MultiPass (115/254),
U9b scene (200/209), U10 primitives (191/230), U11 statics/plugin entry (59/167), and the U1/U2/U3/U7/U8/U9
tails (+16). Module total **2500/2500** local, 562 forwarded.

New tests (all green): `diff_r3d_u4_rem` 1,102, `diff_r3d_u5a_rem` 14,909 (200 rounds), `diff_r3d_u5b_rem`
6,666, `diff_r3d_u9b_rem` 1,600 (200 rounds), `diff_r3d_u10_rem` 739, `diff_r3d_tails` 57,145 (5,000 rounds);
the existing 20 `diff_r3d_*` suites remain 0 mismatches. `diff_r3d_tails` needs a pristine
`KernelStandard_7c.dll` in its fixture (the original's `s_sqrtLUT` import is pointer-to-array).

Known partials carried into wave 5: U5a data tables/dtors/plugin factories/render paths (133), U5b render/display
and program init (139), U10 live-kernel paths (39), seven U9b methods that bridge private original RVAs, U11
plugin-entry helpers (8), 108 template/ITree/Line/StdMaterialPlugin exports, and the 69 small tails.


## Wave 5 (2026-11-24/25)

Wave 5 merged: U5a final (118 data/vtable/dtor/factory/render exports), U5b final (+91), U10 live paths
(39/39), U9b seven local definitions (six still call private RVAs), 108 template/ITree/Line exports, 43
tails2 and 27 tails. Module **2500/2500**, 163 forwarded. New tests: `u5a_final` 3,776, `u5b_final`
127,177, `tails2` 4,174, `templates` 30,852, `livepaths` 80,002; all 0 mismatches.

Wave 6 covers the last 163: U5b plugin/state (48), simple classes Camera/DebugRender/Tube/Transformation/
Primitive3D/ViewPoint/ViewPort/LightLoader (~76), tails3 (27) and the two material chunk paths + AutoTex
plugin vtable (4).


## Exports complete (2026-11-25)

All 2500 exports are local, 0 forwarders. U5b last 48, simple classes Camera/DebugRender/Tube/
Transformation/Primitive3D/ViewPoint/ViewPort/LightLoader 74, tails3 26, final 15 (MultiPass
SetTexture/DuplicateTexture/IsLoaded and the four OrientedBox helpers). New tests: u5b_last 160,
simple_rem 29,200, tails3 76,066, final15 10,712; every diff_r3d_* green.

At that milestone the module still used static imports and private lookups in the original. The
[cutover record](agents/cutover.md) tracks their removal.

## U9b cutover batch 12 (2026-12-29)

`Cell::Cull` and `Cell::AddAllToVisible` now walk partial and fully visible subtrees locally, with no
`Cell::stats` mirror. `Particle`, `ViewPortParticle` and `ParticleAlias` use the display frame through
`ViewPoint::CurrentFrame`. The subsequent runtime cutover moved the remaining portal calls and camera
constructors, plus the hidden geometry helpers, materials, dispatch tables and plugin registration.

## Win32 dispatch audit

`diff_r3d_u5b_final .` checks 25 loaded tables (403 slots), including the missing
OneTexture and four Bump pass overrides. The selector at `0x5faa0` queries
display feature 1 and uses the OneTexture fallback on rejection.
`diff_r3d_u7 . 100` checks 12 Light/DisplayLight tables, nested virtual calls,
operand order and x87 signaling-NaN handling. `diff_r3d_primitiveabi . 3`
checks 17 classes, including RenderPolygon's second table, volume and collision
dispatch and per-chunk material selection. The base zero-return at `0x79e0`
does not produce a floating-point return in ST0. Run with both RenderSystem
variants; the light getters must use the loaded dependency, not a second copy.

## JFP4.3

Win32 Release, `JFP_COHORT=jfp43b`, Render3DCore SHA-256 prefix `28cb106d1d99`
and map `64f6dfd65`. The [register](../tools/jfp/differences.tsv) keeps the
pre-fix controls. `jfp43` contains the intermediate camera-only cohort, not
the combined result. All 2,500 Core thunks stayed local. The fresh 19-module
inventory, maps, signatures, layout, RTTI and initialized ABI join passed their
integrity checks. Core still has 68 static RTTI candidates in 376 tables; that
is not a count of failed calls.

### Four confirmed port defects

- D029. The old U8 tolerance hid 105 words across 62 checks. Round 14 Orbit Y
  was `7fe00000` vs `7fc00000`; round 28 debug translation [14] was `7fc00000`
  vs `ffc00001`. Retain the SSE destination for the final position add and
  position times inverse rotation. Strict U8 rejected the old DLL. The 500-round
  repeat passed all 152,500 checks with each RenderSystem.
- D030. `505b0` and `513a0` follow parent offset `+10`, not children. The
  [dirty probe](../tools/jfp_dirty.cpp) warms root, parent, owner and child
  before each of three shape assignments on four volume classes. The old masks
  were `0 0 f f`, leaving the root at zero. Now `f f f 0`; the first box case
  computes X 3..5 and the last assignment reaches 13..19.
- D031. `522b4` marks the owner with `29` hex but passes `39` to descendants.
  The child and leaf cached X 2 and 5 survived a half-turn before correction;
  both graphs now report -2 and -5.
- D032. U3 and U3b previously counted 9,084 and 698 different words but did
  not fail. The `SetLocalVolume` test label also covered **reading back** an
  AABB through `6cc0 → d9f0`. Preserve x87 projected extents, SSE operand order
  in forward/inverse transforms, corner fitting and inverse rotation, and x87
  subtraction in debug bounds. After the forward correction the remaining
  1,902 U3 words localized to the inverse transform, including child aggregation.
  Separate 1,000-case direct controls each for `38a0`, `3af0`, `49780` and
  `49f40` (1/8/16 points) all matched. U3 now passes 141,000 checks, U3b
  79,000 **including payloads**. U3b's failing material control does not see
  completed geometry; initial debug box dimensions remain static evidence.

### Other controls and limits

`python -B tools/jfp_core.py pick volume dirty material sprite` produced five
equal separate-process traces (`jfp4/run-q4gcu54v`).

- [Picking](../tools/jfp_pick.cpp): actual camera, ViewPort and particle tree;
  a test leaf supplies its geometry slot using Jet's own ray/sphere intersection.
  Distinct roots, tangent, inside, behind, miss preserving outputs, ignore,
  distance limit and face words were checked. Center picked the nearer child
  at 5, then the parent at 11 after removal. A corner rectangle selected the
  aggregate only until detach. `+0` and `-0` near planes both skipped geometry.
  This is not a loaded mesh. `primitiveabi` separately passed 2,242 concrete
  checks under each RenderSystem.
- [Volumes](../tools/jfp_volume.cpp): sentinel output, child-only versus local
  hit flags, endpoint rejection, detach and cached versus recalculated spheres.
  Mip levels switch 4 → 5 immediately below and at 9. Foundation ObjectLOD
  projected index sequence `2231320`, hysteresis `0110320`. The camera and
  pixel scale are supplied; no GPU or asset LOD selection is inferred.
- `jfp0/runs/20270101T194748652288Z`: 25 successful modes with `jfp_run.py`,
  including U1/U1c, final15, U3/U3b, U5b final, U7/U8, U9a/U9b2/U9b remainder,
  U10/U11, simple remainder, live paths, primitives, Foundation bone and shadow,
  Water U8a/U9, RenderSystem U11 and graphics registration. U9b remainder and
  U11 also passed 22 and 277 standalone checks. The latter is registration,
  not full background loading. `jfp4/focused` repeats U5b final, U7 (100),
  U8 and primitives with local RenderSystem, and Foundation bone (32), shadow
  (12) and both Water controls with the new Core staged as a dependency.

## JFP5.10 culling

Win32 Release 61388, `jfp510-kpi0yy68`. Only Core changed from
`jfp59-se3uag70` (`28cb106d1d99` → `2d5aa2ff3b3b`). Two precision
defects found while following the [viewport cost](jfp/Game.md#viewport-cost):

- **D064.** The particle AABB tests at `505f0` and `50650` use
  `AxisAlignedBox::IsWithin(planes)` (`e2c0`). `e31c/e320` add X, Z,
  then Y. The old X, Y, Z order loses 0.0001 before the ±4096 terms
  cancel. On the sixth plane the original accepts equality, the old
  port rejects. `diff_r3d_u1` failed once in 14,501 checks
  (`20270102T052134169779Z`); the identical input now passes.
- **D065.** `Particle::GetModelView` (`4e250`) calls rotation `1af00`
  and multiplication `1ab30`. Retail doubles X **before** multiplying
  by X and W. With X=W=2^-75 and an in-place identity view, old output
  at +18 hex was `00000000`, retail `00000001` (`diff_r3d_u9a`,
  `20270102T052307461432Z`). The final test also fails on the old
  DLL with two competing NaN payloads: the last product of rows 1–3
  must multiply view Y by model Y, not vice versa.

The old scalar wrappers expanded the local multiply to 840 instructions
against 205 in retail. Compute four independent columns together, in
Y/W/Z/X order on row 0 and W/Z/X/Y thereafter. This intentionally uses
packed SSE in place of scalar SSE with the same per-lane rounding,
unaligned loads before any store and no FMA. MSVC reordered commutative
intrinsics, so the Win32 implementation fixes the destination registers.
On 10,000 additional in-place cases (zeros, subnormals, infinities,
mixed NaNs and random words), mismatched words fell from 286 including
27 non-payload differences to **0/160,000**. This is not a test of
unmasked SIMD traps or x64.

Isolated exported-call medians in ns, nine alternating batches of
160 × 1,024 identical finite inputs per side; all outputs compared
before timing, 243 boxes accepted. Retail and local in the same process:

| Method | Retail before | Local before | Retail repeat | Local fixed |
|---|---:|---:|---:|---:|
| IsWithin | 8.339 | 4.701 | 8.396 | 4.752 |
| GetModelView | 26.659 | 142.531 | 26.740 | 23.427 |

`20270102T052624832988Z`: U1, U3b, U8, U9a, U9b, U9b2, U9b remainder,
simple remainder and live paths passed 1,170,176 differential checks,
including 346,131 U9a. U9b remainder passed 22 standalone checks.
Inventory, map, signatures, ABI, layout, RTTI and separate retail/solo
loads passed with no new discrepancy counts. 2,500 exports, no forbidden
imports or IAT jumps; the prior static/name/RTTI review counts remain
25/155, 32/155 and 68/376. Not evidence of all-slot equivalence.
Neither arithmetic edge was demonstrated to cause a long game frame.

## JFP5.13 bounds cost

In [matched WGL bins](jfp/Game.md#sampled-frame-cost), local Core
accounted for the largest positive CPU difference. Use actual loaded
hashes, Win32 maps and instruction ranges, not nearest exports. The
local `Particle::Cull` inlines model-view work; the retail body calls
`4e250`. Grouping Cull, that model-view path and its matrix/rotation
helpers gave **lower** sampled local cost in both orders. Do not rank
individual functions without accounting for inlining and shared bodies.

For `ParticleBoundingVolume::SetOrientationChanged`, retail `52108`
tests the sphere-dirty mask `0x02`. If clear, `52224` and `5224c` call rotation
`4be00`; parent, self and descendant flag updates follow at `52295`.
Fixed `315c0` calls `30ff0` twice. The recompute path has 21 calls to
scalar helpers plus 41 per rotation, **103** in total. `AddSS`,
`DivSS`, `MulSS` and `SubSS` (`4ec60`, `4ec80`, `4ed40`, `4ef40`)
return via a single-precision store and x87 load. Retail performs
scalar SSE arithmetic directly. These four shared addresses account
for 0.542/0.539 ms per internal frame in the two local runs, **not**
an estimate of time saved or proof of a particular caller.

For `SetChildDirtyFlags`, retail `51fb7` reads the child volume at
+4c; local `31588` calls `270b0`. The latter also names other getters.
Count the recursive body and this shared address separately. Local
recursion alone sampled lower, so charging every getter hit to that
loop would be misleading.

Isolated `jfp513-8x0i1l2n`: U3 fixture, retail `2a2ddc2222b4` and
fixed `2d5aa2ff3b3b` on the same inputs. `diff_r3d_u3` logic, 500
rounds, **141,000 checks, zero mismatches**. Compare all 255 volume
records after one call, including exact flags and changed centers.
Use identity to a half-turn about Z, position (1,2,3), centers
(i+2,−4,9). Alternate side order for 11 batches. Per batch: 128
passes over 255 independent clean leaves or 2,048 passes for the
other cases. Tree is a complete binary tree of 255 nodes, root call
only. Median ns per leaf or per whole tree, not in-game timings:

| Operation | Retail | Fixed |
|---|---:|---:|
| Orientation, recompute sphere | 16.106 | 257.503 |
| Orientation, sphere already dirty | 2.808 | 2.438 |
| Mark descendants with 0x39 | 598.926 | 674.023 |
| Orientation, recompute root and mark descendants | 632.520 | 948.242 |

Skipping recomputation removes the leaf penalty. This localizes an
optimization candidate, not an arithmetic discrepancy. Preserve SSE
operand order, NaN payloads, signed zero, intermediate rounding and
dirty propagation in any change. No production code change here.

## JFP5.14 bounds rotation

`2b173e947d`, Win32 Release `jfp514-wiyo8m_1`. Replace the two
implementations of retail `4be00` with one packed SSE transform for
particles and bounds. Each lane preserves its scalar products, operand
order and grouping. Read and write only the three vector components.
`52100` and `522d0` share the clean-sphere path: subtract the old
position, invert using Y/W/Z/X squared accumulation and subtraction
from negative zero, rotate twice, then add with the new position as
the left operand. Keep the two dirty masks and child propagation
distinct. The compiled `30d20` path contains no calls before `30fdd`;
it replaces [103 scalar helper calls](#jfp513-bounds-cost). No change
to the separate ray inverse, the grouped sphere-local transform or
the public ABI.

Run the same `fe465026fffd` microbenchmark before, after, after,
before. Medians in ns across 22 batches per local build and 44 retail
batches. These are isolated costs, **not** per-frame improvements.

| Operation | Retail | Before | After |
|---|---:|---:|---:|
| Orientation, recompute sphere | 16.262 | 257.812 | 15.005 |
| Orientation, sphere already dirty | 2.560 | 1.869 | 1.902 |
| Mark descendants with 0x39 | 601.538 | 681.860 | 677.246 |
| Orientation, recompute root and mark descendants | 616.309 | 934.302 | 685.767 |

`diff_r3d_u3` adds six exact comparisons for a subnormal, signed zero,
competing NaN payloads and a zero norm, testing each rotation direction
with a clean sphere. Separate raw-word stress: 100,000 inputs per
setter per local build against retail, including infinities and
signalling NaNs, no differing volume records. No original calculation
was failing this comparison; this is a performance change.

`20270102T102111455493Z`: U3, U3b, U8, U9a, U9b, U9b2, U9b remainder,
simple remainder, live paths and U11: 1,357,721 differential checks
and 299 standalone checks (U9b remainder and U11), zero mismatches.
Inventory: 2,500 Core exports, no forbidden original imports or IAT
jumps. Map, signatures, live ABI, layout and RTTI checks ran with
unchanged Core static/name/RTTI difference counts 25/155, 32/155 and
68/376. Not an all-slot equivalence claim. See the [game comparison](jfp/Game.md#bounds-replay).

## JFP5.15 residual cost

Retail `2a2ddc2222b4` vs optimized `30a3a4bc148f`, isolated Win32
Release 61388, same U3 loader and records. Private `jfp515-n44gbmr5`,
fixture `jfp515-t8o3a4ok`. Pilot `36992b14db45` followed by longer
batches `29fc97d44503` because short timings varied. Tables: median
ns per operation across three processes × 15 alternating-order pairs
in the longer run. Not normalized to cycles. Do not subtract timings
of different inputs to estimate exclusive time.

Check all 255 AABB records before timing, including flags and object
links. Validate then normalize the side-specific vtable pointer;
compare transformed boxes and test plane decisions. Warm each batch
with eight operations. Tree flag and merge batches use 4,096 calls;
whole-tree recalculation 256; nonempty leaf, direct transforms and
child orientation miss 32,768; other cases 262,144. Identical inputs
on both sides. [Game estimates](jfp/Game.md#residual-core-samples)
are independent of these synthetic shapes.

### Dirty propagation

JFP5.15.2: retail `51fa0` follows head +14 and sibling +1c, loads
volume +4c directly, ORs the flags and recurses. Local `30fe0` calls
`270b0` at `30ff8` and recurses at `31002`. Parent walks `51f70`
and `310c0` follow +10. Verify mask `39` hex, preserving `400` hex
and excluding the starting node. Fan, complete binary tree and chain
all have 254 other nodes.

| Operation | Retail | Local |
|---|---:|---:|
| Fan | 576.660 | 569.409 |
| Binary | 656.592 | 723.169 |
| Chain | 1027.466 | 1017.749 |
| Chain toward root | 339.795 | 330.981 |
| Binary initially marked | 655.322 | 727.856 |
| No children | 2.732 | 2.728 |

The binary case was slower in 45/45 pairs, but not every topology
showed a penalty. All timed iterations reapply the same mask after
warmup; the initially marked case checks idempotence, **not** the
cost of first invalidation. An already dirty child does not prove
its descendants are dirty. No early-out or traversal change.

### Bounds updates

JFP5.15.3: `50900` first merges children via `52bf0`. A nonempty
local OBB adds `4eb70` → `38a0` and AABB projection `d9f0`. Local
`2cbd0` calls `2f310`, then `2fe80` jumps to `28f20`, which builds
the matrix at `2a700` and calls `258f0`. Use position `(i%7,2,-1)`,
quaternion `(0,0,0.6,0.8)`, local center `(1,2,-3)`, identity axes
and extents `(2,3,4)` or an empty box. Force mask `08` for box only,
`38` for box and world pose. Whole-tree calls include applying the
mask to all descendants, setting the root bits and demanding its box.

| Operation | Retail | Local |
|---|---:|---:|
| Cached box | 2.407 | 2.950 |
| Merge 254 cached children | 1006.616 | 869.092 |
| Empty leaf | 5.054 | 5.827 |
| Nonempty leaf | 23.990 | 177.478 |
| Nonempty leaf, pose dirty | 42.300 | 250.925 |
| Empty binary tree | 2142.578 | 2309.766 |
| Nonempty binary tree | 7794.922 | 46282.422 |
| Nonempty binary tree, pose dirty | 13192.578 | 66145.703 |

The large penalty requires actual transformed geometry in this
comparison. It is not reproduced by merging cached children alone.

### Arithmetic and planes

JFP5.15.4: `52570` uses the parent orientation and `4fe60` before
four x87 copies. Local `305d0` uses 16 `MulSS`, eight `AddSS` and
four `SubSS` calls on the child path plus four `X87Copy` calls.
Root and cached controls avoid quaternion multiplication. Retail
`38a0` executes 36 scalar multiplies and 27 adds directly. Local
`258f0` and its `22c90` lambda perform these through 63 helper calls
across the center and three axes. The last axis has a different Y
sum order. The shared `4e180/4e1a0/4e260/4e460/4e480` sample bucket
includes unrelated callers; its 0.42849 ms is **not** potential savings.

| Operation | Retail | Local |
|---|---:|---:|
| Cached orientation | 2.752 | 2.750 |
| Child orientation miss | 15.860 | 98.679 |
| Root orientation miss | 3.730 | 8.054 |
| Child position miss | 7.951 | 10.331 |
| Root position miss | 3.726 | 6.514 |
| Matrix3 OBB transform | 7.581 | 128.403 |
| Particle OBB local to global | 23.593 | 317.810 |
| Six positive normals | 6.992 | 7.690 |
| Six fixed sign patterns | 8.078 | 7.524 |
| Varying signs across 128 frusta | 11.239 | 23.292 |
| Reject first | 2.662 | 2.548 |
| Reject last | 11.238 | 23.271 |

The direct OBB test resets the box before each call. Its Matrix3
is a quarter-turn about Z, translation `(5,-6,7)`. The particle
test uses cached world fields. Timings include input reset; these
are separate call sites, not nested measurements.

`AxisAlignedBox::IsWithin` retail `e2c0` uses sign branches, local
`6250` uses conditional moves selecting addresses before the loads.
Test a unit cube, absolute normal `(0.5,0.25,0.75)`, threshold 1
or 2 for rejection. Fixed patterns use the plane index as sign
bits; varying patterns use `(37*i+13*j) XOR (i>>(j%4))` for frustum
i and plane j. First/last rejection uses fixed signs. Fixed-sign
timings varied between processes and do not show a universal slowdown.
The varying-sign case was slower in 37/45 pairs. Sign distributions
in the game were not captured.

### Residual cost decision

JFP5.15.5: `20270102T124052361614Z` U1, U1c, U3, U3b and U9a:
607,638 checks, no mismatch. The six-plane test has the clearest
method-specific game excess. Test its code generation first, keeping
the [D064 cancellation case](#jfp510-culling) and rejection order.
The next separate targets are the Matrix3 OBB transform and child
global orientation. Preserve SSE operands, NaN and x87 behavior.
No evidence to skip work or change algorithms. D068 remains open;
no production changes or JFP6 decision.
