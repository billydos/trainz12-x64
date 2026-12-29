# U9b2 `modifiers`: report

Status: **64/64 local**. The first 55 exports cover object state, arrays and wrappers. The secondary-base
`SkeletonModifier::Update` override and the eight batch 7 methods are listed in `implemented.d/tails2.txt`.

## Files

- `src/jet/include/jet/Render3DCoreBones.h` - `BoneModifier`, `BoneBlender`, `SkeletonModifier`. Layouts and the
  overload/vtable order are static-asserted against the original vftables at RVAs 0x7e36c, 0x7e3d0/0x7e400 and
  0x7e428.
- `src/jet/graphics/Render3DCore_7c/Bones.cpp` - object lifetime, the priority-sorted `BoneModifier` array of a
  `BoneBlender`, the `SkeletonModifier` blender array (built from the `b.` particle children) and the wrappers over
  those arrays, influence blending, modifier insertion and particle switches.
- `src/jet/tests/diff_r3d_u9b2.cpp` - own vs original, raw byte compare for the value fields, list-order compare by
  priority, vtable-slot identity checks; 1000 deterministic rounds with an awkward (signed zero/inf/NaN) round every
  seventh.
- `src/jet/graphics/Render3DCore_7c/implemented.d/u9b2_modifiers.txt` - 55 mangled names, newly implemented only.

## Implemented (64)

| class | local/total | names |
|---|---:|---|
| `BoneModifier` | 18/18 | 5 ctors (default/copy/name/host/kernel), dtor, assign, vtable, `GetInfluence`/`GetInfluenceLimit`/`GetInfluenceInTime`/`GetInfluenceOutTime` (fldz 0.0f), `GetRootBone`, `SetRootBone`, `GetSkeleton`, `GetUpdateFlag`, `SetUpdateFlag`, `nullString` |
| `BoneBlender` | 19/19 | 2 ctors, dtor, assign, vtable, `Add`, both `InsertBefore`, both `InsertAfter`, both `Remove`, `RemoveAll`, `GetBoneName`, `GetBone` (2), `SetBone`, `GetFirstReplaceable`, `UpdateBoneModifiers` |
| `SkeletonModifier` | 27/27 | 4 ctors, dtor, assign, both vtables, `GetRootBone`, `GetNumBones`, `GetBoneBlender`, `UnlinkBlenders`, `RemoveBlender`, `RemoveBlenders`, both `Remove`, `RemoveAll`, `UpdateModifiers`, `Update`, `CreateBlenders`, `Add`, both `InsertBefore`, both `InsertAfter`, `SwitchParticles`, `AddToBoneBlenders` |

The priority list is the original's: `Add`/`InsertBefore(m)` stop before the first entry of equal or higher priority,
`InsertAfter(m)` after its equals, and a NaN comparison is unordered so the scan continues to the end (the loops are
written as the original's negated `FCOMIP` conditions, not as plain `<`/`<=`). `InsertBefore/After(m, other)` require
equal priorities. When `other` is absent, insert before the first or after the last entry at or above the
requested priority; append only if there is no such entry. `BoneBlender` copies/assignments
use `FastDynamicArray::AppendChunks`, matching the original's chunk-wise `FUN_1000fcf0`/`FUN_1000fca0`.

`SkeletonModifier::CreateBlenders` walks the particle subtree depth first (children at `Particle+0x14`, next at
`+0x1c`) and creates one `BoneBlender` for every child whose interned name starts `b.`; the constructor calls it,
and the destructor removes/deletes the blenders under `ModifierList::modifierListLock` after detaching the embedded
`Modifier` from its host.

## Blend and insertion contracts

- `BoneBlender::UpdateBoneModifiers` starts with influence 1. `FINAL` stops the walk after that modifier.
  `FIXED | ALWAYS` bypasses the budget. A non-fixed modifier with no remaining influence gets completed
  only on its root bone; the blender then returns false.
- `SkeletonModifier::Add` calls the one-argument `InsertAfter`. The insert methods first route bone
  modifiers through `AddToBoneBlenders`, then update the host list. A priority mismatch returns 4 from
  the helper and 2 from the wrapper. Ordinary modifiers only enter the host list.
- An empty `EnumerateBones` selects the first blender. Otherwise the first matching name becomes the root.
  Replacement selection uses the previous root or the first blender if that name is absent.
- `SwitchParticles` reuses each old blender at most once in depth-first order, calling its update at time
  zero. Unmatched blenders remain owned by the skeleton and can be rebound on later switches.

## Vtable / ABI facts

- `BoneBlender` 0x14: `{vftable +0, SkeletonModifier* +4, PString boneName +8, Particle* bone +0xc,
  FastDynamicArray<BoneModifier*> +0x10}`; no virtual destructor (`??1` is `QAE`). Vtable 9 slots: 0 `Add`,
  1 `InsertBefore(m, before)`, 2 `InsertBefore(m)`, 3 `InsertAfter(m, after)`, 4 `InsertAfter(m)`, 5
  `Remove(name)`, 6 `Remove(modifier)`, 7 `RemoveAll` (the one `__thiscall` virtual, `UAE`), 8
  `UpdateBoneModifiers`. MSVC reverses each overload set; the test checks each slot against that side's export.
- `BoneModifier` 0x20: `Modifier` 0x18 + root-bone `PString` +0x18 + `unsigned long` flags +0x1c. Vtable 24 slots
  (0x7e36c): 0 deleting dtor, 1..7 import thunks to RenderSystem_7c's `Modifier::GetName`/`SetName`/`GetPriority`/
  `SetPriority`/`SetHost(kernel)`/`SetHost(host)`/`SetComplete`, 8 the shared `0x100079e0` stub (`Update`; ours
  returns result 0), 9 `EnumerateBones` stub, 10 `GetSkeleton`, 11 `GetRootBone`, 12 `SetRootBone`, 13..16 the
  `fldz` influence getters (0x10010e60, all 0.0f), 17..20 `SetInfluence*` stubs, 21 `GetUpdateFlag`,
  22 `SetUpdateFlag`, 23 `UpdateBone` stub. Derived modifiers supply the per-bone callbacks.
- `SkeletonModifier` 0x34: `ModifierList` 0x18, `Modifier` at +0x18, `FastDynamicArray<BoneBlender*>` head at
  +0x30. Two exported vtables: `ModifierList` 0x7e3d0 (11 slots) and `Modifier` 0x7e400 (9 slots; slot 8 is the
  local `Update` adjustor thunk).
- `BoneModifier::nullString` is a `PString&` to the original's zero-initialised empty string (node 0 at
  0x100dd0a0); ours binds a zeroed static `PString` (node null).
- `SkeletonModifier`'s modifier name is the interned `"JETSkeletonModifier"`; both modules share KernelStandard's
  `PStringCache`, so name nodes are identical across sides and raw byte comparisons are valid for every value field.
- `ModifierList::modifierListLock` is a data export of RenderSystem_7c; the shared `Modifier.h` cannot mark it
  `dllimport` (RenderSystem defines it), so `Bones.cpp` resolves its address with `GetProcAddress` once, as the
  module does for other original data.

## Test

```
cmake --build build32 --config Release --target Render3DCore_7c diff_r3d_u9b2
copy build32\Release\Render3DCore_7c.dll testdir-u9\
copy build32\Release\diff_r3d_u9b2.exe testdir-u9\
testdir-u9\diff_r3d_u9b2.exe testdir-u9 1000
```

Coverage: `BoneModifier` ctors/copy/assign/default state/getters/setters/flags and vtable slots; `BoneBlender`
construction, sorted Add/InsertBefore/InsertAfter (including the `other` forms and repeated priorities), recompute
order after every operation, Remove by pointer/name/absent, RemoveAll, copy/assign, GetFirstReplaceable with FIXED,
GetBone/SetBone/GetBoneName and vtable slots; `SkeletonModifier` ctors (null particle), empty getters, Remove/
RemoveAll/UpdateModifiers/Update (including the complete-bit early out) and copy/assign; `CreateBlenders` on a real
particle tree (`b.one`, `b.two`, `b.three` direct children, sorted order/root bone/GetBoneBlender), `UnlinkBlenders`,
`RemoveBlender` and `Update` over blenders. Every 7th round uses signed zero, infinities, quiet/signalling NaNs and
the resulting insertion order is compared bit for bit.

The differential fixture also uses modifiers carrying the original DLL's RTTI locator, and compares virtual
calls for missing, disabled and enabled bones. It also checks repeated names, retained blenders, append-only
output lists and the identity and order of each modifier after inserts.

## Remaining differences

- The `BoneModifier` vtable slot 8 (`Update`) is the original's shared `xor eax,eax; ret` stub (it does not write
  the memory result); our local override returns result 0. Observable only when a bare `BoneModifier` is updated
  inside a `ModifierList` (derived classes override it); kept as the safe behaviour.
- `Cell`, the Portal families, `Mirror`, `ReferencePoint` and `Corona` remain U9b's forwards (U3/U8/Display and the
  original-owned stats/cache data); `ModifierHost`, `Modifier` and `ModifierList` are RenderSystem_7c's local
  implementation and are used here only as bases, with no new exports.
