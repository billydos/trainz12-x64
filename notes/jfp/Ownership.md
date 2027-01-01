# JFP2.6–2.7 — a last release across four DLLs

**Win32 Release 61388, single thread.** [jfp_ownership.cpp](../../tools/jfp_ownership.cpp)
uses the real `InputDirectX` factory and `Jet::InputDevice` in `InputSystem` as
its retaining consumer. `Kernel` owns the factory association and `KernelStandard` (KS)
owns both the reference operations and the allocator. No patched slots, stand-in driver,
renamed peer, hardware initialization, game process or profile. This is not a test of
DirectInput acquisition or of the plugin manager at process shutdown.

## Observed

One retail process, four separate processes substituting **only** KernelStandard,
Kernel, InputSystem or InputDirectX, and a sixth using all local Jet DLLs in this fixture
(including KernelResource). All six returned 0; all five `observations.tsv` comparisons
matched retail byte for byte (26 observations each). Private evidence:
`.scratch/jfp2/ownership/witness-fnp33hy6/<case>/{observations,tables}.tsv`.
Same EXE SHA-256 `3aada9ca2ba5a693f9df1c501aac05f9afc80ba5e2dd49509f11244ad2886b26`;
replacement hash prefixes in that order `d2cfab64156ce681`, `7d31a82af73dfdfd`,
`c025ea416b780b1b`, `211f18b827f46288`. Retail hashes: [manifest](../../tools/jfp/originals.tsv).

1. A separate complete `new InputDriver` (size `18` hex) had its ReferenceCount at
   `+10`, vtordisp zero and one reference. Release returned true; the next same-size
   `Alloc::New` returned its address.
2. Kernel lookup by the archived `DirectX` ID returned code 0 and a factory. Its library
   (`factory+18` pointer, count at library `+8`) had one reference. Factory slot 3
   returned a driver with that factory at `+8`, the requested `GetID()`, a ReferenceCount
   at `+18`, vtordisp zero and count one. Library refs rose to two.
3. `new InputDevice(driver)` retained that very pointer at `+22c`; device refs one
   (ReferenceCount at `+c`), driver refs two. Releasing the caller's driver reference
   returned false and left one. **The device destructor was the final driver owner.**
   Releasing the device returned true. Library refs fell to one; the next `Alloc::New(20)`
   and `Alloc::New(238)` in their respective classes returned the driver and device
   addresses. Both fresh blocks went back to KS. Only then did the caller release the
   lookup reference. No reads through dead objects; the nested release's AL was not sampled.

Live tables and targets, hexadecimal module-relative RVAs. Each entry's module was checked
by address. The matching single swap supplies the local column. `Init` was read, not called.

| Owner and role | Slots | Retail table → targets | Local table → targets |
|---|---|---|---|
| InputSystem complete InputDriver RC | 0,1 | `15358 → 5350,5380` | `1365c → 6066,5d6c` |
| InputDirectX factory | 3 | `9aa0 → 1ed0` | `7434 → 27c0` |
| InputDirectX driver primary | 0 | `9ac0 → 2230` | `739c → 4040` |
| InputDirectX driver RC | 0,1 | `9adc → 2aa0,2a90` | `73b8 → 2913,1716` |
| InputSystem device RC | 0,1 | `16cb0 → 12c2a,f300` | `1352c → 104f1,5d64` |

## Why the offsets and ownership matter

Static x86 instruction review (pefile/Capstone, JFP1 exports and slots); RVA pairs below
are **retail/local**. This explains the measured transitions, not a breakpoint trace.

- The EXE pushes the hidden complete-object flag **1** at `11b6` before calling InputSystem
  ordinal 20. `2260/5a60` tests it at `228b/5a8c`; nonzero installs the base's own vbtable
  and initializes count `+14`. Both call Kernel `PluginInstance` (`1bd0/9410`) with ECX
  at object `+4` and flag **0** (`22bf/5abc`); this skips a second virtual-base construction.
- The factory instead allocates `20` at `1ef4/27ef`. Retail helper `20e0` (call `1f0e`)
  corresponds to local inline code at `2807`: install the derived vbtable at `+4`, set
  count `+1c` to one and pass **0** to InputDriver (`2127/281c`, calls `212e/282b`).
  Intermediate vtordisp writes differ: InputSystem `22e1` stores zero, local `5ae0–5ae3`
  stores vb displacement minus `c` (here `14 - c = 8`). InputDirectX overwrites it with
  displacement minus `14` at `2151/284d`, giving the observed zero. The intermediate
  value was not sampled or tested during exception unwinding. `1f32/2878` assigns the
  factory to the `+4` PluginInstance. Kernel `1c58/a3f6` calls factory slot 0;
  `c717/a3c7` increments the library count, **not** the driver's.
- InputSystem `f239–f243/5a39–5a42` follows `driver + 4 + vbtable[1]` to call KS
  AddReference (`3d3d0/498f0`). KS ReleaseReference (`3d3e0/4aaa0`) decrements at
  RC `+4`; zero calls slot 0 with RC on the stack (`3d3f6/4aaad`). For the device this
  goes to KS `3d3b0/4a120`, which calls slot 1 with ECX = RC and delete flag **1**.
  InputSystem `f300/5d64` subtracts `c`. Retail `f180` calls destructor `f260`;
  local `5d80` inlines it. `f2c0/5dd9` releases the driver through the same vbtable
  calculation before the device block goes to KS at `f18f/5e13`.
- Driver slot 0 subtracts vtordisp and **8** from the stack `this` before jumping to
  Kernel `PluginInstance::DeleteThis` (`9440/a580`). This is **not** yet the address
  of the PluginInstance: subtract another `c` to reach `driver+4`. Kernel saves the
  factory, reloads the virtual base and calls slot 1 with flag **1** (`945a–945c/a585–a594`).
  InputDirectX `2a90/1716` adjusts ECX by vtordisp; `2170/1b90` recovers the allocation
  by subtracting `18`, calls the RC destructor (`2181/1c06`) and passes the allocation
  to KS (`2193/1c1f`). Only after returning does Kernel call factory slot 1
  (`9468/a59e`), decrementing the library count (`c747/be0b`).
- KS Delete caches eligible blocks at `11f9/4a0da`; New pops the head at `1134/4a919`.
  Exact address reuse witnesses return to the **Jet allocator**, not OS or CRT heap
  reclamation. This control assumes unsaturated size classes and no competing allocation.
  No array-delete equivalence: retail InputSystem `f145` tests flag bit `2` for a vector
  path; the inspected local `5d80` body instead has tests of `1` and `4` at `5e03/5e07`.
  No such alternate flags, nonzero final vtordisp or concurrent release tested.

Supplemental, not substitutes: `src/jet/tests/diff_ks_alloc.cpp:443–479` uses its own
RC slots, `diff_is_dev.cpp:52` a driver-shaped block, and `diff_iw32.cpp:181–193,419`
substitutes plugin operations. `plugin_probe.cpp:149–160,174–187` uses real type lookup
and codec release but does not measure the nested device → driver free.

## Reproduce

From the repository root in an x86 MSVC developer PowerShell with the [JFP0 build and
VC80 control](../JFP.md#vc80-control) (`crt.rsp` must point to the current `crt.lib`):

```powershell
New-Item -ItemType Directory -Force .scratch/jfp2/ownership | Out-Null
Push-Location .scratch/jfp2/ownership
cl /nologo /c /std:c++17 /EHsc /O2 /MD /W4 /I..\..\..\src\jet\include ..\..\..\tools\jfp_ownership.cpp
link /nologo /manifest:embed jfp_ownership.obj /libpath:..\..\jfp0\build KernelStandard_7c.lib Kernel_7c.lib InputSystem_7c.lib '@..\..\jfp0\crt.rsp'
Pop-Location
```

Require successful compile and link. The EXE imports normal-name KS, Kernel and InputSystem;
Kernel loads InputDirectX through `plugins.ini`. Use a fresh directory per run. stdout
is the comparison; stderr records live addresses normalized to their owning modules.
Exit 1 is an observation mismatch, 2 a loader-policy or table-owner failure.

```powershell
@'
import os, shutil, subprocess, sys, tempfile
sys.path.insert(0, 'tools')
from jfp_inventory import RETAIL, BUILD, LAB, DATA, digest, rows, require
work = LAB.parent / 'jfp2/ownership'
exe = work / 'jfp_ownership.exe'
run = work / tempfile.mkdtemp(dir=work, prefix='witness-')
print(run, digest(exe))
stock = {r['path'][4:]: r['sha256'] for r in rows(DATA/'originals.tsv') if r['path'].startswith('bin/')}
local = {r['module']+'.dll': r['dll_sha256'] for r in rows(LAB/'scans/abi.tsv')}
modules = ['KernelStandard', 'Kernel', 'InputSystem', 'InputDirectX']
files = [m+'_7c.dll' for m in modules+['KernelResource']] + ['plugins.ini', 'ijl10.dll']
files += [p for p in stock if p.startswith('Microsoft.VC80.CRT/')]
for case in ['retail', *modules, 'local']:
    d = run / case
    d.mkdir()
    shutil.copyfile(exe, d/exe.name)
    for name in files:
        swap = name == case+'_7c.dll' or (case == 'local' and name in local)
        target = d/name
        target.parent.mkdir(exist_ok=True)
        shutil.copyfile((BUILD if swap else RETAIL)/name, target)
        require(digest(target) == (local if swap else stock)[name], target)
    root = os.environ['SystemRoot']
    env = dict(SystemRoot=root, PATH=root+'\\System32', TEMP=str(d), TMP=str(d))
    p = subprocess.run([d/exe.name], cwd=d, env=env, capture_output=True, timeout=10)
    (d/'observations.tsv').write_bytes(p.stdout)
    (d/'tables.tsv').write_bytes(p.stderr)
    require(p.returncode == 0 and p.stdout and p.stderr, (case, p.returncode))
    require(p.stdout == (run/'retail/observations.tsv').read_bytes(), case)
'@ | python -B -
```
