# 🚂 trainz12-x64

⚠️ THIS IS NOT FINAL WORK, I POSTED THAT PEOPLE COULD HELP MAKE IT FASTER!

🎯 A 64-bit port of Trainz Simulator 2012 that keeps add-ons working. The approach: the game's Jet engine modules
are rewritten one by one as drop-in 32-bit DLLs that run inside the original game. Differential tests
use separate processes for shared state. Only modules loaded by a route get game coverage.

We are rebuilding **two executables for x64**: `trainz.exe` and `TADDaemon.exe`. The game
and the original 32-bit Content Manager must agree on installed assets, dependencies and
validation results, even after a database repair or an interrupted save.

The [Win32 offline service](PORT_PLAN.md#taddaemon-and-the-game-client) works with the original
game and Content Manager. It keeps periodic saves and uses SQLite 3.55.0. The separate
RPC client library has not yet replaced the client inside `trainz.exe`.
The [Win32 tester ZIP](notes/TADDaemon.md#offline-service-checks) needs the x86 Visual C++
Redistributable and a disposable offline copy of build 61388 (`trainz.exe` file
version `1.5.0.61388`), not the lab launcher.
See the [daemon notes](notes/TADDaemon.md) for shared code, request paths, database
formats, [snapshot checks](notes/TADDaemon.md#snapshot-checks) and [private write and recovery tests](notes/TADDaemon.md#private-profile-checks).

🔒 This repository holds **only our own work**. It contains no game files, no original DLLs, no decompiled code and
no Jet SDK files. The modules in `src/jet/` are a clean C++ rewrite made by studying the game's binaries. You need
your own installed copy of the game to build against it, test it or run it.

## ✍️ From author
I am not programmer, but i wanted project like that long time and i guess many people do. So, seeing ai boom
in decompiling and rewriting games i decided try do same thing and its already did lot of work.
I published there stuff that people can work with to help speed up process and make it faster.

See [Progress](#-progress) below for the current estimate.
It's planned to reverse engine and game, after that start to rewrite and optimize the game. 
Main goal also is save compatibility with addons

💬 Here is a discord server, so you can join and talk here!
https://discord.gg/DmqMJGtCZ

## 📊 Progress

<!-- progress:start -->
Win32 replacement progress, weighted by original code size. Complete modules count whole; partial Jet modules count the code behind our exports (`tools/progress.py`, 2026-12-31).

```
🌍 Whole project      ████████████░░░░░░░░░░░░░░░░░░  40.9 %   5,511 KB left of 9,331

🧩 Jet engine         ██████████████████████████████ 100.0 %       0 KB left of 2,208  19/19 modules
  🔧 Engine core      ██████████████████████████████ 100.0 %       0 KB left of   378  4/4 modules
  🎮 Input            ██████████████████████████████ 100.0 %       0 KB left of   103  3/3 modules
  🎨 Graphics         ██████████████████████████████ 100.0 %       0 KB left of 1,355  8/8 modules
  🪟 User interface   ██████████████████████████████ 100.0 %       0 KB left of   354  2/2 modules
  🐞 Debug            ██████████████████████████████ 100.0 %       0 KB left of    18  2/2 modules

🚂 Game               ░░░░░░░░░░░░░░░░░░░░░░░░░░░░░░   0.0 %   5,434 KB left of 5,434  0/2 modules
💾 TADDaemon          ██████████████████████████████ 100.0 %       0 KB left of 1,612  1/1 modules
💤 Not seen loaded    ░░░░░░░░░░░░░░░░░░░░░░░░░░░░░░   0.0 %      76 KB left of    76  0/2 modules
```

TADDaemon's 100% counts the standalone Win32 offline replacement, not behavioral
equivalence. [U13](MODLOG.md#taddaemon--u13-win32-tester-build) qualified the tester
build. The separate [FP6 review](notes/TADDaemon.md#fp6--independent-review) closed
the comparison with 23 documented exceptions. Online services and a full x64 daemon
are outside this coverage.

| Group | What it is |
|---|---|
| 🔧 Engine core | Jet: memory, strings, files, .ja archives, config, threads, logs, resources |
| 🎮 Input | Jet: keyboard, mouse, joysticks, key bindings |
| 🎨 Graphics | Jet: 2D/3D scene, meshes, materials, water; OpenGL and DirectX 9 renderers (picked in the launcher) |
| 🪟 User interface | Jet: windows, buttons, menus, fonts |
| 🐞 Debug | Jet: debug console and overlays |
| 🚂 Game | trainz.exe: simulation, trains, routes, Surveyor, TrainzScript, assets; TNI plugin API |
| 💾 TADDaemon | Asset database service: indexing, dependencies, validation, saves, backups and repair |
| 💤 Not seen loaded | Jet: Lexer (nothing references it), movie player (not loaded at the menu; re-check in a session) |

Plan steps finished: 12 of 14 (`PORT_PLAN.md`). After the 32-bit replacement come the x64 build and the add-on compatibility tests.

<details><summary>Per module</summary>

| Module | Code | Functions | Exports ours | Status |
|---|---:|---:|---:|---|
| 🔧 **Engine core** | | | | |
| Kernel_7c | 52 KB | 534 | 256/256 | ✅ done |
| KernelStandard_7c | 286 KB | 2,250 | 1762/1762 | ✅ done |
| KernelResources_7c | 10 KB | 118 | 51/51 | ✅ done |
| KernelResource_7c | 31 KB | 396 | 187/187 | ✅ done |
| 🎮 **Input** | | | | |
| InputWin32_7c | 12 KB | 100 | 1/1 | ✅ done |
| InputSystem_7c | 71 KB | 560 | 327/327 | ✅ done |
| InputDirectX_7c | 19 KB | 122 | 1/1 | ✅ done |
| 🎨 **Graphics** | | | | |
| Render2DCore_7c | 17 KB | 167 | 85/85 | ✅ done |
| RenderSystem_7c | 351 KB | 3,628 | 2687/2687 | ✅ done |
| Render3DCore_7c | 458 KB | 3,168 | 2500/2500 | ✅ done |
| Render3DFoundation_7c | 194 KB | 1,453 | 1084/1084 | ✅ done |
| Render3DExtension_7c | 38 KB | 326 | 186/186 | ✅ done |
| RenderOpenGL_7c | 135 KB | 944 | 51/51 | ✅ done |
| RenderDirectX9_7c | 70 KB | 404 | 41/41 | ✅ done |
| WaterSystem_7c | 92 KB | 714 | 490/490 | ✅ done |
| 🪟 **User interface** | | | | |
| InterfaceSystem_7c | 319 KB | 3,358 | 2022/2022 | ✅ done |
| InterfaceResources_7c | 34 KB | 345 | 169/169 | ✅ done |
| 🐞 **Debug** | | | | |
| DebugSupport_7c | 16 KB | 201 | 119/119 | ✅ done |
| DebugInterface_7c | 3 KB | 50 | 38/38 | ✅ done |
| 🚂 **Game** | | | | |
| trainz.exe | 5,411 KB | 45,438 | - | ⬜ not started |
| trainznativeinterface.dll | 23 KB | 369 | - | ⬜ not started |
| 💾 **TADDaemon** | | | | |
| TADDaemon.exe | 1,612 KB | 13,648 | - | ✅ done (Win32 offline) |
| 💤 **Not seen loaded** | | | | |
| Lexer_7c | 18 KB | 233 | 0/185 | ⬜ not started |
| DSMoviePlayer_7c | 58 KB | 728 | 0/1 | ⬜ not started |

Local exports measure ownership, not behavioral parity. The Win32 DirectX 9 and OpenGL displays ran Elevated Railroad without their original DLLs. Extension passed standalone plugin tests but was not loaded by that route. Both UI modules ran QuickDrive and Elevated Railroad without their originals. DebugInterface loaded in both processes; DebugSupport was exercised separately. See the [graphics](notes/Graphics.md), [interface](notes/Interface.md) and [debug checks](notes/Debug.md).

</details>
<!-- progress:end -->

## 🗂️ What is here

- 🗺️ `PORT_PLAN.md`: the approach and the numbered queue of next steps.
- 📒 `MODLOG.md`: confirmed facts about the binaries (with addresses) and what each step did and measured.
- 📝 `notes/`: per-module analysis (`KernelStandard.md` is the main one: units, layouts, kept bugs, test notes).
  `notes/data/*.py` and `notes/ghidra/*.java` are the scripts behind it (their data dumps are not included).
- `src/common/`: shared KUID and stream codecs, command IDs and local transport (`trainz_common.lib`).
- `src/trainz/`: game code, currently the RPC client (`trainz_client.lib`).
- `src/taddaemon/`: asset index, local packages, dependency database, filters, persistence and RPC (`taddaemon_server.lib`). The experimental Win32 service runs separately from the original game. See [offline builds](notes/TADDaemon.md#offline-service-checks).
- 🧩 `src/jet/`: the rewritten Jet modules and their tests (CMake), one folder per group from the table above:
  - ⚙️ `core/`: `Kernel_7c`, `KernelStandard_7c`, `KernelResource_7c`, `KernelResources_7c`.
  - 🎮 `input/`: `InputSystem_7c`, `InputWin32_7c`, `InputDirectX_7c`.
  - 🎨 `graphics/`: `Render2DCore_7c`, `RenderSystem_7c`, `Render3DCore_7c`, `WaterSystem_7c`,
    `Render3DFoundation_7c`, `Render3DExtension_7c`, `RenderOpenGL_7c` and `RenderDirectX9_7c`.
    See the [Win32 graphics checks](notes/Graphics.md).
  - `ui/`: `InterfaceResources_7c` and `InterfaceSystem_7c`. See the [interface fixtures](notes/Interface.md).
  - `debug/`: `DebugInterface_7c` and `DebugSupport_7c`. See [retail diagnostics](notes/DebugOverview.md).
  - 📐 `include/jet/`: our declarations of the Jet classes with their binary layouts.
  - 🧪 `tests/diff_*.cpp`: differential tests. Registry-dependent tests compare separate processes so the
    two plugin sets do not share a registry.
- 🔍 `probe/`: PowerShell scripts that start the game and check the menu, real input and the Launcher.
- 🛠️ `tools/`: export / import dumps, `.def` and import-library generation, thunk checks, the SSE lifter,
  screenshots through desktop duplication, census.
- 🐉 `ghidra_scripts/`: headless Ghidra scripts (function stats, decompile, vtables, TrainzScript native mapping).
- 🧭 `ghidra_maps/`: function and vtable tables (addresses, sizes, names) from Ghidra. `ghidra_maps/jet/` has the
  same group folders (`core/`, `input/`, `graphics/`, `ui/`, `debug/`, `not_loaded/`); `ghidra_maps/trainz/` is
  the game.
- 📜 `gs_native_api.tsv`, `gs_native_handlers.tsv`: the TrainzScript native API and the trainz.exe address of each.

## 🔨 Building (32-bit drop-in modules)

Requirements: Visual Studio 2022 or later (x86 tools), CMake 3.28+ (4.2+ for Visual Studio 2026), Python 3
with `pefile`, and an installed Trainz 2012 (build 61388). `KernelStandard_7c` needs libjpeg-turbo for
`x86-windows-static-md`. The combined Win32 build (`-S src`) also needs zlib (`zs.lib`) from
that triplet and fetches the pinned SQLite 3.55.0 amalgamation. For the 3.7.10 control
use `-DTAD_REFERENCE_SQLITE=ON`; see [offline configuration](notes/TADDaemon.md#snapshot-checks). The experimental
[TADDaemon executables](notes/TADDaemon.md#offline-service-checks) are for disposable copies only.

Pass local paths to CMake on the first configure with `-DNAME=path`. Set `EXPORTS` and `IMPLIB` to the
directories generated from your game files by `tools/dump_exports.py` and `tools/gen_implib.py`, and `VCPKG_X86`
to the installed `x86-windows-static-md` directory. Set `ORIG_KS`, `ORIG_IS` and `ORIG_RS` to the original
`KernelStandard_7c.dll`, `InputSystem_7c.dll` and `RenderSystem_7c.dll` files used for build-time tables.
For `ui/`, include both UI export tables. `ORIG_UI` defaults to `InterfaceSystem_7c.dll` alongside
`ORIG_KS`; the build extracts the 8a font into the build directory. The Win32 controls use x86 MASM.
For the new graphics targets, include export tables for `Render3DFoundation_7c`,
`Render3DExtension_7c` and `RenderDirectX9_7c`. For Win32 OpenGL also generate `cg.lib` and `cgGL.lib`
with `tools/gen_implib.py` from the export tables of the game's `cg.dll` and `cgGL.dll`. The
corresponding 32-bit DLLs must be in the test fixture. Keep game files and generated tables out of Git.
Include export tables for both debug modules. See the [graphics](notes/Graphics.md#win32-fixture),
[UI](notes/Interface.md#win32-fixture) and [debug](notes/Debug.md#win32-fixture) fixtures for
dependencies and DLL names.

Once per build 61388 fixture, extract `animatedLit` and the shadow, haze and water programs
from your unmodified DLLs into the same private directory as the export tables.

```
python -I tools/extract_animated_lit.py "<game-bin>/Render3DCore_7c.dll" "<EXPORTS>/AnimatedLit.inc"
python -I tools/extract_graphics_programs.py "<game-bin>" "<EXPORTS>"
```

```
cmake -S src/jet -B build32 -A Win32
cmake --build build32 --config Release
```

For **differential tests**, use an isolated copy of `bin` with both the renamed original
(`Render3DCore_7c_orig.dll`) and the replacement. Run the matching test there, for example
`diff_r3d_u9b_rem.exe . 1000`. For [in-game checks](notes/agents/cutover.md#in-game-checks-build-61388),
use a separate copy of the complete game and its data, **without** the renamed DLL.
See the [Jet parity plan and gates](JFP_PLAN.md) and [technical runbook](notes/JFP.md) for the frozen reference set, test catalog,
isolated Win32 runner and the distinction between replacement and functional coverage.

For a combined Win32 build configure `cmake -S src -B build32-all -A Win32` with the same
Jet dependency paths, then `cmake --build build32-all --config Release`. Use a fresh build
directory, not the existing Jet-only or old `src/trainz` cache. To build just the client,
server and shared tests, follow the [fixture instructions](notes/TADDaemon.md#win32-fixture).

Extra, not in the original game: with our `KernelStandard_7c.dll`, start the game windowed with `-borderless`
(or put `-borderless` into `trainzoptions.txt`) to get a borderless window that covers the whole monitor.

### Win32 C++ navigation

Use [jet_lsp.py](tools/jet_lsp.py) with Python 3 and clangd on PATH (tested with clangd 23.1.0).
Keep the Visual Studio build. In an **x86** VS Developer PowerShell with CMake and Ninja on PATH,
configure a separate compilation database from the six paths in the working Win32 cache:

```powershell
$paths = Get-Content build32/CMakeCache.txt | Where-Object { $_ -match '^(EXPORTS|IMPLIB|VCPKG_X86|ORIG_KS|ORIG_IS|ORIG_RS):' } | ForEach-Object { "-D$_" }
cmake -S src/jet -B build32-clangd -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_EXPORT_COMPILE_COMMANDS=ON @paths
cmake -S src -B build32-all-clangd -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_EXPORT_COMPILE_COMMANDS=ON @paths
$inputs = ninja -C build32-clangd -t targets all | Where-Object { $_ -match '^(generated/.*\.h|[^:]+_forwards\.cpp): CUSTOM_COMMAND$' } | ForEach-Object { $_.Split(':')[0] }
if ($inputs) { ninja -C build32-clangd @inputs }
```

In the local `src/jet/.clangd`, use the Win32 target even on an x64 host:

```yaml
CompileFlags:
  CompilationDatabase: ../../build32-clangd
  Add: [--target=i686-pc-windows-msvc]
```

```powershell
$file = 'src/jet/graphics/WaterSystem_7c/WaterTiled.cpp'
python -I tools/jet_lsp.py definition $file 93 GetCamera
python -I tools/jet_lsp.py hover $file 87 Add
python -I tools/jet_lsp.py references $file 87 Add
```

Use a 1-based column instead of a name for ambiguous lines. The first index can take minutes.
Repeat configuration and input generation after changing build inputs. Check direct exports and
virtual dispatch separately: a source reference search cannot find every binary caller.

## 🤝 How to help

Pick the next step in `PORT_PLAN.md`, read the notes for its module, and follow the existing pattern: rewrite a
unit, add its names to `implemented.txt`, write or extend a differential test until it shows 0 mismatches, then
check in game. `MODLOG.md` records what has been measured. Then refresh the progress block above with
`python -I tools/progress.py --write`.


