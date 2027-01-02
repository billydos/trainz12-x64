# Jet Functional Parity (JFP) — Win32 Release 61388

**Decision to make:** can the reconstructed Win32 Jet serve as the behavioral reference for the next steps in [PORT_PLAN](PORT_PLAN.md)? Replacing the exports is not sufficient. Do not start the TNI reconstruction or qualify an x64 port on this evidence before JFP6. The [runbook](notes/JFP.md) owns commands and measurements; [MODLOG](MODLOG.md) records changes.

**Position:** JFP0–3 and [JFP3 exit replay](notes/JFP.md#jfp3-fix) recorded. [JFP4.9](notes/JFP.md#jfp49) passed the scoped subsystem gate. [JFP5.15](notes/Render3DCore.md#jfp515-residual-cost) localized residual Core cost to plane tests and bounds arithmetic. D068 remains open; D063/66/67 unchanged. **Hold unrestricted sign-off.** JFP6 has not started. See the [register](tools/jfp/differences.tsv) and [observations](tools/jfp/observations.tsv).

## Scope and evidence

All names below denote `_7c.dll`. The denominator is 19, not all 22 archive plugins.

| Group | Modules |
| --- | --- |
| Core | KernelStandard, Kernel, KernelResource, KernelResources |
| Rendering | RenderSystem, Render2DCore, Render3DCore, Render3DFoundation, Render3DExtension, RenderDirectX9, RenderOpenGL, WaterSystem |
| Input | InputSystem, InputWin32, InputDirectX |
| Interface and diagnostics | InterfaceSystem, InterfaceResources, DebugInterface, DebugSupport |

Lexer, DSMoviePlayer and VFWMoviePlayer are external dependencies. Record consumers such as VFWMoviePlayer's Foundation imports without counting their code. Registration does not prove execution. The game, TNI, asset service and hardware are controls or clients, not implementations to change here.

1. Use the hash-matched retail instructions and observed execution for the exact build, caller and configuration. Resolve conflicts at the call site. Preserve Win32 conventions, layout, ownership, side effects, x87 intermediates and rounding, NaNs and branch outcomes.
2. Use maps, REA, the local Ghidra library, RTTI, names and importers to locate evidence. A guessed prototype or missing map entry is not a verdict. Close analysis targets after saving private evidence.
3. RC1, Beta2, Demo, JetAPI and the whitepapers explain intent only. Even apparently matching SDK overloads need 61388 verification. Never commit extracted SDKs, binaries, assets, disassembly, dumps, generated maps, captures or raw traces.
4. Label in-process differential, matched separate processes, ordinary-name standalone and game evidence separately. A paired test may share data, factories or CRT state. Require the standalone graph to run with renamed originals **unavailable**. No fallback to a retail implementation.

## Mandatory exit cycle — every stage and substage through JFP6

- Record the finding immediately, even when it does not block the current investigation. Fix blockers immediately. **Resolve confirmed reconstruction errors before leaving the stage that found them.** JFP4.9 and JFP5.9 are repeat audits, not queues for deferred repairs.
- Locate the retail instructions and actual caller, slot or lifecycle boundary. Establish a discriminating case and save the failing pre-fix observation, hashes and setup. Check the fixture itself; if necessary demonstrate sensitivity on a disposable copy. Do not mask output or change the acceptance criterion to obtain a pass.
- Fix the smallest shared implementation and affected callers. Build fresh Win32 Release binaries and matching link maps; repeat the same differential case, including failure paths. Exercise direct consumers and standalone lifetimes. Check exports/ordinals, forwarders, normal and delay imports, thunks, static and initialized dispatch, and any changed ABI boundary.
- Review the actual witness, not just process exit. On failure return to the instructions. On success make a selective verified commit, append the new observation and link the decision to the fix and regression case. Preserve every negative control. If evidence is insufficient, keep the question open and state what would decide it. Reopen on a changed dependency, caller, binary, settings, asset, hardware or witness affecting the result.
- Keep [correspondence](tools/jfp/correspondence.tsv) keyed by stable contract, module and original RVA; retain split, folded, inline and private relationships. [Observations](tools/jfp/observations.tsv) distinguish scenario × configuration × dimension × run. Maintain the [difference register](tools/jfp/differences.tsv) through the final review, including resolved entries, evidence and reopening conditions. Run `python -B tools/jfp_review.py` after updates.
- Separate reconstruction bugs, fixture bugs, suspected differences, intentional departures and retail quirks. Changes to original algorithms require a separate decision and regression baseline. Never turn a retail defect into a silent improvement or a matching deadlock into a safety claim.
- Count address classes, exports/data, static/live slots and observed contracts separately. Keep PASS, FAIL, PARTIAL, BLOCKED, UNTESTED and justified N/A distinct. A refusal does not cover success. Include blocked and untested applicable cells; never add overlapping counts or infer a completion percentage. Keep private run manifests with load order, hashes, tools, seed, inputs, settings, hardware, timing and logs.

## JFP0–3 — recorded surveys

| Gate | Work and exit evidence |
| --- | --- |
| JFP0 · freeze (`56ceb12d29`) | [Controls and process baseline](notes/JFP.md). Reconcile 46 inputs, 19 DLLs with same-link maps and all 168 programs from the build graph, not a staging directory. Record compiler, flags, generated inputs, dependencies, commands, optional branches, positive and negative witnesses, failures, exclusions and independent VC80 control. A prior lab or patched daemon is not stock. |
| JFP1 · correspondence (`1399f53058`) | [Address inventory](notes/jfp/Correspondence.md). Classify 20,219 map entries including 1,381 thunks; 12,057 export names are not distinct bodies. Join by module and RVA. Follow data, factories, callbacks, imports from Trainz and peers, calls, EH ownership, startup, detach, aliases, runtime and unmapped helpers such as KS `1e920`. Retain candidate-only and unlinked rows; bind high-risk behavior to source and observables or explicit gaps. |
| JFP2 · ABI (`793bb8d80c`) | [Dispatch](notes/jfp/ABI.md), [layouts](notes/jfp/Layouts.md), [ownership](notes/jfp/Ownership.md), [startup](notes/jfp/Startup.md). Check code/data, stack cleanup, FP and hidden results, sizes, alignment, offsets, bases, RTTI, adjusted receivers, constructor/destructor order and cross-DLL release. Exercise initialized primary, secondary and private slots via callers. Explain candidates by alias, owner, thunk or runtime evidence, or track them as issues. |
| JFP2.9 · retail library (`84b52ade76`) | [Rebuild and limits](notes/JFP.md#jfp29--local-ghidra-library). Keep the 21,225-key local index, including nested addresses, thunks and decompiler warnings. Reuse reviewed annotations. Recheck ambiguous and high-impact bodies against the instructions. |
| JFP3 · core (`2c321f0a92`) | [Storage and strings](notes/jfp/Memory.md), [tasks and plugins](notes/jfp/Scheduler.md), [loading](notes/jfp/Loading.md), [texture handoff](notes/jfp/Texture.md), [exceptions](notes/jfp/Errors.md). Compare allocation/free, files, config and archive errors, re-entry and shutdown, priorities, rounding, updates and callbacks, worker claim/cancel/complete/reload, cache and bitmap factories. Use barriers plus unscripted repeats; distinguish timeout, contention and stock failure. Record unsupported cases explicitly. |

JFP3 exit cases: D003 autonomous reports, D008 object description and the related D004 bounded walk; D009 same-resource reservation without changing D005; D006 draw arguments and D007 unmasked matrices; D010 effect predicates and D011 joystick dispatch; D012 hidden results; D013 detach references. The surveys above describe what was measured **before** correction, not universal qualification.

## JFP4 — subsystems

Use the existing probes first. At each row require a positive and a rejection witness where applicable, actual state, order, output and release under each supported configuration, and the mandatory exit cycle. Mark hardware or unloaded-plugin gaps explicitly.

| Order | Contracts and discriminating cases |
| --- | --- |
| 4.1 [RenderSystem](notes/jfp/RenderSystem.md) | `diff_rs_u6`, `u6d`, `u9`, `u11 . live`, `u13`. Separate mirrors and retail factory slots from standalone execution. Exercise material and shader state, compressed cube, streaming, cancellation, rebind, modifiers and teardown. Check null bitmap consumers. |
| 4.2 [Render2DCore](notes/JFP.md#jfp42--render2dcore) | `diff_r2d`: beyond rejection, load a valid `.sprite.txt` through file and texture factories. Check UVs, draw, Canvas selection, clipping and release. |
| 4.3 [Render3DCore](notes/Render3DCore.md#jfp43) | `diff_r3d_u5b_final`, `u7`, `u8`, `u10`, `primitiveabi`, standalone `u9b_rem`/`u11`. Require successful pick/intersection and misses, zero-near guard, volume writes, portals, LOD transitions, x87 branch and bone state. |
| 4.4 [Foundation and Extension](notes/jfp/Foundation.md) | `diff_r3df_bone`, `mesh`, `shadow`, `movie`, `diff_r3de_*`, `graphics_plugins`. Real skinned scenes, LOD, animation, frame-zero cache, copy lifetime, shadow targets, codec boundary, haze and decal lifecycle. Track FlyThrough and empty-track bounds. Extension not loaded on Elevated is not a pass. |
| 4.5 DirectX9 and OpenGL | `diff_rdx9_*`, `rdx9_texture_smoke`, `rogl_texture_smoke`, settings pairs, WGL and Driver. Compare reset/loss, modes, fullscreen, effective MSAA/stencil, shared contexts, PBuffer, offscreen restoration, distant lighting and image settings. Record capability skips. |
| 4.6 WaterSystem | `diff_ws_u7`, `u8a`, `u9`, [draw recorder](notes/jfp/WaterABI.md) and 40-frame flash case. Verify real Bump submission, lights, camera, unmasked Bump/Ocean constants and resulting frames. Keep indeterminate retail values distinct from zero. |
| 4.7 Input | `diff_is_*`, `diff_iw32`, live DirectInput. Parse real bindings through File and ConfigParser. Observe observer removal, repeat/update order, focus, capture, acquisition/loss, axes, POV and effect lifetime. Separate recording-device evidence from physical hardware. No input to unverified windows. |
| 4.8 Interface and debug | `diff_ui_desktop`, `scroll`, `region_*`, `resources`, `font`, `tags`, `diff_debug_*`. Check private owners, second context, HUD/OSD, update counts, locale, coloured glyphs, repeated fonts, clipping, observer mutation, reload and final release. Isolate known prefix timeout and failed mixed control. NullRender is not GPU output. |

### JFP4.9 — subsystem consolidation

Replay corrected cases with fresh dependencies. Reconcile D014 concrete stack cleanup, D015 intermediate InputDriver state and D016 concurrent string accounting. Review D004's residual bounds and classify D002 LZSS, D005 slot saturation and D017 empty bitmap separately from reconstruction. Keep a reason and a deciding test for remaining unknowns. Exit only after the correction cycle, with no outstanding confirmed reconstruction defect and a safe, explicit integration matrix.

## JFP5 — isolated game integration

Follow the [runbook](notes/agents/cutover.md#repeatable-game-checks). Launch only `.scratch/game61388/game`. Wait for Trainz and TADDaemon to exit before swaps; snapshot and restore by hash. Never touch the installation or real profiles. No route or session saves.

1. Pin TNI and daemon per pair; prefer the archived stock daemon. Label a common corrected TNI separately. Match offline profile snapshots, assets, backend, settings, camera, route and cache state. Record actual loaded paths and hashes in both processes and sampling gaps.
2. Establish retail/retail variability first, then retail/local on the same backend. Where safe, isolate a local boundary on retail dependencies and the inverse. Change coupled owners together; never mix incompatible heaps, registries or statics.
3. Compare menu, Quick Drive water, Elevated Railroad motion and braking, reload and no-save exit. Moscow is optional and stationary only. Check long-consist pop-in against stock. Do not seize focus, capture the desktop or send input to an unverified window.
4. Capture verified HWND regions after streaming settles; use sequences for motion. Record PresentMon FPS and frame p50/p95/p99/max, cold/warm loads, stalls, peak and post-unload private memory, logs and process exits. Separate regular daemon saves, repeats and cache effects. Long loads alone are not failure.

Exit: reproducible pairs, explained deltas and explicit unexercised cells. Correct confirmed defects at discovery or stage exit, not after qualification.

### JFP5.9 — integration consolidation

Reduce each integration failure to the narrowest boundary possible. Recheck repairs on that boundary, its consumers and the original paired game scenario from restored snapshots. Repeat affected backends and shutdown; reconcile variance and limitations. No unexplained regression or outstanding confirmed reconstruction defect passes to final review.

1. [D062](notes/jfp/Game.md#archive-ownership-d062): compare archive ownership and stock daemon heaps; fix and replay the mount contract.
2. [D063](notes/jfp/Game.md#wgl-profiling-d063): separate task, viewport and display timings from uninstrumented frame intervals.
3. [D059](notes/jfp/Game.md#historical-quick-drive-failure-d059): check historical dumps against the exact caller without running the unsafe mix.
4. [D060](notes/jfp/Game.md#briefing-dispatch-d060): measure actual held updates, step inputs and positions through release.
5. [Paired replay](notes/jfp/Game.md#final-paired-replay): repeat DX9 and WGL without hooks, verify shutdown and restore the incoming lab.

### JFP5.10 — viewport cost and correctness

1. [Split update time](notes/jfp/Game.md#viewport-cost) between clearing, viewpoint and traversal.
2. [Count work](notes/jfp/Game.md#traversal-counts) at matched scene ages, separately from timing.
3. [Check and correct](notes/Render3DCore.md#jfp510-culling) frustum decisions and model-view arithmetic against the original.
4. [Replay DX9 and WGL](notes/jfp/Game.md#jfp510-replay) without hooks, reversing the WGL order.
5. Keep the two [failed diagnostic runs](notes/jfp/Game.md#diagnostic-failures) distinct from scene acceptance. Unhooked stationary repeats passed; require external attribution before closing the remaining risks.

### JFP5.11 — external profiling

1. [Validate the observer](notes/jfp/Game.md#external-profiling) independently of the game.
2. [Repeat stationary WGL](notes/jfp/Game.md#stationary-external-controls) on both local Core versions and retail without attaching.
3. [Compare WGL in both orders](notes/jfp/Game.md#external-driver-runs) and align CPU samples with PresentMon.
4. [Cross-check DX9 and WGL](notes/jfp/Game.md#shared-trainz-stall) and separate the common braking event from longer frames.
5. [Restore and decide](notes/jfp/Game.md#external-replay-decision). Keep the unresolved tail and the two failed diagnostic runs visible.

### JFP5.12 — fixed-view performance

1. [Measure host conditions](notes/jfp/Game.md#fixed-view-controls) without changing clocks or scheduling.
2. [Validate engine counters](notes/jfp/Game.md#completed-frame-sampling) on the old Core without hooks.
3. [Run both WGL orders](notes/jfp/Game.md#fixed-view-series) with the stock daemon and the corrected local graph.
4. [Match by work and load](notes/jfp/Game.md#matched-frame-cost) and check sensitivity to sampling rate.
5. [Restore and decide](notes/jfp/Game.md#fixed-view-decision). Keep frame cost separate from presentation gaps.

### JFP5.13 — localize frame cost and presentation gaps

1. [Validate the observer](notes/jfp/Game.md#subsecond-controls) against archived and live frame counters.
2. [Separate progress from waits](notes/jfp/Game.md#progress-inside-presentation-gaps) inside long WGL intervals.
3. [Attribute CPU samples](notes/jfp/Game.md#sampled-frame-cost) in both orders and [isolate bounds work](notes/Render3DCore.md#jfp513-bounds-cost).
4. [Cross-check without extra ETW](notes/jfp/Game.md#subsecond-decision) and restore the incoming lab.
5. Preserve D063/66/67/68 and the limits of the attribution. No engine change or JFP6 approval.

### JFP5.14 — bounds rotation

1. Retain the [same-input baseline](notes/Render3DCore.md#jfp513-bounds-cost) and check the retail instructions.
2. [Share the packed rotation](notes/Render3DCore.md#jfp514-bounds-rotation) without changing the order of the scalar results.
3. Check raw floating-point results, callers, ABI, standalone fixtures and timing in a separate Win32 cohort.
4. [Replace only Core](notes/jfp/Game.md#bounds-replay) in both orders and compare separately with retail.
5. [Restore and decide](notes/jfp/Game.md#bounds-replay-decision). Record the improvement without closing D068.

### JFP5.15 — residual Core cost

1. [Reconcile sampled addresses](notes/jfp/Game.md#residual-core-samples) with the post-JFP5.14 map.
2. [Vary tree shape and propagation direction](notes/Render3DCore.md#dirty-propagation).
3. [Separate child merging, local shapes and invalidated transforms](notes/Render3DCore.md#bounds-updates).
4. [Compare arithmetic and plane tests](notes/Render3DCore.md#arithmetic-and-planes) with the retail instructions.
5. [Record priorities and limits](notes/Render3DCore.md#residual-cost-decision). No production change or new game series.

## JFP6 — independent decision

Reconcile addresses, contracts, probes, differences and unresolved coverage. Independently resample positive matches, review every critical finding and skipped branch, and replay sensitive cases from clean fixtures including an alternate dependency set. Apply the same correction cycle and independently recheck any new repair. Publish a scope-qualified Win32 decision, with explicit exceptions and reopening conditions. No unaccepted high-impact unknown or regression; otherwise hold the gate. Only then resume [TNI](PORT_PLAN.md#11-rebuild-trainznativeinterface); x64 remains a separate qualification.
