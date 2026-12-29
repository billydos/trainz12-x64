# U9b wave 4 `scene remainder`: report

Wave 4 results: all 34 scene exports in this slice gained local definitions. At that point U9b was 200/209
local; the remaining nine were `SkeletonModifier`/`BoneBlender` methods of U9b2.

- `diff_r3d_u9b_rem.exe <dir> 1000` -> `8000 checks, 0 mismatches`
- `diff_r3d_u9b.exe <dir> 1000` -> `2060 checks, 0 mismatches`
- `diff_r3d_u9b2.exe <dir> 1000` -> `82726 checks, 0 mismatches`
- `diff_r3d_u3.exe <dir> 1000` -> `282000 checks, 0 mismatches`
- `diff_r3d_u3b.exe <dir> 1000` -> `158000 checks, 0 mismatches`
- `diff_r3d_u8.exe <dir> 1000` -> `155000 checks, 0 mismatches`
- `python tools/check_exports.py build32-r3d-u9b/Release/Render3DCore_7c.dll D:/trainz12-decomp/exports/Render3DCore_7c.tsv`
  -> `DLL 2500 exports, TSV 2500; missing/wrong 0, extra 0`; the merged implemented list has 1794 names.

## Wave 4 files

- `src/jet/graphics/Render3DCore_7c/U9bRem.cpp` - the new bodies: ReferencePoint, Cell statistics/tree operations,
  Portal `Enter`/`Leave`, PhysicalPortal `Cull`/`IsBackfacing`/`CreateCamera`, Mirror `Cull`, VirtualPortal/Mirror
  state, Corona's cache, and the seven RVA bridges.
- `src/jet/graphics/Render3DCore_7c/implemented.d/u9b_rem.txt` - 34 names (the ReferencePoint ones are aliases to
  the helper class; `stats` and `cache` are data).
- `src/jet/tests/diff_r3d_u9b_rem.cpp` - own vs original ReferencePoint, Cell stats/tree and PhysicalPortal camera
  scenarios on seeded buffers.
- `src/jet/include/jet/Render3DCoreScene.h` - edited: `Cell::Stats`, `GetStat`/`GetStats`/`Reset`/`ResetAll`,
  `AddAllToVisible`/`InsertParticle`/`RemoveParticle`, `static unsigned int* stats`; `Corona::cache`; the
  `ParticleFXCache` forward declaration. No layout changed.
- `src/jet/graphics/Render3DCore_7c/Cell.cpp` - edited: the delegated constructor increments our stats block; the
  old forwarding stubs were removed.
- `src/jet/graphics/Render3DCore_7c/Portals.cpp` - edited: only the state/ctor bodies remain; the camera/display
  bodies are gone from this file.
- `src/jet/graphics/Render3DCore_7c/implemented.d/u9b_scene.txt` - edited: the ReferencePoint copy constructor and
  destructor now alias the exact helper bodies.

No file outside U9b was edited.

## Current bodies (batch 12, 2026-12-29)

| class | names |
|---|---|
| `ReferencePoint` | default/full/copy ctors, assign, dtor, `Get/SetName`, `Get/SetPosition`, `Get/SetOrientation`, `GetSubNames` (12/12) |
| `Cell` | `Add`, `Remove`, `ObjectMoved`, `InsertParticle`, `RemoveParticle`, `GetStat`, `GetStats`, `Reset`, `ResetAll`, `stats`, `Cull`, `AddAllToVisible` (12/12) |
| `Portal` | `Enter`, `Leave` (20/20) |
| `PhysicalPortal` | `Cull`, `IsBackfacing`, `CreateCamera`; `Traverse`/`Enter`/`Leave` are RVA bridges (18/18) |
| `VirtualPortal` | `CreateCamera` (RVA bridge; the rest was already local) (12/12) |
| `Mirror` | `Cull`, `CreateCamera` (12/12) |
| `Corona` | `cache` data (6/6) |

Four local exports in `U9bBridge.cpp` still call `Render3DCore_7c_orig.dll + RVA`:
`PhysicalPortal::Traverse` 0x53f30, `Enter` 0x542d0, `Leave` 0x54690 and `VirtualPortal::CreateCamera` 0x75c10.
The physical portal bridges copy portal state back. `Cell` no longer mirrors statistics from the original.

## Facts established

### ReferencePoint

The U9a header's inline bodies are not the original's. The exports are aliased to `Jet::U9bRemRefPoint` members:

- default ctor writes only `name = 0`; position/orientation stay uninitialised (the inline body zero-initialises
  them, hence the separate definition).
- full ctor: sets `name = 0`, refcounts the source node (`PStringCache::Lock`, `node->refs++`,
  `cache->liveRefs++`, `Unlock`), then `fld/fstp` for all three position and four orientation floats.
- copy ctor: refcounts the name (a constructor must not destroy the destination), copies position with MOVs, then
  `fld/fstp` for the whole quaternion (`+0x10..+0x1c`).
- assignment: destroys the old name, refcounts the source, then `fld/fstp` for all seven floats.
- `SetName` destroys and refcounts; `SetPosition`/`SetOrientation` use `fld/fstp`, so a signalling NaN is quieted
  exactly as in the original.
- `GetName`/`GetPosition`/`GetOrientation` return `this`, `+4`, `+0x10`; `ReferencePoint::GetSubNames` is the same
  function as `AttachmentPoint::GetSubNames` (aliased, not duplicated).

### Cell statistics

The exported `stats` symbol is a 4-byte pointer and the original treats the following words as one array. Ours is
the head of an ordered `.data$r3dcstats` block of 19 words: `[0]` live particles, `[1]` cells constructed, `[2]`
particles ever inserted, `[3..18]` cull counters. `GetStat(i)` reads `(&stats)[i]`, `GetStats()` returns `&stats`,
`Reset()` clears 3..18, `ResetAll()` clears 0..18. The local `Cell` constructor increments `[1]` and `[2]`.

### Cell tree operations

`CellNode` is 0x4c bytes: parent +0, two children +4/+8, cell +0xc, split value +0x10, axis +0x14 (-1 leaf),
`FastDynamicArray<Particle*,13>` +0x18, depth +0x1c, subtree counter +0x20, count +0x24, cull state +0x28,
AABB +0x30..+0x44, flags +0x48.

- `InsertParticle`: bounding-volume vtable slot 6 (`+0x18`, OnChildAdded) with the particle, then (leaf only) the
  0x1d760 grow rule, list add, `node->count++`, `cell->particleCount++`, `stats[0]++`.
- 0x1d760 grow: recalculate the volume when `dirtyFlags & 8`, then min/max with the original's comparison
  direction (`COMISS`/`JBE`: a NaN keeps the node's value); an empty node copies the six floats with x87.
- `RemoveParticle` (batch 11): remove one matching entry per node. Walk back up the parent chain and
  search the opposite subtrees using the starting node's center (0x1d1c0, 0x1d220, 0x1d290). On a split
  plane neither child is searched. Otherwise visit the far child only after a hit in the near one.
  Then notify slot 5 (`OnChildRemoved`), rebuild if the root is a leaf, and decrement the cell and live counts.
- `CalculateExtents` (0x1d850): union the remaining particles' current AABBs in chunk order, intersect
  with the previous bounds and set flag 1. An empty leaf resets to zero instead of dereferencing the
  nonexistent first particle at 0x1d8a4.
- `Add`: reads `particle+0x24` (Particle's cell node), moves the particle out of the old cell when needed, then
  `InsertParticle` and stores the returned node. `Remove` returns `oldCell == this`, not "particle was found".
- `ObjectMoved`: slot 5, grow, and when the node changed 0x1d1c0 + list add + count++ (no cell/stats counter).

### Cell visibility (batch 12)

`Cell::Cull` (0x1c040) adds the cell to the view, skips empty leaves and rejects outside nodes. Partial
nodes use the cell's FIFO ring and the checked particle walk. A partial leaf with more than 20 particles
can split when `subCount < 18` and the split counter is below 30. Newly split children wait until the
next pass. `Cell::AddAllToVisible` (0x1c8e0) drains a fully inside subtree on a separate FIFO without
reclassifying descendants. Both queues push child 1 first when the near-plane center lies below the split
coordinate, child 0 first otherwise.

Only the full walk with `portalState` set uses the unchecked path. Both paths test `IsVisited` first.
The checked path then requires `CheckVisible`. Accepted particles run `GetModelView`, `Cull`, `SetVisited`
in that order. On checked split nodes, distribution follows each entry, even visited or rejected ones.

### Portal Enter/Leave

`enterCount` (`+0x12c`) is incremented/decremented. The cache manager is `*(RenderKernel**)(ViewPort+0x18) + 0x6c`
(ViewPort's kernel is at Layer +0x18; the manager sits at kernel +0x6c). `RenderingCacheManager::Enter/Leave` gets
the caller's `Display*`, the `ViewPort*` and `stencil && enableStencilMode`. `Matrix4&` and the two counters are
unused.

### PhysicalPortal camera state

- `IsBackfacing`: identity view -> `Particle::GetModelView`; `f2 = (m8+m0)*0 - m4`, `f3 = (m9+m1)*0 - m5`,
  `f4 = (m10+m2)*0 - m6` (SSE operand order kept); dot = `(cam.z-port.z)*f4 + (cam.y-port.y)*f3 +
  (cam.x-port.x)*f2`, back-facing when the dot is negative.
- `CreateCamera`: writes the identity, adds the portal's cell position (`cellNode->cell`, +0x2c) as
  `m12=x+z*0+y*0`, `m13=y+x*0+z*0`, `m14=z+x*0+y*0`, then the negated destination position as
  `m12 = -dx + (-dz*0) + (-dy*0) + m12`, `m13 = -dy + (-dx*0) + (-dz*0) + m13`,
  `m14 = -dz + (-dx*0) + (-dy*0) + m14`. The `void* data` parameter is the output Camera memory; null returns null.
  The constructor is the still-forwarded export `??0Camera@Jet@@QAE@ABV01@PBVVector3@1@ABVMatrix4@1@@Z` (RVA
  0x182a0), resolved from the original with `GetProcAddress` so the import table stays free of names we export.
- `Cull`: the non-reenterant stamp uses `ViewPort::GetTraversalNumber()`; then `ViewPoint::AddPortal(this, m, 0)` and
  `Particle::Cull`. `Mirror::Cull` is the same with flag 1 and its own backface check.

### ViewPoint

`ViewPoint::CurrentFrame` reads `renderKernel->GetDisplay()->GetCurrentFrame()` for the last-culled
frame stamps in `Particle`, `ViewPortParticle` and `ParticleAlias` (including its target).

## Test

`diff_r3d_u9b_rem` runs four scenarios per round with both modules:

1. ReferencePoint on seeded buffers: default ctor, full ctor, copy, assign, getters/setters, `GetSubNames`, and
   awkward float rounds (signed zero, infinities, quiet/signalling NaNs) every seventh round. The record compares
   raw bytes including the untouched tail of the default-constructed object.
2. Cell statistics: `ResetAll`, two constructors, `Reset`, all 19 words.
3. Cell tree: two particles with random/awkward positions, Add (twice), Remove, re-Add, Remove the other, node
   count/AABB/list effects, `particleCount` and `stats[0]`.
4. PhysicalPortal camera: the portal is added to a source cell (so the source-position path is taken), then the
   backface bool, warp matrix and the whole constructed Camera are compared for both a data buffer and a null
   buffer, against the original constructor.

Before the random rounds, `diff_r3d_u9b_rem` compares cell transfers, split trees, `ObjectMoved`, and
multi-chunk leaves with stale bounds. It checks final detach separately on the local module.

```
cmake --build build32 --config Release --target Render3DCore_7c diff_r3d_u9b_rem
copy build32\Release\Render3DCore_7c.dll testdir-u9\
copy build32\Release\diff_r3d_u9b_rem.exe testdir-u9\
testdir-u9\diff_r3d_u9b_rem.exe testdir-u9 1000
```

The main `src/jet/CMakeLists.txt` foreach list needs `u9b_rem` added at integration so the target exists in the
normal build; this unit did not edit it.

## Remaining

The four portal RVA bridges above and the original camera constructors used by the portal and mirror paths.
