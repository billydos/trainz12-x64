# JFP3 — KernelStandard error paths

Win32 Release 61388, [Core D003/D004/D008](Core.md). RVAs below are hex in
`KernelStandard_7c.dll`; source lines refer to `src/jet/core/KernelStandard_7c/ExceptionHandler.cpp`.
[Probe](../../tools/jfp_errors.cpp): same x86 EXE, ordinary-name import library, VC80
control, fresh bin per side with the matching KS, archived CRT assembly and `ijl10.dll`.
No arguments. Both focused runs exited 0 with `complete`; traces differ at lines 1, 2 and 4.
These are observations, not an allowance for comparison differences.

## Constructor and filter

Both inputs use real `EXCEPTION_POINTERS` backed by zero-initialized records with
separate in-image addresses for ExceptionAddress and EIP, EAX `1234abcd`, EBP and
ESP zero. No fault is raised. The probe checks the borrowed pointer at `+1110`,
Class, Reason, `Description()` at `+4`, the exported scratch string separately and
`IsHardwareException()` (false on **both** sides despite Class `Hardware`).

| Input | Retail | Local |
| --- | --- | --- |
| Noncontinuable stack overflow, direct constructor | Object header and registers, recovery `No`, no frames, scratch empty | Object empty, scratch header and registers, recovery `Stack Overflow`, no frames |
| Continuable integer divide by zero, `FilterException` under `Main`, prompting off | Object header and registers, recovery `Yes`, exactly one EIP frame, scratch equals just that line | Object empty, scratch header and registers, recovery `Integer Divide By Zero`, no frames |

**D008 witnessed** on both inputs. **D004 witnessed** even without a frame chain.
Retail uses ExceptionAddress and the executable path in the header; local uses EIP
and `Hardware`. Retail `1ccc0` calls `1cd60`; x86 `1ce7b` formats into the object,
`1ce83–1ce89` skips frames for overflow. `1ce8f–1cecd` resolves EIP before checking
EBP. For the probe's code section, `3fb3d–3fb4e` supplies a one-based index and
section offset. The probe checks the complete frame against section 1 and its
actual PE-relative offset, not just a nonempty string. `1cef7` selects scratch
`75128`; after append, `1cf97–1cf9b` stops at null EBP. Local `33010` and `33720`
use scratch `cdec8` only (lines 410–461); the loop requires a frame before writing
any frame line. No claim about deeper walks, truncation or symbol resolution.

## Shutdown and report rejection

`Main` (`1cff0`, lines 213–225) owns the lock lifetime. Inside its callback,
`FilterException` (`1d330`, call at `1d350`) enters `DoFilterException` (`1d290`,
lines 266–289). With prompting disabled it returns 1, leaves the constructed object
in `75528`, and runs shutdown callbacks B then A, not startup. After removing B,
`AssertInit`/`Assert` (`1d380`, lines 293–313) takes the managed C++ assertion path:
`Main` returns 0, A runs again (`1d115`, lines 227–239). Explicit startup adds S,
so the checked order is `BAAS` (lines 147–203, 319–333). Direct `ProcessException`
under `Main` returns 1 with prompting off and no failure diagnostic on either side.

**D003 witnessed for the prompted report's open failure only.** The private process
sets TMP and TEMP to its own running EXE, an existing non-directory, and requires
`GetTempPathA` to return exactly that path plus a backslash with room for the name.
No usable report destination is supplied. A passive vectored observer checks a
separate `OutputDebugStringA` control before the calls; it always continues search.
An attached debugger or missing control invalidates setup. The diagnostic count
is for the exact ANSI `Error creating exception report` plus CRLF, not generic debug traffic.

- Retail `ProcessException` (`1d140`, `1d1fd` → `1ee20`) returned 0, prompt restored,
  ignore false, **one diagnostic**. Retail x86 `1ee52` obtains the temp path,
  `1ee9c` calls `CreateFileA`, and `1eea4–1eeb4` emits the diagnostic on invalid
  handle and clears EAX. This precedes report contents or any child launch.
- Local returned 0 with the same flags but **no diagnostic**. Lines 85–112, 243–264
  and local `33ed9` → `34020` return zero without a writer when the renamed peer is
  absent. Equal return values and an empty output directory do not establish parity.

The diagnostic is evidence for the specific failure branch, not a system-call trace.
No report or dump created, no GUI or child, no real SEH fault, no attempt at the
private `Main` fault writer `1e920`, successful writing, ignore/re-entry, debugger
behavior or termination. Those outcomes remain outside this comparison.

## JFP3-FIX

The historical observations above remain negative controls. The current `jfp_errors`
requires the object header, recovery flag, separate scratch, PE section and offset,
`BAAS` order and one creation failure diagnostic. Both traces now match. The synthetic
chain also verifies 50 saved returns after EIP, the `Unknown` fallback, overflow
preserving an earlier scratch frame and termination at a self-link. D004 retains
checks on the initial frame and PE headers; unreadable memory is not a parity target.

[jfp_report.cpp](../../tools/jfp_report.cpp) checks successful writing without raising
an exception. Build `/O2 /MD /EHsc /std:c++17` with the Jet includes and link the
ordinary KS import library, `@crt.rsp`, `/manifest:embed /subsystem:windows
/entry:mainCRTStartup` as `jfp_report.exe`. For each side use a fresh, private,
space-free directory as both the executable directory and working directory.
Stage only the matching KS, `ijl10.dll` and the VC80 assembly, with a System32-only
PATH. Verify the input hashes and matching MAP **before** calling the private filter:
the sole argument is its hex RVA (`1e920` on this retail build; subtract image base
from `?Filter@CrashReport@Jet@@YAHPAX@Z` in the same-link MAP on local). Do not use
an installed reporter or an arbitrary address. Dispose of the directory on exit.

The probe refuses to overwrite a sibling. It copies itself as a windowless child,
uses process-specific events to check the basename and `-assert` distinction, and
blocks dump creation with a directory. It checks ordered report fields, not private
machine data, timestamps or a byte-identical module inventory. ESP is StackBase.
Both returned `assert=0 fault=1 repeat=0 complete`; the second filter call created
no log. No real fault, external reporter, interactive failure, nonzero child exit,
debugger, real dump or corrupt-stack recovery was tested.

D022: the replacement passes the exact sibling path to `CreateProcessW`, quotes the
command, closes returned handles, uses a one-shot atomic guard and separate bounded
buffers. It does not reproduce ambiguous path lookup, handle leaks or unsafe writes.
Real reports and dumps may contain private data. Do not retain them as test artifacts.
