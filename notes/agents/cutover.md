# Render3DCore_7c standalone checks

Win32, build 61388. Stage `AnimatedLit.inc` alongside the export tables as described in the
[build instructions](../../README.md). It contains shader text only. Neither linking the replacement
nor loading it requires the original Render3DCore DLL.

Use the unmodified DLL as an oracle for differential tests. For the independent checks use a **second**
directory with the replacement, the other Jet dependencies and the two executables, but no renamed
original on the loader search path. Run from that directory:

```
diff_r3d_u9b_rem.exe . --standalone
diff_r3d_u11.exe . --standalone
```

The first exercises stencil state, traversal and portal cameras. The second runs the plugin entry,
checks the sixteen factories, builds Billboard and SplineResource objects and checks 80 parsed programs.
Both reject loading `Render3DCore_7c_orig.dll`. Also pass `--forbid-dll Render3DCore_7c_orig.dll`
to `tools/check_exports.py` to reject ordinary imports, delay imports and export forwarders.
This is not a route, graphics driver, clean game shutdown or x64 acceptance test.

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

## Further local replacements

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
reads the display frame for `Particle`, `ViewPortParticle` and `ParticleAlias`.

## Runtime cutover (2026-12-29)

- `Cylinder` and `Ellipsoid` no longer look up collision routines. The iterative `OrientedBox` fitter
  preserves the unrounded x87 volume return.
- `Particle` owns its embedded bounding box. `ViewPort` uses local RTTI, not descriptors at fixed RVAs.
- `U9bBridge.cpp` implements the physical portal walk and both stencil passes. Virtual and mirror
  portals construct cameras in caller storage. The three camera constructors are in `SimpleRemainCamera.cpp`.
- Materials own their stage descriptors and submit to local caches. MultiPass uses local programs,
  RTTI, adjustment thunks and tables rather than copying the original's dispatch slots.
- `JetGetPluginsRender3DCore` registers local factories and uses the staged `animatedLit` text.

## In-game checks (build 61388)

Use an isolated game root, including its own `UserData`. Start `bin\trainz.exe` **from that root**,
not from `bin`, with `-windowed -Width=1280 -Height=800 -Render=DirectX9`. Verify `RenderDirectX9_7c.dll`
in the 32-bit process and `D3D9` in PresentMon. For the OpenGL control, use an OpenGL-configured copy,
omit the render override and check `RenderOpenGL_7c.dll`; the presentation API alone is ambiguous.
Wait for both Trainz and TADDaemon to exit before swapping DLLs. Keep the same backend, content and
TrainzNativeInterface (TNI) for each pair. The existing `tools/fix_tni_shutdown.py` compatibility
fix is a separate variable: record the process exit code even if JetLog already ends in `End.`.

**Historical Jet runs.** Both `trainz.exe` and `TADDaemon.exe` loaded the replacement
DLLs in the graphics comparisons above. Those runs used a patched original daemon
(`238557d709ab51cf8a0e44caade8159c9c64d5a7d66d68a9a005a0180fd6773a`), not
`TADDaemonLab`. The patch skipped the worker write, not the dirty-close path.
Those runs cannot measure hitch frequency with normal periodic saves.

**Daemon checks.** For the [unmodified original](../TADDaemon.md#stock-reference-cases),
omit `-DaemonHash` and `-Portable`. The launcher records the daemon hash in `start.json`
but does not verify it against stock. Check it against the original before comparing runs.
Both [rebuilt variants](../TADDaemon.md#offline-service-checks) keep periodic saves.
Pass `-DaemonHash` with the SHA-256 of the Lab build output, or the Release build output
with `-Portable`. Both require the isolated game tree and matching build 61388 `TrainzUtil.exe`.
To join a running Trainz session, use `-Manager -JoinRun <trainz-run>` with the same
hash and mode. Only the recorded Trainz process and its daemon may already be running.
Wait for the daemon to exit on its own: killing it can lose pending metadata.

- **Municipal Transit Railroad → Elevated Railroad**, not Quick Drive. Choose Easy Mode and dismiss
  the briefing. Compare the stationary train roof from camera 2 at the default distance and after
  Page Up. Try cameras 1, 2 and 4, start the train with W, leave and re-enter the cab while moving,
  fly towards the street blocks, then use S to stop. Check that the clock, odometer and frames advance.
- **Moscow-Ramenskoe_47km-MSK5 → Moscow-Ramenskoe_47km 18** (optional user content). Allow several
  minutes to reach a live scene. Check the cab, station, footbridge, tank cars and overhead equipment
  from the external and free cameras. This is a stationary rendering check, not a train startup test.
  To check inter-car shadows, face the long warehouse across the outer track from the depot side.
  Keep the camera still as the green commuter train passes around 08:42:50. Compare the door and
  lower window band on the car with the raised pantograph, not just the gap between cars.
- Leave without saving, return to the menu and close the window. Check both logs and process exits.
  A route thumbnail, responsive loading screen or `TrainzLogEnd` alone is not a pass.

On the HDR test display, use Windows Graphics Capture for the game HWND and crop the window frame.
DXGI desktop duplication clipped much more of the sky and buildings in the same scene. Do not mix
the two capture paths for visual comparisons or adjust gamma separately for either DLL.

### Repeatable game checks

[trainz_lab.ps1](../../tools/trainz_lab.ps1) uses only `.scratch/game61388/game` under the repository.
Prepare an independent copy (including all data, no links or external profile overrides). Stage the
intended DLLs **before** the run; the tool never installs, swaps or patches them. Check the printed
hashes against the desired builds, not the age of a previous test directory. With no arguments the
tool only checks the fixture. Use PowerShell 7.2+ on Windows x64, with 32-bit Windows PowerShell for
module enumeration. Build the [window capture helper](../../tools/trainz_frame.cpp) once from an
x64 VS developer shell, at the repository root:

```powershell
cl /nologo /std:c++20 /EHsc /O2 /W4 /permissive- /Fo.scratch\game61388\trainz_frame.obj /Fe.scratch\game61388\trainz_frame.exe tools\trainz_frame.cpp d3d11.lib dwmapi.lib user32.lib windowsapp.lib
./tools/trainz_lab.ps1
./tools/trainz_lab.ps1 -Run dx-menu-01
```

Leave that terminal monitoring both processes. For a measured run, append
`-PresentMon <path-to-PresentMon.exe>` (2.6.0). For the OpenGL control, use `-Backend OpenGL`
with the copy already configured for OpenGL. From a **second** PowerShell at the repository root:

```powershell
./tools/trainz_lab.ps1 -Run dx-menu-01 -Frame menu
./tools/trainz_lab.ps1 -Run dx-menu-01 -Frame water -Frames 60
```

Check `.scratch/game61388/run-dx-menu-01/frame-menu.bmp`. Use a new label per frame and a new
run name per launch. The helper requires one visible, non-minimized game window and captures only
its HWND, including the border, in BGRA8 (not lossless HDR). It never takes focus. Failure to
get a frame in five seconds does not stop the game.

For flicker, start a burst with `-Frames 2` through `-Frames 120` (default 1 keeps
the single BMP). Rebuild the helper above first. One capture session writes
`frames-water/000.bmp`, `001.bmp`, ... and `times.csv` in the run directory.
The limit is 512 MiB of pixels per burst; at 1282 x 827, 60 frames take about
243 MiB. A failed burst can leave a partial series; use a new label next time.

Hold the camera still. Compare nearby frames without the window border or HUD.
A patch changing and returning to its previous colour within three frames is a
candidate, not proof: inspect the neighbours for motion. `compositor_100ns` is
the Windows compositor timestamp in 100 ns units. Check its gaps and repeated
images. The reported sample rate is **not** game FPS; a missing or identical
sample cannot rule out a one-frame glitch. Use PresentMon for presentation timing.

After **visually confirming the main menu**, not while driving, loading or answering a dialog, request normal shutdown:

```powershell
./tools/trainz_lab.ps1 -Run dx-menu-01 -CloseMenu
```

Both actions check the recorded PID, process creation time and executable. No synthetic input,
forced exit, save or automatic timeout. The first shell writes the hashes and PID to `start.json`,
module snapshots, fresh logs and `result.json` in the run directory. The required
modules depend on the process and launch mode:

| Process | Required modules from the lab's `bin` |
|---|---|
| Trainz in either mode | RenderSystem, Render3DCore, Render3DFoundation, TNI, Render2DCore, WaterSystem and the selected backend |
| Daemon without `-DaemonHash` | RenderSystem, Render3DCore, Render3DFoundation and TNI |
| Daemon with `-DaemonHash`, including `-ProbeDaemon` | KernelStandard |
| Content Manager (`-Manager`, requires `-DaemonHash`) | KernelStandard |

Module evidence is sampled, not a continuous load trace. For client runs,
`verified` covers observed module paths, shutdown and any requested presentation
check, not scene correctness. Read the actual frame and the exit codes separately.
For rebuilt client runs, the daemon log must show readiness with records, RPC activity,
no failed or unknown command IDs and a final `database closed`. Use `-ProbeDaemon` with
`-DaemonHash` for deliberate rejections, without `-Manager`, `-JoinRun` or `-PresentMon`.
It starts no client and writes only the module snapshot and daemon log. It checks modules,
zero exit and `database closed`, not RPC reply contents; verify those with a separate replay.
PresentMon is PID-filtered and limited to 20 minutes, independently of load time. If ETW access
is denied, check `presentmon.err` and the current Windows logon token; do not elevate the game.
Missing telemetry fails a measured run even when both processes exit normally.
On exit the lab checks `%TEMP%\CRASH.DMP` for a fresh exception stream and the recorded
Trainz PID. A match is saved as `run-<id>\primary.dmp` **before** dismissing the report.
`gameException` fails the run even if Trainz exits with code zero. `crashReport: declined`
means the lab verified its own child `bin\XCrashReport.exe`, clicked **Don't Send** and
observed its exit. An unrelated process, unrecognized button or ambiguous dialog is left
alone. No report is sent. Check the warning and `result.json` if a window remains.

On a crash, match the process ID and time in `start.json` to the lab executable path in Windows
Application Error and any existing local WER dump. Do not enable global dump collection. To compare
the exception and saved x86 frame-pointer chains across runs, use
`python -I tools/trainz_dump.py <current.dmp> <control.dmp>`. The [reader](../../tools/trainz_dump.py)
reports module-relative addresses, not symbols or a full unwind. Optimized frames can be absent.
Keep dumps private and out of Git.
