# Render3DCore_7c cutover: removing the runtime dependency on the original
Status 2026-12-29. The export layer is complete (2500/2500, 0 forwarders). This note tracks the remaining
runtime links: every place that resolves a name, address or vtable from `Render3DCore_7c_orig.dll`.

Inventory: `python tools/r3d_cutover_inv.py` (names and RVAs) and `python tools/r3d_dyn_inv.py` (all lines that
mention the original module). The current DLL has **no static imports** from the original; everything left is a
dynamic lookup.

## Batch 1 (2026-11-27): cross-unit calls replaced with local calls

These call sites went through the original only because the owning unit was written later. They now call the
local implementation directly:

- `Particle.cpp`: `BvConstruct`, `BvConstructCopy`, `BvAssign`, `BvSetPositionOrientationChanged`,
  `TransformBox`, `InverseTransformBox`.
- `Camera.cpp`: the three bounding-volume notification helpers.
- `Light.cpp`: the bounding-volume notification helpers (the four-argument one was dead code).
- `ParticleBoundingVolume.cpp`: `TransformOrig`, `InitOrig`, `MaximizeOrig`.
- `ParticleAxisAlignedBoundingBox.cpp`, `ParticleOrientedBoundingBox.cpp`: aligned-box conversion and maximize.
- `ViewPort.cpp`: embedded `ViewPoint` assignment/destruction (includes `SimpleRemain.h`).

Two real argument-order bugs were found and fixed while doing this. `Camera::SetPosition`,
`Camera::SetOrientation` and `Camera::SetReferenceFrame` passed `(next, previous)` into helpers whose local
bodies expect `(old, new)`, so the embedded volume moved by the wrong delta (the camera fields themselves were
correct, which is why the byte comparison of the camera never saw it). The original resolves the callee as
`SetPositionOrientationChanged(bv, oldPos, newPos, oldQ, newQ)`; the callers now pass that order.

`OrientedBox::Init` is protected, so `Render3DCoreOrientedBox.h` gained a small `OrientedBoxAccess::Init`
adapter instead of another friend declaration.

`Cell::Cell` (0x1001bd20) is local now: the 0x4c node, the stats increments and the private
`CellAxisAlignedBoundingBox` (0xdc, only `RecalculateAxisAlignedBoxVolume` overridden).

Batch 2 (same day) made eight `Camera` entries local: `Translate`, both `Rotate` overloads, both `SelfRotate`
overloads, `Perspective`, `UpdateCachedViewTransform` and `AlignToTarget`. `diff_r3d_u8` now compares the bounding
volume through the pointer at camera+0x4c, calls `UpdateCachedViewTransform` directly and reports NaN-payload-only
float differences separately (the local `AlignToTarget` matches the original except for NaN payloads). The
remaining six Camera entries are `GetClippingPlanes`, `Cull`, `Orbit`, `UpdateViewCone`,
`UpdateGlobalViewTransform` and `RenderDebug`.

`tools/r3d_mutate.py` is the mutation self-check: it patches one catalogued line, rebuilds the module, runs the
tests that should notice, and reports KILLED/SURVIVED after restoring the source and DLL. The first run found
three real test gaps (camera volume deltas, particle volume deltas, the cell extent copy); the tests and the u8/u9a/
u9b_rem fixtures were extended until all of them are killed.

Tests must now accept that objects built by our constructors carry our vtable words, and that the local box
math differs from the original only in NaN payloads. The affected tests now

- mask dwords that point into either module image (own vtable, the embedded volume's Sphere vtable),
- report NaN-payload-only float differences separately (u3, u3b),
- scan vtables over the module's `.text` range instead of `VirtualProtect`-based executability (u10).

Result: all 35 `diff_r3d_*` suites pass. u3 reports 1961 NaN-payload-only differences, u3b 117, everything else
0 mismatches.

## What is still forwarded (by symbol)

| File | Exports | Notes |
|---|---:|---|
| `SimpleRemainCamera.cpp` | 3 | the three portal/warp `Camera` constructors |
| `U9bBridge.cpp` | 4 | original RVAs for `PhysicalPortal::Traverse/Enter/Leave`, `VirtualPortal::CreateCamera` |

Batch 3 (2026-12-03) removed the four `BatchCalculateDiffuse` forwarders (`AmbientLight`, `OmniLight`,
`ParallelLight`, `SpotLight`; `CubeMapLight`'s empty override was already local). The bodies are transcriptions
of 0x10008250 / 0x100426c0 / 0x1004d9e0 / 0x10070800 in `Light.cpp` and `PointLights.cpp`, including the
+0x180/+0x1a8 lighting-begin caches, the 0x10008c10 3x3 product helper, the LUT-seeded x87 square root and
msvcr80's `_CIpow` (through `RenderSystem_7c/LegacyPower.h`). `diff_r3d_u7` exercises them: 80,000 checks,
0 mismatches over 500 rounds.

Batch 4 (2026-12-15) made the remaining six `Camera` entries local (0x100146c0 `GetClippingPlanes`, 0x10014e70
`Cull`, 0x10015540 `Orbit`, 0x10016040 `UpdateViewCone`, 0x10016d70 `UpdateGlobalViewTransform`, 0x1001a460
`RenderDebug`) and `Camera.cpp` resolves nothing from the original any more. `ResetViewCone`, `GetClippingPlanes`
and `Orbit` share one `RebuildOrientation` transcription of the quaternion rebuild; `UpdateGlobalViewTransform`
uses a copy of the 0x1001af00 quaternion-to-matrix helper (`Particle.cpp` has the U9 twin) and adds the bounding
volume's global position to the +0x30 row; `Cull` bumps `Element::currentVisited` on the root path and drives the
root's `SetVisited`/`SetLastCulledFrame`/`Cull` virtuals; `RenderDebug` builds the twelve frustum lines from
`Plane::Intersect` pairs (near/four side pairs/far) and draws them through `Display::DrawUser` with the alpha
blend/mode/lighting save-restore around it (the mode bits come from the render state block +0xa1, as in the
original). `diff_r3d_u8` grew fixtures for both: the scene root and the display are recording fakes and every
virtual call, draw parameter, vertex, state bit and the visit-mark delta is compared, with the projection mode
rotating through the three `UpdateViewCone` branches. 20,200 checks, 0 mismatches over 500 rounds (234
NaN-payload-only differences). `tools/r3d_mutate.py` gained six entries covering the new bodies (clipping edge
t, near-plane normal, the conjugate, the orbit tangent, the cull frame offset, the draw parameters); 11/11
killed.

Batch 5 (2026-12-15) removed the seven `ViewPort` forwarders (`RenderLayer`, `Begin`, `End`, `Render`, `Update`,
`GetElementAt`, `GetAllWithin`): `ViewPort.cpp` resolves nothing from the original any more. The hit tests use
msvcr80's `__RTDynamicCast` with per-module RTTI descriptors (ours via `typeid`, the original's at image RVA
0xc1260/0xc127c for its own objects). See MODLOG "Render3DCore_7c U8 cutover batch 5".

Batch 6 (2026-12-29) removed `DebugViewPort::Update` and `Render` from the forwarders. The U8 differential
test compares traversal, the copied visible list, stencil state, per-element debug draws and the source frustum.

Batch 7 (2026-12-29) removed the eight `Bones.cpp` forwarders. `diff_r3d_u9b2` compares influence
callbacks, insertion order on the host and individual bones, and rebinding to a new particle tree.

Batch 8 (2026-12-29) removed the `SplineSegment::GetRatio` forward. Only the length added to the running
total is rounded to float. `diff_r3d_tails2` compares the unrounded return and `diff_r3d_u2` uses virtual slot 2.

Batch 9 (2026-12-29) removed `ParticleStructure`'s three forwarders. The U9a test covers both attachment
enumerators, including retail objects, and checks reference-frame selection and reset against the original.

Batch 10 (2026-12-29) removed the three `Particle` forwards. The collision walk tests each surviving
child with the world ray and the best distance so far. `SetCell` uses the local scene operations.

Batch 11 (2026-12-29) replaced the private `CellNode` calls at 0x1d1c0 and 0x1d850. Removal from split
trees and rebuilding leaf bounds are local.

Batch 12 (2026-12-29) moved `Cell::Cull` and `Cell::AddAllToVisible` to `U9bRem.cpp`. Partial and full
subtrees now update local `Cell::stats` without copying the original's block. `ViewPoint::CurrentFrame`
reads the display frame for `Particle`, `ViewPortParticle` and `ParticleAlias`. The four portal bridges
and three camera constructors above are separate dependencies.

## What is still forwarded (by address or vtable)

- `Particle.cpp`: `AabbVftable`, `BvBaseVftable`, `BvTable` (vtable slot reads) and the `ParticleBoundingVolume`
  vtable words used by `BvCreateInstance/BvDelete`.
- `U5aFinal.cpp`: the static texture-stage descriptors at their original RVAs (4).
- `MultiPassState.cpp`: `Vtable(name)` resolves the original class vtables through `GetProcAddress`.
- `U5aRem.cpp`: the four cache `Add` bodies and the four cache singletons (`OriginalProc` + `OriginalData`).
  The local `Add` bodies exist; the differential test hooks the original's `Add`, so it has to be rewritten
  before this switches to the local singletons.
- `U11Plugins.cpp`: two constructor-less plugin helpers and the shared program-registration helper at 0x60050.
- `RenderPrimitive.cpp`, `RenderPolyline.cpp`, `Polygon2D.cpp`: comments only; no code path left.

## Suggested order

1. ~~`SplineSegment::GetRatio` precision and forward.~~ Done (batch 8).
2. ~~The `ParticleStructure` three methods.~~ Done (batch 9).
3. ~~`Particle::TestCollision/TestCollisionGeometry/SetCell`.~~ Done (batch 10).
4. ~~`Camera` six remaining; all are local-file methods and `diff_r3d_u8` already builds the fixtures.~~ Done
   2026-12-15 (batch 4).
5. ~~`ViewPort` seven and `DebugViewPort::Update/Render`.~~ Done (batches 5 and 6).
6. ~~`Bones` eight.~~ Done (batch 7).
7. ~~The four `BatchCalculateDiffuse` bodies; `u7` has the fixture.~~ Done 2026-12-03 (batch 3).
8. ~~`U9b` cell tree and visibility.~~ Done (batches 11 and 12). Portal traversal, display state and camera paths remain.
9. Vtables/data: `MultiPassState`, `U5aFinal` descriptors, `U5aRem` caches (rewrite the cache test first),
   `U11Plugins`.
10. Re-run `python tools/compare_vtables.py <orig> <ours>` after every link change.
