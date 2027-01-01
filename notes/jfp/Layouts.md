# JFP2.2 — Win32 layout evidence

## Source constraints, not measurements

Run `python -B tools/jfp_layout.py` from the repository root. Under `.scratch/jfp2/`,
`layout-constraints.tsv` identifies the source relative to `src/jet`, first line, form,
subject, decimal bytes when literal and the constraint itself. `layout-summary.tsv` counts
occurrences per owner, **not** distinct types, objects, slots or passes. A repeated local
`Chunk` name is not a type identity. A zero is not evidence that the ABI is empty.

- Private files use their module directory. Public headers use ABI families: for example
  `Resource.h` → KernelResource, `Geometry.h`, `GfxLanguage.h` and `VertexFormats.h` →
  RenderSystem, `Render3DCore*.h` → Render3DCore. These are review groups, not claims about
  the caller, allocator or which translation units consumed a header. `shared` includes
  graphics support outside a module. `fixtures` is separate; an aligned probe buffer is not
  evidence of the alignment the original DLL requires.
- Scope: `.h` and `.cpp` under `src/jet`, excluding `tests/x64` and `tests/tni_allocator_probe.cpp`.
  The scanner reads line-leading `JET_LAYOUT32` and `static_assert` through `);`, splits the
  current flat `&&` clauses, and records size, alignment and offset predicates. A literal
  equality is distinct from an `expression`: e.g. `sizeof(Particle) + offsetof(BoneTransform,
  scale) == 0x170` does **not** fix either operand. `alignas`, `__declspec(align(...))` and
  `#pragma pack` are declaration sites, not computed `alignof` values. Type-dependent
  alignment and pack transitions retain their text. No attempt to infer alignment from size.
- Lexical only: no preprocessing, template instantiation, checking of conditional branches,
  propagation of packing, parsing of arbitrary C++ strings/macros or inference from pointer
  arithmetic. `Platform.h` makes `JET_LAYOUT32` a `static_assert` on Win32 and a tautology on
  Win64. A row by itself proves neither that the check was compiled nor that retail agrees.

## Compiled header sample

Private `/c` probes, MSVC 19.52.37032 x86, [JFP0](../JFP.md) packing and language flags.
Reproduce in an x86 developer shell in `.scratch/jfp2/layout/` with the following two
translation units. No DLL was loaded or linked. The `alignof` assertions compiled; sizes
and locations below are from the compiler layout reports, not from comments or from a
retail allocator. Offsets and sizes below are hexadecimal.

```cpp
// probe.cpp
#include <jet/InputSystem.h>
#include <jet/Geometry.h>
using namespace Jet;
static_assert(alignof(InputDriver) == 4);
static_assert(alignof(InputExtension) == 4);
static_assert(alignof(EmuDevice) == 4);
static_assert(alignof(Resource) == 4);
static_assert(alignof(RenderingCache) == 4);
static_assert(alignof(VertexProgramBasic) == 4);
```

```cpp
// callback.cpp
#include "ui/InterfaceSystem_7c/CallBack.h"
using namespace Jet;
static_assert(alignof(CallCpp<InputDriver>) == 8);
static_assert(alignof(CallCpp<InputExtension>) == 8);
static_assert(alignof(CallCpp<InputObserver>) == 8);
```

```bat
cl /c /EHsc /O2 /Ob2 /DNDEBUG /std:c++20 /MD /GR /Zc:wchar_t- /Zp8 /I../../../src/jet/include /d1reportAllClassLayout probe.cpp >dump.log 2>&1
cl /c /EHsc /O2 /Ob2 /DNDEBUG /std:c++20 /MD /GR /Zc:wchar_t- /Zp8 /I../../../src/jet/include /I../../../src/jet /d1reportAllClassLayout callback.cpp >callback.log 2>&1
```

| Jet type | Size | Selected compiled positions |
|---|---:|---|
| Resource | 5c | name 4, owner 8, refs 1c, internalRefs 24, status 28, observers 2c, locks 48, redirs 4c, size 50, dataSize 54, flags 58 |
| InputExtension | 10 | InputObserver 0, ReferenceCount 4, count 8, active c, exclusive d |
| EmuDevice | 360 | InputDevice 0 (ReferenceCount c), InputObserver 238, source 23c, queue 240, bindings 254, buttons 258, autoCenter 25c, axes 260, ranges 300 |
| InputDriver | 18 | primary vfptr 0, PluginInstance/vbptr 4, pluginFactory 8, vtordisp c, virtual ReferenceCount 10, count 14 |
| RenderingCache | 28 | vfptr 0, IListNode 4, vbptr c, name 10, priority 14, host 18, rendersGeometry 1c, enabled 1d, virtual ReferenceCount 20, count 24 |
| VertexProgramBasic | b4 | vbptr 4, virtual ReferenceCount 60, count 64, vtordisp 68, virtual VertexProgram 6c, second vbptr 70, display 74, vertexType a0, manager b0 |

`InterfaceSystem_7c/CallBack.h` aligns each method pointer to 8. The three **probe**
instantiations all place `object` at 8 and `method` at 10. For InputObserver and
InputExtension, `withArg` is at 18 and size is 20; for InputDriver, `withArg` moves to 20
and size to 30. A fixed callback stride inferred from one specialization is unsafe. This
is not evidence that retail instantiated these examples. Resource is also compile-only here.

## Paired constructor instructions

Static PE reads (pefile, Capstone x86-32), [JFP1](Correspondence.md) `exports.tsv` by exact
constructor/table spelling. Addresses are module RVAs **retail / local**, not preferred VAs.
SHA-256 prefixes: InputSystem_7c `b16597d009104cdd / c025ea416b780b1b`, RenderSystem_7c
`d14a9ec3eca8ea9c / e51403a0530d7599`. Inspect the first `0xd8` bytes at each constructor,
stopping at `ret`; read the signed 32-bit vbtable entries named below, not adjacent data.
For a virtual base, add its signed displacement to the **vbptr position**, not to the start
of the complete object. These are individual stores and address calculations, not a proof
of all paths or of final runtime state.

### InputSystem_7c

- `InputExtension` `6ef0 / b1f0`: count 1 at +8 (`6f04 / b1fd`), primary and secondary
  vfptrs at +0/+4 (`6f07,6f0d / b206,b20c`). Retail stores bytes 1,0 at +c/+d (`6f14,6f17`);
  local stores word 1 at +c (`b213`). Same final two bytes on x86, not the same write width.
- `EmuDevice` `2800 / 6600`: calls InputDevice at `282c / 662c`. Final table stores at
  `283f,2845,284c / 6643,6649,6650` target +0, +c and **+238**, respectively. The third
  table is `154dc / 136c8`, immediately before the source field at +23c in object layout.
  Both set +248 to ff (`287e / 669c`) and byte +25c to 1 (`28b3 / 6681`). This does not
  establish equal ordering of the queue allocation relative to other writes.
- `InputDriver` `2260 / 5a60`: zero hidden construction flag skips vbptr/base setup
  (`2298 / 5a97`). Otherwise `229a / 5a99` installs `16f0c / 13664` at +4, both tables
  `[0,c]`; the count at +14 starts at 1. Both pass `this+4` and flag zero to the Kernel
  PluginInstance constructor (`22c3 / 5ac1`, local via `1059f`). `22d4 / 5ad2` install
  secondary vfptr `15358 / 1365c` at +4+d, where d is the current table's second word.
  Both return with `ret 4` (`22fb / 5af8`).

**Open difference:** `22e1` writes zero at `this+d`; `5ae0–5ae3` writes `d−c` there.
They agree for the complete InputDriver (`d=c`), not necessarily when a derived class
supplies the vbptr. Retail callers include InputDirectX `212e` and InputWin32 `1194`
([JFP1](Correspondence.md) `boundaries.tsv`); a call edge alone does not establish d or a
subsequent read before overwrite. Also, the exported ordinary destructor
`??1InputDriver@Jet@@UAE@XZ` is `ret` at `2300`; local `5c70–5c92` reads `[ecx−c]`,
rewrites the primary vfptr at `[ecx−10]`, the secondary at `[ecx−c+d]` and the displacement
at `[ecx−10+d]`, then jumps via `105a5` to Kernel's PluginInstance destructor (IAT `13184`).
Do not treat this as the deleting destructor, or infer a leak, bad dispatch or observed
teardown failure. A derived-object witness must distinguish the transient writes and the
actual entry used.

### RenderSystem_7c

- `RenderingCache` `b750 / 2c9a0`: `b78e / 2c9d8` installs `6f220 / 5c358` at +c;
  signed words `[−c,14]` reach +20. Count 1 at +24 (`b79c / 2c9e6`), secondary vfptr
  `6f218 / 5c350` via `b7b5 / 2ca0f`. Retail stores both list links at +8/+4; local
  passes `this+4` to a call at `2c9fe`. Two byte stores `b7c4,b7c7` versus a word store
  `2ca21` initialize +1c/+1d to 1,1. The call alone does not verify link contents.
- `VertexProgramBasic` `4aa10 / 400d0`: `4aa47,4aa4e / 40108,4010f` install two vbtables.
  At +4, `72ce8 / 66388` contains `[−4,5c,68]`, reaching +60 and +6c. At +70,
  `72cf4 / 66394` contains `[−4,−10]`, reaching the **same** +60. Both set count 1 at
  +64, pass `this+6c` at `4aa72 / 40129`, and install secondary vfptrs at the two computed
  bases (`4aa9e,4aaac / 4015c,4016a`). `4aaba–4aabd / 40178–4017b` store the second
  displacement minus 68 at `this+displacement`, zero at +68 for the complete object.

No object execution, placement-canary, mixed-owner destruction, alignment fault or
virtual-call witness is claimed. In particular a highest accessed byte is a lower bound
on storage for that path, not an independent retail `sizeof` or `alignof` measurement.
