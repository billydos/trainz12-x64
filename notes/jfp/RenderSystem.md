# JFP4.1 — RenderSystem, Win32 61388

[Stage gate](../../JFP_PLAN.md#jfp4--subsystems) · [Register](../../tools/jfp/differences.tsv) · [Original module notes](../RenderSystem.md)

## Controls

Use the [cohort workflow](../JFP.md) with `JFP_COHORT=jfp41`. This run reuses all
19 verified JFP3-FIX DLL/MAP pairs unchanged (RenderSystem SHA-256 prefix
`d354f431d80f`, MAP `81216222`). New tests link the early VC80 control. Match
`jfp0/scans/abi.tsv` before using private addresses; do not copy maps from JFP0.
RVA values below are hexadecimal, relative to the named **retail** image.

- `python -B tools/jfp_run.py diff_rs_u3 diff_rs_u4 diff_rs_u6 diff_rs_u6c diff_rs_u6c2 diff_rs_u9 diff_rs_u11 diff_rs_u13`
  produced `jfp0/runs/20270101T192044336414Z`. Check the text, not just status.
  The runner pairs two RenderSystem images in one process, usually with retail
  dependencies and shared state. That is not standalone execution.
- `jfp4/focused`: use `jfp_run.run(logs, catalog()[name], mode, args)` from the same
  environment. U2b `. 5`, U6b `. 60 {textures}`, U6d `. 18`, U7 `. 60` in `base`,
  plus U7 `. 60` in `noreg`. These are short focused checks; they do not replace
  the archived larger runs. For U6's extra `. 50 {textures}/local` pair stage the
  normal `base` bin then replace **only** `Kernel_7c.dll` there with the verified
  local Kernel. Do not mix the ordinary-name graphs below.
- `python -B tools/jfp_core.py material stream tex_bitmap shader` produced
  `jfp4/run-n74sutip`. Four separate ordinary-name pairs, no renamed originals.
  All 42 witness lines matched (4, 11, 13, 14), followed by completion and zero
  exit on each side. The two JFP3 controls `texture bitmap` also matched in
  `jfp3/run-2qiz39tr`. The DLLs are unchanged; these are new observations.

## Material and DisplayNull

[Material probe](../../tools/jfp_material.cpp), `python -B tools/jfp_core.py material`.
Fresh retail and local processes, real `plugins.ini`, no `_orig`, hooks, fake
manager, registered test material, display window or GPU. Both produced the same
four observations and completion. RS `39af0` selects NullRender, constructs the
texture manager at `39b71`, then MaterialManager at `39bbd`. The manager retained
the correct kernel and texture manager. Slot 3 (`35670`) refused an untyped name
with code 6 and an unregistered type with 2; no new entry or manager reference.

`RoOFm.notex` resolved the registered Render3DCore material, plain `roof`, requested
and decorated names intact. A cache hit returned the same object with references
1 → 2 → 1. Both property lookup overloads were exercised: the missing value aliased
the exported sentinel; adding `red` then `blue` on the same key left one entry.
Rename `328f0` refused a collision, then changed the table key to `sidem.notex`
without changing the original request. Last release removed the **new** key,
restored both counts and allowed kernel teardown.

`SetBlendMode` (`c760`) clears standard blending for factors 4/5. Render3DCore
`c030/c050` skip pass 1 and call `c070/c130` on pass 0. With two-sided state set,
pass 0 enabled blending with 4/5 and disabled culling. Pass 1 unbind left it active;
pass 0 unbind returned to cull 1 and disabled blending. The second bind followed a
change in the previous destination factor: the two restores read 1/0 then 1/1 from
Display, not a stale first snapshot. U9 separately matched 209,804 entries across
64 scripted rounds. U7 with and without registration matched 1,852 checks each;
its imported plugin calls are controlled, unlike the real factory above.

## Shader input and state

**D023 (fixture).** `diff_rs_u3` enumerates six DLLs and `trainz.exe` as data.
JFP0 staged the executable for U2b only. U3 silently continued and reported 13
vertex lists and 49 texture programs. The archived executable contributes 4 and 9;
no executable code is invoked. U3 now requires all inputs. Removing only the staged
executable returned 2 naming that input. Empty data files returned 2 before random
indexing. Both U2b and U3 now report **17 and 58**; counts are texts, not techniques.

U3's 1,000 paired scenarios compared program, combiner, manager, basic-generation
and shader traces plus heap validation. The combined two-side counters report
1,896 successes in 4,212 program attempts, 2,464/2,464 combiners and 302/2,744
basic attempts; zero trapped load faults. These include rejection as well as
success. U2b's short control matched 35 scripted cases. No extraction output
belongs in Git. These tests substitute display and allocation paths.

## Textures and ownership

- **D024 (fixture).** U6b used `decltype(setDefaultCompression[0])`, a reference,
  to return the address of the temporary parameter in `As` (MSVC C4172). Use the
  value as in U6. Comparing the generated key index also avoids array comparison
  C5056 without changing the random calls. Both warnings disappeared; 60 scenarios
  matched with 360 real and 240 generated descriptions available. These counts
  are not successful parses. U6c and U6c2 matched 500 scenarios each; U6c2 hooks
  the update request, so this is not evidence that a worker completed.
- **D025 (intentional).** Retail `484a0`, especially `48699..486a6`, sizes scratch
  from one face. Do not reproduce an overwrite. U6 replaces retail scratch and
  compression capacity only on the comparison side. Its additional local check
  independently decoded the 384-byte six-face 2×8 mip and checked every face. It
  rejected block table and length overflows, a short header, inflated decoded length,
  truncation and overflowing depth. Both registry modes found 400 texture files and
  matched 300 scripts each. Without the registry the save was refused; the extra
  local-Kernel pair exercised the codec and matched 50 scripts. Not a general
  LZSS verdict: D002 remains separate.
- **D026 (intentional).** Retail `1440` calls slots 42/43/44. It ignores the lock
  result and calls KS `4a30` on the mip unconditionally at `146e`; `4a35` reads
  `[esi+1c]`. Retail `48a20` also indexes an unchecked block. Keep local bounds
  and null checks; see the [earlier evidence](Texture.md). Do not invoke this
  wrapper on a refused mip. This is distinct from D017, which concerns a bitmap
  resource that reports success without a bitmap.
- U6d matched 18 rounds including 31-item queued removal and a controlled thread
  that publishes completion. It replaces resource and display boundaries. U4
  matched 2,000 modifier scripts, not a live Task scheduler. The [D012 base
  returns and D013 cache counts](../JFP.md#jfp3-fix) apply to the same DLL hashes.
- U11 original-first: 31 data checks, including independent writers. Rebuilt-first
  `live`: 24 tables and 298 entries. U13 used the same-link MAP and rebuilt-first
  tables: 71 construction/destruction, 71 closure and 30 dump-request checks,
  250 FIFO entries. Its screenshot writer and synchronization are controlled;
  this did not capture a screen or start the game.

## Loader dispatch and cache

[Shader probe](../../tools/jfp_shader.cpp). RS `9760/9850` lookup misses at
`97c5..97d0/98b5..98c0` put the receiver in ECX, push one name and dispatch
through slots 4/5. The shared retail base `1dec0` returns with plain RET. Do not
force this receiver: the failure path removes only the three formatting arguments
before restoring saved registers. The local base removes four bytes.

**D014 narrowed, not closed.** The concrete DX9 display slot 85 factory `b8e0`
installs table `14564` with `1750/17e0`; GL `b680` installs `2d338` with
`1850/1900`. Those exits use `ret 4`. The probe calls the factories, not a live
display. It verifies the returned slots belong to each loaded driver. For local,
the runner checks both MAP hashes; the probe checks PE timestamps and resolves
the functions rather than reusing retail RVAs. A disposable mismatched DX9 map
was rejected before build. Both drivers refused both direct requests with zero
ESP change. DX9 says *technique* even for the constant. GL distinguishes the
two. Both higher-level lookups returned the expected separate error messages.

Typed recording factories behind the actual RS cache then accepted the same
names. A mutable key, case change and intervening unbind gave four cache hits,
not new factory calls. `Release` (`9590`) deleted techniques then constants in
name order (`3241`); repeating it did not delete twice or clear the last error.
After rebinding, destruction finished `324156`. No effect compilation, graphics
context, hardware, direct base invocation or game dispatch claim.

## Streaming and cancellation

[Stream probe](../../tools/jfp_stream.cpp). Real NullRender, KR database and
nine-level 256-square ARGB file. The 128 floor bound eight levels. Duplicate
requests were suppressed; disabling streaming retained one request. Cancellation
was checked while queued, while running and after the thread finished. For the
running case a database override gated **one** `GetFileName` call (`4741c`)
until the worker's request byte changed, then delegated to the real database.
`42950 → 423e0 → 40070` waited for publication. The test required the request,
thread, block array, queues and texture's back pointer to clear.

Removing the file yielded state 3, no blocks and no loss of the old binding.
After replacement the worker published state 2 and a 262,144-byte level.
Cancelling that result preserved marker `17` hex. Retry and append (`425f0`)
changed the first and last byte from `27` at 128 to `28` at 256, unbound units
3 and 5, and allowed rebinding only 5. Releasing during pending downsize emptied
the queue, name cache and bound array and restored the manager's reference count.

**D027, suspected shared hazard.** Stock Null `GetJetFormat` (`1dec0`) reported
0. `CheckFormat` (`20030`) classified it as 20 and refused a non-null pixel on
both builds. `ChangeMipCount` (`46cb0`) obtains this format at `46cf4`. Retail
`Create` follows the unsupported entry's conversion link at `1f9e8` and reads
its flags at `1f9eb`; row 20 has no link in the recorded Null table. This is
static risk, not an observed crash. Do not force that path. Only the source
texture for resize overrides the reported format to the actual ARGB layout;
the replacement is stock Null. Stock-to-stock resize remains unqualified.

## Empty bitmap consumers

[Bitmap probe](../../tools/jfp_tex_bitmap.cpp). **D017**, streaming maximum 2.
Warm the `-tex` observer with a valid grid. Rebinding via `Load` (`8360`) and
`Lock` (`84b0`) to a missing file failed 1/1; status stayed 6 but availability
was false. Both 3×4 and 4×4 inputs returned 0/0 and availability true, even
though only 4×4 yielded pixels. Restoring the grid returned 2×2 in every case.

| Last input | Six-primary cube | Grid with separate alpha, hint 1 |
| --- | --- | --- |
| Missing | Lock 1, retry 7, status 8 | Same |
| 3×4, empty | Available and all-loaded; save refused after 12-byte JIRF header | 140 bytes, last pixel `ff102030` (primary only) |
| 4×4, valid | 220 bytes, last pixel `80405060` | 140 bytes, last pixel `80102030` |

`Save` checks the mip lock (`4820f..48214`); ASCII `6d90 → 6ab0` refuses a null
primary (`6adf`) but falls back to primary for a null alpha (`6afb`). Child
locks cleared; dropping the ASCII resource restored grid/tail counts 2/1,
then wrapper removal left one grid reference. A cold `-tex` observer, empty
first face, automatic alpha scan and unchecked `GetBitmap` were excluded:
static reads at `899e/8ada`, `7935`, `75eb` and `146e` need separate evidence.
No change to the original scaling algorithm or production DLLs.
