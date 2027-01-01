# JFP3 — binary texture handoff (Win32 61388)

[Probe](../../tools/jfp_texture.cpp), no arguments. Use a fresh writable bin with archived
`plugins.ini`, the VC80 control and ijl10, plus ordinary-name KernelStandard, Kernel,
KernelResource (KR), KernelResources and RenderSystem (RS) from one side. Link the first
three and RS. The probe creates `jfptex/tile.texture` under cwd and mounts `jfptex:` through
KR. No external assets. Unlike `diff_rs_u6` and `diff_rs_u6d`, no allocation hooks,
substitute database, patched resource calls or display. `ResourceCaching=0` disables the
worker. The probe sets the exported RS startup mip count to two (retail `b8778`, read at
`471bd`) in lieu of initializing TextureManager. This is not a test of streaming policy.

## Observed in separate retail and local processes

Both exited zero with the same five observations and completion marker. The input is a
152-byte uncompressed JIRF/MMTF with INFO version `108` hex and distinct 1×1 and 2×2 ARGB
blocks, smallest first. Each side compares **all** 20 payload bytes, not just trace samples.

- Database lookup returned a ready `TextureResource` (RTTI), owner and one reference.
  Virtual lock notified once with status 6 and data size 28 (20 + two length words).
  Two levels were resident; `GetBitmap(0,0)` returned the larger, not the first file block.
- Removing the backing file did not break a second lookup or lock. Same resource, two
  references, one hit; releasing the second reference left one.
- `UnloadDataOnly` cleared the observed level count, not availability. **With the file
  absent, the next lock returned 1 but left `IsLocked()` true**, hits 2, status 6,
  cached size 28 and no second notification. A compensating unlock cleared the lock.
  This is shared behavior, not a local-only regression. A caller that assumes every
  failed lock leaves the count unchanged would miss this case.
- After rewriting the file, lock succeeded with three hits and still one notification.
  The last pixel changed from `ffaabbcc` to `ff654321`; the first detached bitmap
  retained its original bytes. Last release and lookup returned ready with one ref and
  the previous three hits. After another load and release and explicit database removal,
  the old bitmap was intact. Deleting the file then left the final lookup empty.

## Static cross-check

RVA hex; source paths relative to `src/jet`. JFP2 slot labels are a guide, not proof
of a call. The archived and JFP0 local RS `TextureResource` tables at `6ec24/5fe4c`
have slots 0 `48ea0/3cf20`, 10 `47160/3c630`, 14 `489f0/3d940`, 16 `1590/3b5d0`
and 43 `48a20/3bc50`. These are PE values, not runtime pointer comparisons.

- KR `3e50 → 42c0`, file branch `4600 → 46c0 → 4cf0`, factory lookup `6cf0`:
  `core/KernelResource_7c/Database.cpp:217–249,289–313,349–383,438–448` and
  `System.cpp:517–538`. RS factory slot 3 `3b6b0` requests `64` hex bytes at `3b6d2`
  and installs `6ec24` at `3b701`. See `graphics/RenderSystem_7c/PluginRegistration.cpp:102`,
  `include/jet/Resource.h:279–293`, `graphics/RenderSystem_7c/TextureResource.cpp:112–116`.
- KR `2190` synchronously calls `2370` (virtual load at `2482`) and `24b0`;
  see [slot lifetime](Core.md#d005--same-saturation-hazard-different-same-resource-order).
  RS `471eb` calls `47380` for the file and reverses the selected level order on transfer
  (`TextureResource.cpp:383–397,446–493,518–551`). RS `1440` calls slot 43 at `1469`
  and KS `Bitmap::DetachAlias` at `146e` (`TextureResource.cpp:334–345,360–368`).
- RS `48e8b` calls slot 14, `48e90` sets byte `+60`. `48eac` calls KR `Resource::Lock`
  first. On KR success with that byte set, `48eda` calls slot 10 and `48ee1` replaces
  the result without undoing the base lock (`TextureResource.cpp:255–282`). KR's
  available path counts a hit and lock; data size is cached. Last release `1690`
  tests slot 7 (`15d0`, true), then `2b00` resets status. See KR
  `Resource.cpp:157–177,189–200,391–405,429–435`.

**Probe boundary:** a development run that also requested out-of-range mips stopped with
`c0000005` at retail RS `48a62`. Instructions `48a50–48a62` index by depth × level + face
and dereference the block without a prior bounds check. Local `TextureResource.cpp:337–339`
checks both indices. No invalid indexing in the repeatable probe; the missing-file path is
the rejection control. Do not infer safety for malformed blocks. No compressed or text
textures, GPU upload, async work, bin eviction, game callers or module-detach qualification
([D013](Startup.md)) here.
