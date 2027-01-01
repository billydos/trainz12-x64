# WaterSystem — JFP1.7

Win32 Release 61388, static PE/Capstone review. Hex RVAs refer to retail WaterSystem_7c (SHA-256 prefix `594aeb40659280b3`, base `10000000`), except **Core** (retail Render3DCore_7c `2a2ddc2222b4976c`) and **local** (JFP0 WaterSystem_7c `341f008cfdef34a2`). No runtime draw observed.

## D006 — RECONSTRUCTION_BUG, high; activation unproven

- The Bump constructor (`5953`) installs the Material vtable `1d9ec`; `1da28` is slot `+3c`, `RenderChunk` (`5f60`). No direct in-module rel32 call/jump found. **Core** `AlphaBlendCache::End` (`18b4–18d0`) and `AlphaMaskCache::End` (`2f23–2f48`) dispatch `+3c` with pass `-1`. These are generic callers, not proof of Bump selection. `WaterGeometry[VS]::Render` (`7c88/7ca2`, `91e8/9202`) instead dispatches `+38`, Bump's empty `CacheChunk` (`91d0`); `Initialize` returns false (`144f0`).
- Retail's exported cdecl draw takes stack words `+04..+1c` at entry: material, display, viewport, chunk, lights, modelView, pass. `5f63/5f70/5f79` load material/display/chunk. `5f9b` reads `[esp+2c]` with four saved registers and four pending argument words: **viewport** (`+0c`), not lights. `5faa–5fd3` tests the viewport and passes `[viewport+20]` to `Camera::GetViewTransform` (IAT `1d224`); **Core** `9f80–9f9c` reads camera `+25c` and returns camera `+1b8`. Null viewport supplies a null transform to lighting, but `6003` still dereferences the viewport for setup.
- `5faf/5fba`, `5fca–5ff9` pass `SetLightingState(display, viewTransform, chunk, program, lights, modelView, opacity, false)` on the material. Opacity is `[material+80] * [chunk+3c]`. Material slots `+c8/+c4/+cc` receive display, then display/camera/modelView, then display (`5f77/6016/6065`); display `+54` gets modelView (`5f93–5f99`), not pass.
- `WaterBumpMaterial.cpp:285–303` instead calls those material slots on display, viewport `+54` with pass, and setup with `[chunk+20]`. **Local** `6a2a–6a55` passes lights as camera when non-null; `6a5e–6a85` uses display opacity and reverses the two matrix arguments. A null list also loses the valid viewport transform. An earlier wrong virtual call may prevent reaching the lookup.

## D007 — RECONSTRUCTION_BUG, high; first vector masked

Retail does **not** copy an uninitialized float. With `S` the stack pointer after `61ec`, `61ef–6201` read the camera basis at `+238`; `6301–6345` form `basis * flip` at `S+128` (multiply `5180`, first element stored at `51d1`). The `6494` push for `Matrix4::Invert` remains outstanding until `64c2`. Thus `64b4/64bb` compute `S+128` and `S+168`, not shifted addresses. `6530` copies all 16 words. `6532/6550` multiply by identity then modelView; `6555–658e` transpose column zero into vector zero. Vertex program `+64` uploads three vectors each at `14` and `2b` (`6666/667d`). Ocean repeats the same stack adjustment (`14b55`, `14ca4–14cd2`, `14d40`, `14e8d`).

Both local implementations discard element zero (`WaterBumpMaterial.cpp:410–415`, `WaterOceanMaterial.cpp:418–422`; **local** Bump `718e`, `7249`, `753b`).

`diff_ws_u8a.cpp:1373–1450` invokes Bump setup and display state directly, **not** Bump draw; `1515–1519` draws Ocean. `VtSetLocals` logs 12 words for each three-vector upload, but `NormalizeLog`/`CompareLog` (`1124–1160`) replace the first four words of `setlocals vp 43 3` on both sides. Only eight remain compared there.

Two isolated diagnostics compared the raw strings at `diff_ws_u8a.cpp:1151–1152` instead
of calling `NormalizeLog`, without changing either DLL or the checked-in probe. Both emitted
identical logs: 2,137 checks, eight mismatches (one Bump, seven Ocean). In every mismatch
words 0 and 3 differed. For Bump, retail uploaded approximately `(-0.8, 0.6, 0, 0.2)`,
local `(0, 0.6, 0, 1.8)`. This confirms D007, not an on-screen effect or execution of D006.
Private evidence: `.scratch/jfp1/ws-{0,1}.log`.
