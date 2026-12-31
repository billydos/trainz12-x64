# Jet debug modules — Win32 Release 61388

For player-facing controls and limitations see [Retail diagnostics](DebugOverview.md).
The engine exports a data module and a controller library, not a keyboard-driven
plugin. Both plugin entries are bare returns (`1520` and `2950`, retail RVAs).

## Shared state

`DebugInterface_7c` depends on KernelStandard, not the renderer. `Render3DCore`
imports ordinals 31, 33 and 35. `DebugSupport` imports 1, 5 and 36 (access
constructor, destructor and camera registry). Link the same DLL into all three
paths: a second copy creates a different registry and different flags.

| DebugAccess data | RVA | Win32 storage | Initial value |
|---|---:|---|---|
| portalState | 404c | bool | true |
| portalDebugMode | 43b4 | bool | false |
| wireOnTexture | 43b5 | bool | false |
| globalBoundingVolumes | 43b6 | bool | false |
| boundingVolumeMask | 43b8 | unsigned long (4 bytes) | 0 |
| controlFlags | 43bc | ten inline signed 32-bit integers, not a pointer variable | all zero |
| resetCameraArray | 43e4 | FastDynamicArray head (4 bytes) | null |

Control indices are signed and only checked against the upper bound. The two
preceding words alias the mask and packed switches; never pass arbitrary negative
indices. A bounding test succeeds on any intersection. `DebugRender` reads and
writes the same bytes. `portalState` is a traversal input, not the stencil switch.

`DebugAccess` and `DebugResetCamera` are each one vfptr. A reset object is
not automatically registered or owned. The circular array holds 13 pointers
per 64-byte chunk. Add suppresses duplicates (including null); remove compacts
the affected chunk. The two `DebugControl::ResetCamera` overloads walk registered
pointers in order, dispatching slot 0 for two vectors and slot 1 for no arguments.
Do not dispatch to a registered null or destroyed observer. Destroying a single
access object does not clear the registry. The library releases the chunks at
CRT shutdown, after its interned `NULL` name. Both DLLs use the exception-handler
entry and retain that name from process attach to teardown.

## Controller and private state

`DebugSupport_7c` also uses KernelStandard, InputSystem, InterfaceSystem,
RenderSystem and Render3DCore. `CreateDebugControl` (`1620`) constructs the
controller against a RenderKernel or retains the existing instance. `Get` is a
borrowed reference. `DestroyDebugControl` (`16b0`) compares the **old** reference
count to zero. A final release destroys the object but leaves its address in the
static. Do not reuse it. The fixture checks the address without dereferencing it,
then unloads before starting another lifetime.

* `DebugControl` is 0x64 bytes. DebugAccess, Modifier, InputUIExtensionObserver
  and ReferenceCount start at 0, 4, 0x1c and 0x20. Virtual `Update` takes the
  Modifier address; the observer inherits the default handlers. The kernel and
  display are borrowed. On destruction the modifier detaches first, followed by
  deletion of textures, viewport, portal list, portal stats, render stats and profiler.
* `CreateDebugViewport` keeps its first source and resizes/repositions on reuse.
  The camera belongs to the debug viewport. The default target is `(0,-10,0)`;
  `UseDebugViewportCameraTarget` redirects subsequent writes to a caller's vector.
  Alignment uses positive Z as up. The missing camera position is a zero vector.
* Display controls preserve the distinct missing-instance and missing-display
  branches. VSync starts at -1. Disabling portal stencil also clears reflection
  culling. Render lines are global. `DumpScreen` forwards frame zero. The release
  `ProcessLayerState` returns null without touching either integer output.
* `DebugTextureView` (0x50) is a lazy Overlay. Layer has an intrusive `IListNode`
  RTTI base at +4. The array at +0x3c owns 0x20-byte entries. A Texture is retained,
  a DisplayTexture is borrowed. Rendering can discard expired entries. Copies are
  shallow at the entry level; do not free the same entry through two copies.
* Three 0x14-byte console classes wrap OSDConsole. Render statistics include
  interval-based frame and resource data. Portal statistics consume and clear
  counters. The list prints the retail compile-time-disabled message, not portal
  names. Console copies also share owning pointers. Profile sorting, recording,
  graph selection and mouse observation are distinct; hiding does not stop recording.

## Win32 fixture

Build `DebugInterface_7c`, `DebugSupport_7c`, `Render3DCore_7c` and the three
`diff_debug_*` programs. Follow the [VC80 manifest instructions](Graphics.md#win32-fixture)
for probes that load retail dependencies. Preserve normal DLL names, `plugins.ini`,
`ijl10.dll` and the private CRT. In each working directory run each EXE without
arguments, require exit zero and compare stdout with the corresponding control.
Never initialize the two debug pairs side by side.

Two dependency sets: original and rebuilt Kernel, KernelStandard, KernelResource,
KernelResources, InputSystem, RenderSystem, Render2DCore, Render3DCore,
InterfaceResources and InterfaceSystem. Each set ran both debug pairs. All six
paired comparisons matched (12 processes); the local-only directory had no renamed
originals. The NullRender display is a real Jet implementation, not GPU coverage.

| Probe | Observed coverage |
|---|---|
| `diff_debug_interface` | 333 checks per process, copy and assignment, deleting destructor, data aliases and toggles, multi-chunk registration/removal, callback slots, DLL reload and cross-DLL mask/visibility writes |
| `diff_debug_support` | No display then NullRender, retained singleton, live base adjustments and input propagation, both camera resets, camera orientation, display modes, hidden and recreated panels, six console buffer checksums, profiler cycle and mouse observer, shutdown |
| `diff_debug_texture` | Retained and borrowed texture lifetimes, copies, expiry, removal, layout and 13 intercepted quad submissions; vertex CRC `c5305df3` |

The direct caller checks passed: `diff_rs_u8` (512 cases), `diff_rs_u11`
(including live dispatch, 24 tables / 298 slots), `diff_r3d_simple_rem` (41,646),
`diff_r3d_u9b_rem` (2,107 plus 22 standalone). Neither these nor the debug
fixtures establish all invalid-input behavior, allocation failure handling or
pixel parity of diagnostic views on a hardware renderer.

## ABI audit

`check_exports.py` and `check_thunks.py` found 38 and 119 local entries, matching
names and ordinals, no forwarders or renamed debug dependencies. `compare_vtables.py`
with and without `--local-names` matched 2 tables / 3 slots and 8 tables / 34 slots.
No exported virtual base tables. `--rtti` additionally flags four private copies
not present in the rebuilt support DLL: DebugViewPort (13 slots), OSDConsole (11),
OSDProfile (16) and ReferenceCount (2). The replacement uses the dependencies'
implementations rather than reproducing local table addresses. These differences
are not counted as matches. The initialized objects are exercised separately.

Original SHA-256 and REA overview IDs (not coverage estimates):

* DebugInterface: `961bdbb9fd3d5c1c6fe20db7e3f7aeebf5d41e5ab97c3299b3a7e8f832c26d04`, `ev_c439e6c080ee9886169eaee185cba155a2ed9a3c6b993e2f0703a27e415abb6b`.
* DebugSupport: `4def848c42654141b96c518ded7ae9f55d5eca7029ddfd5a1f874197965fc90a`, `ev_3bd72fb90b1c3abf114a4ba29ec82f46bcc5582f7f7d08f412f3a854d88e794f`.

## Game evidence

All 19 local Jet DLLs were staged in `debug-jet01` and `debug-fixed01`. Paths
and SHA-256 were checked against process snapshots. TADDaemon loaded the four
Kernel modules, RenderSystem, Render3DCore, Render3DFoundation and DebugInterface.
Trainz loaded these eight plus all three input DLLs, both UI DLLs, Render2DCore,
RenderDirectX9 and WaterSystem. Neither snapshot showed RenderOpenGL,
Render3DExtension or DebugSupport. Loading is not evidence that every entry ran.

Both all-local runs passed Municipal Transit Railroad Quick Drive and Elevated
Railroad, HUD, acceleration, braking to rest, cab/external/free cameras and exit
without saving. Driver statistics were toggled in the first. `debug-retail01`
used retail debug DLLs; `debug-water01` used only retail water. These isolated
[a FresWave regression](WaterSystem.md#2026-12-31-freswave-flicker-in-quick-drive).
In all four runs Trainz and TADDaemon exited normally with code zero. The lab was
restored and checked against 38 DLL and seven configuration SHA-256 values.
