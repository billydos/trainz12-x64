# What can you diagnose in retail Trainz 2012?

For **build 61388, Win32 Release**, start with the game's own **Performance Statistics** panel. It can tell you which part of a scene is expensive. For intermittent stalls, look at frame times as well. A good average frame rate can hide a single very long frame.

Neither feature needs `DebugSupport_7c.dll`. Trainz has its own diagnostic code. Jet also ships a separate set of developer tools, including a profiler, but the presence of the DLL does not put those tools on a key or a menu.

**Evidence:** The Driver settings and the module snapshots below were checked in game. The Jet controller was tested separately in a render host. Other options and shortcuts are static findings unless noted. Addresses are hexadecimal RVAs in `bin/trainz.exe` unless a DLL is named.

## Start with the controls in Trainz

### Find out what is being drawn

In Driver open **Main menu → Options → General Settings → Advanced settings for content developers**. Check **Show performance statistics in Driver** and apply with the tick. Uncheck and apply to hide it. The separate Surveyor checkbox was visible but not exercised. Neither setting needs `-debug`.

**Verified in Municipal Transit Railroad, Quick Drive:** the white text on the left appeared immediately, including worst buffer and index counts with asset IDs, TNI calls, requests, object counts, script nodes and scene load. The separate **Show camera location** switch added coordinates at the bottom left. Turning both off removed the text. Changing only `driver-show-performance-stats` in `globalmodule.txt` did not enable the Driver checkbox. No Jet profiler panel appeared.

The panel can report buffers, vertices, indices, materials, queued and rejected requests, the worst buffer and index counts, visible mesh objects and spline repeats, native rendering calls and shader changes. Other rows include SpeedTree, particles, script activity, network traffic, scene load and native memory usage. Some rows depend on the scene or provider. Compare the same camera view with and without the expensive scenery in sight. A queue growing with a hitch is a lead, not proof of disk I/O or a GPU stall.

* `GeneralSettingsLiveHTML` builds the developer heading and the two controls at `5AC5DE`, `5AC713`, `5AC76E`; their actions flip separate bytes at `5ACC4E` and `5ACC86`. The settings are `general/show-surveyor-stats` and `general/show-driver-stats` (read at `505A08` / `505AA1`, written at `5AE4B5` / `5AE556`). These are **not** command-line switches. Similarly named entries in `settings/globalmodule.txt` are not sufficient evidence for editing that file.
* `lyrDriverHUD` checks the Driver byte at `249424`; `lyrSurveyorGUI` checks the Surveyor byte and an additional UI state at `258705`. Both call `4F7120` (`Performance Statistics`, title at `4F72B2`). This is not Jet's `RenderStatsConsole`.

### Look for uneven frames or script work

For an isolated test, use one option per line in the test copy's `UserData/trainzoptions.txt`, then restart. Remove the added lines and restart to undo them. Do not edit the installed profile. The game builds the `UserData` path at `42FC06`, then reads `trainzoptions.txt` at `1133B0–1133F3`. Jet also parses its defaults and the application's command-line string (`KernelStandard` `36BA0–36BCF`, `353E2–353FB`). This does not establish which arguments a separate launcher forwards.

| Option | What the code does | Limit |
| --- | --- | --- |
| `-graphframetime` | Enables three `WorldState` sample series: `used-dt`, `dt`, `busy-dt` (`1110B0`, `27D4B6–27D64F`). | The sample helper at `243CA0` needs an existing UI object. The game has a `Graph` control and sample buffers (`2ECA70`, `2ECC90`, `2ED630`). Whether the current layout shows them is unverified. These are scaled values, not a calibrated millisecond trace. |
| `-ShowFPS` | Jet's window code updates a smoothed number in the **title bar** after more than 250 ms (`KernelStandard` `421D8`, `42860–42908`). | Already in Jet's default string at `55B68`; `-ShowFPS=0` requests off. Not a full-screen overlay or a frame-time history. `FrameRate` and `lockFPS` are timing controls, not this display (`Kernel` `CC88–CCBF`). |
| `-enablescriptlogging` | Installs a callback writing `ScriptLog>` through the game log client (`110FFF`, `210040`, `21001F`, `4CF170`). | Logging can itself change frame timing. |
| `-enablescriptmessagelogging` | Adds routed message details, including sender and recipient (`110FF7`, `3AD30E`, `3AE2A5–3AE2ED`). | Use with `-enablescriptlogging`: the output path checks both the message flag and the callback. |

`-graphframetime`, both script options and `-debug` test **presence**, not a Boolean value (`KernelStandard::Options::Get(const char*)`, RVA `35420`). Do not use `-debug=0` to turn debug mode off. `ShowFPS` uses a different, Boolean overload.

### Capture a frame

The game's window hook handles **Print Screen on key release** (`10E8A0`, `53DAEF–53DB19`). It constructs a numbered JPEG name under `UserData/screenshots`, sets the filename, then calls `RenderKernel::DumpScreen(0)` directly (`53D820–53D9A9`). Zero requests the next frame (`RenderSystem` `3A010`). It does not go through `DebugControl::DumpScreen`.

For a bounded sequence, the renderer also reads `ScreenDumpFile`, `ScreenDumpJPG`, `DumpStart`, `DumpEnd` and `DumpStep` (`RenderSystem` `39719–3978D`). Only `DumpStart` enables the range. Use a short inclusive frame range and a **positive** step: the code divides by the step, and an omitted end defaults to `0xFFFFFFFF` (`39D81–39E4B`). Capture depends on the display and save path. It can generate substantial I/O, so do not use it as a neutral performance measurement.

## What `-debug` actually changes

The game tests `debug` at `11109A` and sets its own byte at `8359B7`. It does **not** call a Jet debug factory there. This is not just a display preference: a conditional `GlobalModule` path requests `Achievements::DisableAchievementTracking` (`508494–50862E`). Use only a disposable test session. One other reader, `MOSignal` at `11A8B7`, selects a more detailed `number - text` label.

The following are **static key paths**, not tested key recipes. They are in Surveyor, not global shortcuts. The game's key parser and formatter identify Shift, Ctrl and F4 at `0F559B`, `0F6552`, `0F5794`, `0F7860–0F7948`; the packed event conversion is at `03AEB0`.

| Surveyor input | Evidence and limitations |
| --- | --- |
| **Shift+F4** with `-debug` | The binding at `2758EC–275958` registers a key-down event (`08010000`, key `3F`). Handler `26FEE0` toggles a byte. `lyrParams` at `00EFA1–00EFBB` passes it to `Display::SetWireFrameMode` only for layers with a nonzero field at `+10C`. Press again to reverse the toggle. This is not a promise of whole-scene wireframe. |
| **Ctrl+7** with `-debug` | `26B125` calls `StitchedMeshWorld::DebugLog` (`4F54A0`) to log the stitched vertex-buffer count and visit the buffers. It also toggles a flag read in `StitchedMeshVertexBuffer` at `4F965C`. A second press toggles back and logs again. |
| **Ctrl+1, 2, 3, 4, 6** with `-debug` | Toggle five world bytes and call a shared refresh path (`26AFC4–26B120`). The first and third have readers in `MapObjectStub` (`4FEE93`) and ground code (`31C5A3`, `4F278C`). Exact visual effects are unverified. |

**Do not sweep the number keys.** The Surveyor dispatcher (`259FB6`, `26ACB2`, `26AFA9`, tables `26B2EC` / `26B320`) can lose input to earlier handlers. `UserData/settings/keyboard.txt:314–333` also binds Ctrl+digits to storing bookmarks. The debug branches for Ctrl+8, 9 and 0 call other routines, not simple display toggles; one opens `spline-replacements-list.txt` (`26B188`, `27442C`). Treat these as potentially destructive editor operations.

The installed keyboard file also lists Driver Ctrl+W / Alt+W, Ctrl+F7 (`debug_log_camera_angle`) and Alt+Home (`debug_show_autopilot_signal`). Those exact action names were not found as literals in the executable. It references `show_autopilot_signal` at `23E00D`, and Surveyor's separate `com_menu_wireframe` (F9 / Ctrl+W) at `24C5AF`. A binding alone is not proof of a working handler. Surveyor's Ctrl+P `cmd_profiles` is not evidence of access to Jet's profiler.

## Why the two debug DLLs behave differently

* **`DebugInterface_7c.dll` supplies shared data.** Both `trainz.exe` and `TADDaemon.exe` import `Render3DCore_7c.dll`. That DLL reads `DebugAccess::portalState` during traversal (`1CA1E–1CA38`) and exposes the shared bounding-volume flag and mask through `DebugRender` (`224F0–22527`). The other direct consumer, `DebugSupport`, imports the `DebugAccess` constructor, destructor and `resetCameraArray` (IAT `6000–6008`). Shared data being accessible does not mean that the game turns every visualization on.
* **`DebugSupport_7c.dll` requires a caller.** A scan of normal and delay imports in the root launcher and all EXEs and DLLs under `bin` (80 images total) found no direct importer. No literal `DebugSupport` loader name was found in the other images. Neither `JetGetPluginsDebugInterface` (`1520`) nor `JetGetPluginsDebugSupport` (`2950`) registers anything: both are a single return. `bin/plugins.ini:111–129` names **`DebugWaveSupport:JetDebugControl`** under `CommandCollectorTasks`, not `DebugSupport`. The referenced Wave collector DLLs and `DebugWaveSupport` are absent from this installation. A constructed name or an external host cannot be ruled out by an import scan.
* **Game snapshots:** `ui-jet01` and `debug-jet01` show `Render3DCore` and `DebugInterface`, not `DebugSupport`, in both Trainz and TADDaemon. These are not traces of every load. See the [separate factory tests](Debug.md#win32-fixture).
* **No hidden console from this action.** `InterfaceSystem`'s `DoDebugConsole` entry at `957A0` gets the same empty callback as `DoNull` (`55960–5596F`, `8C00`). `DebugControl` inherits the default keyboard handler (`DebugSupport` vtable slot `6454` → thunk `49A0`). No stock shortcut to its tools was established.

## What an engine host can measure

These are **programmatic features**, not extra `trainzoptions.txt` switches. A host needs a live render kernel, `DebugControl::CreateDebugControl` (`1620`), the individual views it wants and the corresponding update/render path. Release the control with `DestroyDebugControl` (`16B0`). Loading the DLL alone does none of this.

* **Rendering and textures.** `CreateRenderStatsConsole` (`1800`) and `SetShowRenderStats` (`1E80`) control a panel with frame rate, polygons, draw counts, texture memory, loads/subloads and vertex-buffer activity, including waits (`3C50`, `3D50`, `3D92`, `462F`). Correlate spikes with a change of view. These are counters, not a list of files responsible for a stall. `GetDebugTextureView` (`1CF0`) creates a viewer on demand; callers add specific textures (`2AE0–2CC0`) and remove them (`2D40`, `2DB0`). It is not an automatic resource browser.
* **Visibility and portals.** The debug viewport (`1BD0`, show/hide `20B0`) and display flags cover wireframe, vertex/face normals, object axes and static/dynamic geometry. Flag writes do not establish that every retail renderer draws the effect. `PortalStatsConsole` (`3660`) reads cell and portal counters, then resets them (`388E`, `3894`). `PortalListConsole` (`3480`) instead prints that `JET_DEBUG_PORTALS` was disabled. `ProcessLayerState` (`24C0`) returns null.
* **Timing.** `CreateProfiler` (`1A10`) creates the `InterfaceSystem` overlay, sets sorting and child-time accounting and enables **all** `KernelStandard::Profile` mask bits, even when initially hidden (`1B53–1B78`). `SetProfileState` and `ToggleProfiler` (`1D60`, `1DF0`) control display, not the global recording mask. The toggle cycles through bar, graph, mini graph, frame time, trace points, then off (`InterfaceSystem` `35A64`, table `35AE0`). Frame time needs child-time mode (`363EC–364D2`). With `ProfilerObservesMouse` (`1E50`) connected, Ctrl+Alt-click in the row labels pauses/resumes the display; in the adjacent graph area it cycles only modes 0–2 (`InterfaceSystem` `35F30–36011`).

The profiler starts with a zero mask. Only instrumented scopes whose mask matches are timed (`KernelStandard` `ADBFC`, `14DC0`, `14E00`). Trainz itself has real scopes for input, module updates, cache work, string collection, Driver and world updates (`10EFD3–10F09F`, `23C96C`, `27CE23`). The ordinary overlay keeps up to ten rows and 64 history positions, not every function or every individual frame (`InterfaceSystem` `35630–3580D`). Trace points distinguish application work, rendering, buffer swap, message handling and frame end (`RenderSystem` `39C6C–39F5E`). That makes the profiler useful for locating a slow phase **if a host activates it**. It cannot by itself separate GPU execution, driver waits and resource I/O. No ordinary Trainz activation path to this overlay was found.

### Evidence references

Build-specific names and addresses above refer to original x86 images, not rebuilt addresses. REA PE import evidence: `trainz.exe` `ev_652e23f04f799a7bd63a5143371aa279faa0d8f70773737c05006413eca6defe` (2,050 imports); `Render3DCore_7c.dll` `ev_f4ee02cbbbb6f4bb4c301c762c26bd3ebc8bbcc228bdda8143d6690bb8f7f43a` (483 imports). Both tables were complete, with no delay imports. See also [Jet profiling records](KernelStandard.md#u12b-done-2026-10-26-profilecpp--consolecpp-55-exports-13121762-ours), [OSD profile display](../src/jet/ui/InterfaceSystem_7c/OSDProfile.cpp) and [renderer capture path](../src/jet/graphics/RenderSystem_7c/RenderKernel.cpp).

**Input compatibility check:** the retail Win32 and DirectInput paths encode Shift / Ctrl / Alt as `08000000` / `10000000` / `20000000` before packing (`InputWin32` `2B4B–2B81`, `InputDirectX` `51D3–5259`, scan map `5467–548A`). The reconstructed DirectInput keyboard path examined here assigned those masks to Alt / Shift / Ctrl instead. Check the selected input backend before attributing a missed debug shortcut to the controller. No modified Surveyor shortcuts were tested.
