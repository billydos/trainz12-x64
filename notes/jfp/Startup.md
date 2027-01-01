# JFP2.8 — Win32 startup and process exit

**Leaf lifetime matched; full graph differs (D013).** On build 61388 the retail and
local DebugInterface (DI) each retained one KernelStandard (KS) string reference on attach, released it on explicit leaf
unload, retained it again on reload and restored the KS-only count during process exit.
This is not a test of unloading a renderer, a controller or an active plugin graph.

## Binary evidence

Hex RVAs below are from PE imports, CRT pointers and focused Capstone x86 decoding, not
live addresses. SHA-256 prefixes: KS `cc6c944c233824e2` / local `d2cfab64156ce681`;
DI `961bdbb9fd3d5c1c` / local `f80f4fe68806384d`. See [JFP1](Correspondence.md) for
the scope of the retail map. The link maps identify the local initializers.

- **KS retail:** CRT slots `51460/51464` point to allocator initialization `50650` and
  free-list setup `50670`. Slot `51468` points to `50a80`, which registers `50e20` at
  `50aa3–50aa8`. Slot `5146c` points to `506b0` → `2ebb0`. Guard `ae268` bit 0 gates
  locale category 2 (`.ACP`), thread ID store `2ec01` → `add40`, cache creation `390b0`
  (`30` bytes, `3e5` buckets, pointer `adc14`), and TLS creation `40830`. `2ec1d` appends
  `50d90` → `2ec50` to `acb70`. `50e30–50e3f` decrements `adc24` before indirect dispatch.
  The shutdown body destroys and clears the cache, sets `adbf5`, calls `2f6b0` (Log::Done),
  then destroys and clears TLS (`add44`). Slot `51478` is already pool setup (`50700`),
  not the first allocator initializer.
- **KS local:** slots `88304/88308/8830c` point to `19fc0/1a200/1a120`. `1a205` registers
  `876e0`. The guarded initializer (`cfa64`) stores the thread ID at `f406c`, allocates
  `30` bytes, calls `51500` with `3e5`, stores the cache at `cfad0`, calls `5a570` and
  appends `4abb0` at `1a1b1`. `87712–8771f` decrements `cea5c` before dispatch via `cea60`.
  `4abb0` destroys and clears the cache, sets `cfad4`, calls `447f0` and destroys and
  clears TLS (`f4070`). Compare `src/jet/core/KernelStandard_7c/Memory.cpp:165–232`.
  These are **static** shutdown paths. The process observer below samples **before** KS
  teardown; neither the last KS callback nor final heap state was observed.
- **DI retail:** `14ef` calls KS `ExceptionHandler::Main` through IAT `2040`, passing
  `1460`. Reason 1 selects `1473` (jump-table entry `14b8`). `1496–14a5` passes `NULL`
  (four text bytes at `2114`) and the cache from IAT `203c` to `Create` via `2038` and
  stores the result at `43f0`. CRT slot `20b8` → `1de0` registers `1e40`, which conditionally
  calls KS `Destroy` via `2048` at `1e57`. Slot `20ac` → `1db0` registers camera-ring
  cleanup `1df0` earlier. The extra registration `1dd0` → `1e70` tests another slot
  (`43ec`); it is not evidence of a second live reference.
- **DI local:** `161d` → `164c` → IAT `3030` passes `1500`; reason 1 creates the string
  via `1546` → `1634` → IAT `3028` (literal `30dc`, imported cache `3034`). Assignment
  to `513c` increments the node and cache counts at `15a1/15ab`, then drops the temporary
  at `15d6`. Slots `30a4/30a8` → `1000/1010` register `27f0/2870`; `28b0` → `163a` →
  IAT `3024` releases the name. See `src/jet/debug/Module.cpp` and [Debug](../Debug.md).
  A net retain does not establish identical intermediate writes or lock behavior.

## Observed leaf lifetime

Private evidence: `.scratch/jfp2/startup/tmp0z4eo6z1/{retail,local}/` (`events.tsv`,
`exit.tsv`, `status.tsv`, `stderr.log`); host SHA-256 prefix `6aa1996913389ac5`, observer
`8a696488becb8100`. Each process loaded its own normal-name KS, `jfp_detach.dll`, then
its own normal-name DI twice. Actual paths matched the corresponding staging directory.
The VC80 `8.0.50727.6195` manifest request resolved to **WinSxS 8.0.50727.9680** in both,
not the adjacent copy. Ordinal 1 belonged to KS at `1240` / local `48e30`, DI at `1170` /
local `1020`. The probe also checked each selected export's containing image without taking
another loader reference. It did not enumerate all IAT targets or all process modules.

| Observation | Retail | Local |
|---|---:|---:|
| KS cache buckets; recorded ID = executing thread | 997; 9316 | 997; 9788 |
| KS `liveRefs` (+4): KS only → DI → DI absent → DI again | 9 → 10 → 9 → 10 | 9 → 10 → 9 → 10 |
| DI portal data / toggle function RVA | `404c` / `1090` | `5000` / `1480` |
| Fresh state → toggle on **each** attach | true → false | true → false |
| Observer `DLL_PROCESS_DETACH`, non-null reserved; same KS cache, refs | yes, 9 | yes, 9 |
| Child exit | 0 | 0 |

Cache and TLS remained non-null and unchanged and `isFinished` stayed false at the host
snapshots. DI was absent by name after the sole `FreeLibrary`; the reloaded base happened
to repeat. The restored flag, not address reuse, witnesses fresh state. The observer loads
between KS and DI and retains only a borrowed KS data location, the original cache pointer
and two already-open output handles. Its termination callback records the active nodes
and count if the cache pointer still matches. No Jet calls or loader operations occur there. A host return marker
or exit zero without that separate record does **not** witness the release. The count is
aggregate; attribution to the DI name also uses the above static path.

## D013 — 19 DLLs and load prefixes

The extended observer (host `3bd9df263033a6f3`, DLL `1931e83c94b5460a`) reproduced the leaf
trace. In `all`, each side explicitly loaded all 19 modules; none of the requested images
was already mapped at its explicit load. Both returned 0. `liveRefs` was 32 through
InputDirectX, **175 / 128** after RenderSystem and **811 / 553** after DebugSupport.
Differences at attach can include lazy construction. The important comparison is later:
the same cache held **9 / 23** at the process-detach observer. The private evidence is in
`.scratch/jfp2/startup/tmpyn8ayiss/`. Each `nodes.bin` record contains little-endian uint32
reference count and byte length, then that many text bytes. The observer walks the cache
without interning strings and requires the sum to agree with `liveRefs` before writing
`exit.tsv`. This assumes a quiescent cache with intact chains, not a crash or concurrency probe.

Repeated for each of the 17 prefixes after DI in separate process pairs. Both multisets
matched the nine KS references through InputDirectX. Starting with **RenderSystem**, every
local prefix retained exactly one extra reference to each of eleven shared texture names
and three material names. No other node differed. No manual renderer unload.

- `TextureData.cpp:60–62` placement-constructs eleven names in `RsRsD069` (local `a6bcc`),
  without array destruction. Retail initialization `5e3a0` stores to `b872c` onwards.
  At `61810` the destructor iterator takes **11 × 4** there with element routine `54eb0`
  (`54ec4` calls KS `PStringCache::Destroy`). Do not confuse `617f0` at `b8700` with
  the name array. `61810` is not a separate JFP1 function entry.
- `MaterialStatics.cpp:119–124,138–140` transfers three node references to raw storage
  (`a6a38/3c/40`) without matching destruction. Retail `61410/61440/61780` read
  `b8690/b8694/b86d8` and conditionally call Destroy at `61427/61457/61797` for
  `m.`, `StringNotFound` and `Materials` respectively.

This establishes missing releases **before KS termination**, not a persistent OS leak,
the behavior of an active renderer or the state after the KS cache is destroyed.

## Repeat

Use the [JFP0](../JFP.md) x86 Release cohort and validated originals, including `crt.rsp`
and `crt.lib` from the VC80 control (no relink of other probes needed). From the root in
an x86 MSVC developer shell (`cmd`):

```bat
if not exist .scratch\jfp2\startup mkdir .scratch\jfp2\startup
pushd .scratch\jfp2\startup
cl /nologo /std:c++17 /EHsc /O2 /W4 /MT /I..\..\..\src\jet\include /DJFP_DETACH /LD ..\..\..\tools\jfp_startup.cpp /Fojfp_detach.obj /Fejfp_detach.dll
cl /nologo /std:c++17 /EHsc /O2 /W4 /MT /I..\..\..\src\jet\include /c ..\..\..\tools\jfp_startup.cpp
link /nologo /manifest:embed jfp_startup.obj @..\..\jfp0\crt.rsp
popd
```

In PowerShell from the root, run the following for `leaf`. Change the last argument to
`all` for the **19-DLL** experiment (`jfp_startup.exe all`, x86 `d3dx9_42.dll` required).
Append the last DLL name, e.g. `all RenderSystem_7c.dll`, to stop at a load prefix.
Each run needs fresh directories; `exit.tsv` and `nodes.bin` are created exclusively.
Use short ANSI paths.

```powershell
@'
import ctypes, os, shutil, subprocess, sys, tempfile
from pathlib import Path
sys.path.insert(0, 'tools')
from jfp_inventory import BUILD, DATA, LAB, MODULES, RETAIL, digest, require, rows
mode = sys.argv[1]
require(mode in ('leaf', 'all'), mode)
modules = MODULES if mode == 'all' else {'KernelStandard_7c', 'DebugInterface_7c'}
root = LAB.parent / 'jfp2/startup'
run = Path(tempfile.mkdtemp(dir=root)); print(run, flush=True)
retail = {r['path']: r['sha256'] for r in rows(DATA/'originals.tsv')}
local = {r['module']: r['dll_sha256'] for r in rows(LAB/'scans/abi.tsv')}
ctypes.windll.kernel32.SetErrorMode(0x8003)
for side, src in [('retail', RETAIL), ('local', BUILD)]:
    d = run/side; d.mkdir()
    for name in ('jfp_startup.exe', 'jfp_detach.dll'):
        shutil.copyfile(root/name, d/name)
    for m in modules:
        name = m + '.dll'
        require(digest(src/name) == (local[m] if src == BUILD else retail['bin/'+name]), name)
        shutil.copyfile(src/name, d/name)
    for name in (['ijl10.dll', 'cg.dll', 'cgGL.dll'] if mode == 'all' else ['ijl10.dll']):
        shutil.copyfile(RETAIL/name, d/name)
    shutil.copytree(RETAIL/'Microsoft.VC80.CRT', d/'Microsoft.VC80.CRT')
    env = {k: os.environ[k] for k in ('SystemRoot','WINDIR','COMSPEC')}
    env.update(TEMP=str(d), TMP=str(d), PATH=str(Path(env['SystemRoot'])/'System32'))
    with (d/'events.tsv').open('wb') as out, (d/'stderr.log').open('wb') as err:
        cmd = [d/'jfp_startup.exe'] + (sys.argv[1:] if mode == 'all' else [])
        rc = subprocess.run(cmd, cwd=d, env=env, stdin=subprocess.DEVNULL, stdout=out, stderr=err,
                            timeout=15, creationflags=subprocess.CREATE_NO_WINDOW).returncode
    (d/'status.tsv').write_text(f'mode\texit\n{mode}\t{rc}\n', encoding='ascii')
    require(rc == 0, (side, rc))
    events = list(rows(d/'events.tsv'))
    require(events[-1]['event'] == 'return' and events[-1]['value'] == mode, side)
    refs = [int(r['value']) for r in events if r['field'] == 'live_refs']
    end, = rows(d/'exit.tsv')
    print(side, rc, refs, end)
    require(end['event'] == 'process-detach' and end['same_cache'] == '1', side)
    with (d/'nodes.bin').open('rb') as f:
        import struct
        nodes = {}
        while header := f.read(8):
            count, length = struct.unpack('<II', header)
            text = f.read(length)
            require(len(text) == length and count, side)
            nodes[text] = nodes.get(text, 0) + count
        require(sum(nodes.values()) == int(end['live_refs_hex'], 16), side)
        print(side, nodes)
    if mode == 'leaf': require(int(end['live_refs_hex'], 16) == refs[0], side)
'@ | python -B - leaf
```

`all` requests the remaining modules in the order in [the host](../../tools/jfp_startup.cpp),
without toggling the flag or manually unloading anything. Review the paths, `already-mapped`
rows, each reference delta and the final hex count separately; a difference from the KS-only
baseline is evidence to investigate, not proof of a leak. The event order describes explicit
requests and post-load snapshots, **not** every nested loader callback or the game's order.
No renamed peers, plugin configuration, plugin registration calls, active controllers, windows,
render devices, game files, profiles, TNI or daemon are needed. No forced-exit, crash,
concurrent load, late binding, application shutdown or final allocator qualification here.
