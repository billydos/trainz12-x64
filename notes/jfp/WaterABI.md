# WaterSystem — JFP2.1 / JFP2.5, D006

**FAIL, high: wrong receivers and argument sources, not a stack-size mismatch.**
The [JFP1 static finding](WaterSystem.md#d006--reconstruction_bug-high-activation-unproven)
now reproduces through retail `AlphaMaskCache::Add` / `End` with a deliberately submitted
Bump material. This demonstrates dispatch, **not** normal selection by the game. RVAs below
are hex for the JFP0 61388 cohort: WaterSystem_7c retail `594aeb40659280b3`, local
`341f008cfdef34a2`; Core = retail Render3DCore_7c `2a2ddc2222b4976c` (SHA-256 prefixes).

## Stack and caller evidence

- Bump construction is `__thiscall`, ECX = complete object, stack `+04` manager, `+08`
  hidden most-derived flag = 1. Retail `58e0`, test `590d`, local `5f30`, test `5f5b`;
  both initialize the virtual base at `+130`, forward 0 to WaterMaterial (`593f`, `5f91`),
  and `ret 8` (`5a07`, `6052`). The probe checked the constructed primary and secondary
  tables, RTTI locators and vbtable before interception. Live primary RVA `1d9ec` / `1f924`,
  byte slot `+3c` equals the owned export `5f60` / `69f0` (ordinal 370), no receiver adjustment.
- `RenderChunk` is void `__cdecl` on both sides: entry stack `+04` material (explicit
  receiver), `+08` display, `+0c` viewport, `+10` chunk, `+14` lights, `+18` modelView,
  `+1c` signed pass. No hidden return buffer or construction flag. Plain `ret` at
  `606b` / `6af5`. Retail `5f9b` reads `[esp+2c]` after four saves and four outstanding
  words: `+0c`, not `+14`. Local `6a2a` reads `[esp+3c]` after four saves and six
  outstanding words: `+14`. Local `6a1c` reads `[esp+3c]` **before** two of those pushes:
  `+1c`. Retail `5f93` reads `[esp+30]` at that earlier depth: `+18`.
- Core `AlphaMaskCache` ctor `2f90` takes ECX and flag 1 (`2fbd`, `304e ret 4`), installs
  `7d2a8` at `3000` and publishes the cache at `dca00` (`3035`). `Add` (`2e10`) stores
  chunk/material/modelView/lights in arrays at `+28/+34/+40/+4c` (`2e34/2e57/2e7a/2e9d`).
  `End` (`2ed0`, verified slot `+10`) loads display into EBX (`2ed1`), viewport into EBP
  (`2f1f`), then `2f23–2f48` calls `[material.vptr+3c]` after pushing -1, modelView,
  lights, chunk, EBP, EBX, material; `2f4d` adds `1c` to ESP. `2f81` dispatches `+08`
  (`2eb0`); the probe saw all four counts go from 2 to 0.
- Static only: Core `AlphaBlendCache::End` `1866/1873` takes the `+3c` route for a zero
  record field at `+10`; `18b4–18d0` pushes -1, record `+c/+8/+0`, viewport, display,
  material (`+4`). Cleanup `18d2` includes three prior words (`1870–1872`, `18ae`).
  The other branch calls `+44` at `18a7`; it is not evidence for this draw.

## Live witness

[The probe](../../tools/jfp_water.cpp) includes the unchanged `diff_ws_u8a.cpp` fixture.
It copies the primary slots through `+cc`, keeping the real draw pointer and replacing
only three state callbacks. Retail calls those as `__thiscall` (ECX, callee cleanup;
probe fastcall adapters ignore EDX); local calls cdecl slots on the display sentinel.
The probe intercepts the Water lighting import and three Core alpha-state imports, not
`Camera::GetViewTransform`. Distinct camera and light storage both have `+25c` clear
and readable matrix space at `+1b8` (Core `9f80–9f9c`); the light block is deliberately
padded so the wrong camera lookup is safe. Matrix identity is observed by address, not
by comparing float payloads. The pass is never dereferenced by the recorder.

One direct slot call (73, lights) and two real Core cache records (-1, lights then null)
per child completed. Both children exited 0; **raw stdout comparison exited 1, 15 of 38
lines different**, the same five events per draw:

| Event (retail / local call RVA) | Retail receiver and arguments | Local receiver and arguments |
|---|---|---|
| `+c8` `5f77 / 6a07` | material(display) | display(viewport) |
| `+54` `5f99 / 6a28` | display(modelView) | viewport(73 or -1) |
| Lighting `5ff9 / 6a85` | material(display, camera+1b8, chunk, program, lights, modelView, 0.375, false) | material(display, modelView, chunk, program, lights, lights+1b8 or null, 0.125, false) |
| `+c4` `6016 / 6a9e` | material(display, camera, modelView) | display(viewport, chunk buffer, modelView) |
| `+cc` `6065 / 6aec` | material(display) | display(viewport) |

Retail reads `[viewport+20]` at `5fbe/6003`; local passes lights to the dynamically
resolved camera call (`6a54–6a55`) and uses `[chunk+20]` at `6a99`. With null lights
retail retained the camera transform; local lost it. Opacity is material `+80` (0.75)
versus display `+80` (0.25), times chunk `+3c` (0.5). Both forwarded the distinct non-null
chunk program (`+f0`, index 0) to lighting and chunk `+38` with display, viewport, program,
1, 0; both called combiner `+14` and material vertex program `+4c/+3c`. Core requested
alpha test on, blend off, function 5 at 0.5, then test off, blend on, function 5 at the
saved 0.625. These are calls to recorders, not GPU state changes.

## Reproduction

Repository root, PowerShell with Python and the JFP0 files. The staged paired layout uses
normal names and retail dependencies; only Water changes. No catalog edits or renamed peers.

```powershell
New-Item -ItemType Directory -Force .scratch/jfp2/water | Out-Null
@'
import os, shutil, subprocess, sys, tempfile
from pathlib import Path
sys.path.insert(0,'tools')
from jfp_run import stage
root = Path('.scratch/jfp2/water').resolve()
subprocess.run(r'cmd /d /c call "C:\Program Files (x86)\Microsoft Visual Studio\18\BuildTools\VC\Auxiliary\Build\vcvarsamd64_x86.bat" && cl /nologo /std:c++17 /EHsc /MD /Od /RTC1 ..\..\..\tools\jfp_water.cpp', cwd=root, check=True)
for mode in ('retail','local'):
    with tempfile.TemporaryDirectory(dir=root) as tmp:
        folder = Path(tmp)/'bin'
        folder.mkdir()
        stage(folder, dict(probe='diff_ws_u8a', module='WaterSystem', fixture='paired'), mode)
        exe = shutil.copy(root/'jfp_water.exe',folder)
        env = {k:os.environ[k] for k in ('SystemRoot','WINDIR','COMSPEC')}
        env.update(PATH=env['SystemRoot']+'\\System32',TEMP=tmp,TMP=tmp)
        run = subprocess.run([exe], cwd=folder, env=env, capture_output=True, timeout=10)
        print(mode,run.returncode,run.stderr.decode(),run.stdout.decode())
        (root/(mode+'-cache.out')).write_bytes(run.stdout)
        (root/(mode+'-cache.err')).write_bytes(run.stderr)
        run.check_returncode()
a,b = [(root/(m+'-cache.out')).read_bytes() for m in ('retail','local')]
print('different lines',sum(x!=y for x,y in zip(a.splitlines(),b.splitlines(),strict=True)))
sys.exit(a!=b)
'@ | python -B -
```

The fixture bypasses Bump initialization and ordinary submission, supplies synthetic
manager/display/viewport/chunk/program objects and ends at process exit without testing
destruction. A real display could fail at the first incorrect dispatch; continuation here
is intentional, not evidence that the game reaches the later calls. No game, frame,
real lighting computation, shader setup or all-local dependency claim.
