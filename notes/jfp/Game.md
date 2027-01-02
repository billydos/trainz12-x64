# JFP5 — isolated game integration

Build 61388, Win32 Release. Follow the [lab runbook](../agents/cutover.md#repeatable-game-checks).
Private evidence: `.scratch/jfp5-jgi46oqw/<tag>` and
`.scratch/game61388/run-jfp5-jgi46oqw-<tag>`. The former holds stage hashes,
process and action timestamps and calculated summaries; the latter holds
launcher records, original logs, PresentMon CSV and HWND images. No installed
files, personal profiles or saved routes/sessions are inputs to this matrix.

## Controls

- Client `4dfaaca5bd60`, archived, unmodified daemon `7b066f745b65` (periodic
  writes enabled), **common corrected TNI** `60143d7e4866`, verified against
  `patched()` applied to stock `4fb237298d2e`. Not a pristine TNI result.
  The initial lab daemon skipped worker writes; never use that as stock.
- `before/` holds the incoming lab files, including its non-reference mix,
  profile snapshot (40,691 files, manifest `4fd9aca7d698`), hashes of the eight
  Builtin archives and settings. Compare names, sizes, timestamps and SHA-256;
  park changed files outside the game, restore originals and verify changed
  hashes before another launch. No junctions, hard links or `_orig` fallback.
  Hash all 19 Jet files against JFP0 retail or `jfp47/jfp0/scans/abi.tsv`.
  Leave external plugins, Trainz.cfg `d609be2a71b4` and bindings fixed. Empty
  online profile and Offline menu; this does not assert network isolation.
- Use `trainz_lab.ps1 -Run <id> -Backend <backend> -PresentMon <exe>` with
  private TEMP/TMP, no Manager, daemon override or portable mode. Rebuild
  `trainz_frame.cpp` x64. Bind every capture and posted message to the recorded
  executable, PID, creation time and one visible non-minimized 1280×800 client.
  No desktop capture, cursor movement, focus change or global key injection.
  When backgrounded, notify the game via WM_ACTIVATEAPP only; do not activate
  the OS window. Input history is not physical keyboard qualification.
- Host: Ryzen 7 7700X, Radeon RX 7800 XT, driver 32.0.32031.5009. Use
  `-Render=DirectX9` for DX9 only (launcher default); WGL uses the profile.
  Identify the backend by the loaded plugin, not PresentMon's runtime label.
  `GetPixelFormat` on an external DC returned zero. Do not infer the game's
  sample or stencil count from settings, the image, or the successful
  [separate WGL context checks](../JFP.md#jfp45).
- Wait for actual menu, route, selected session and Driver panels. Compare
  reference crops before advancing; stop on unexpected dialogs. Select Municipal
  Transit Railroad → Quick Drive, dismiss the panel, keep the initial camera
  still, sample 40 frames, Exit Driver. Then select **Elevated Railroad**,
  Easy Mode. Capture the briefing and one 90 ms scroll-track press. Measure
  the vertical shift matching the top 100 rows of the scrolled text/image area
  against the earlier image (client x=55..543, y=90..680). Equal durations
  do not imply equal numbers of callbacks.
- Check camera 2, Page Up, delayed view and cab. Send W and S only to this
  session; measure traction separately using two Easy speed-control presses.
  Capture cab → external → cab → free, a 24-frame moving burst and braking
  through zero. Choose Exit Driver → Don't Save when prompted, reload the
  same session without restarting, leave it unchanged, return to the menu
  and visually verify before `-CloseMenu`. Wait for both processes to exit.

## Measurement rules

- Use `TimeInDateTime`, `MsBetweenPresents` and the recorded PID, not compositor
  FPS. Align the CSV clock to process creation by the nearest whole hour;
  check both endpoints and successive intervals against the CSV. Include only
  complete presentation intervals within each window. FPS = 1000 / mean ms;
  p50/p95/p99 use linear interpolation. Drive spans first Easy traction click
  through the first post-brake capture, including switches and WGC work.
  Count gaps over 250 ms. Mark those ending from 2 s before through 4 s after
  a logged `AssetIndex::WriteDatabase` relative to daemon creation. Proximity
  is not proof of cause. Keep loading and mixed idle time out of drive FPS.
- Load seconds: action marker just before Drive Session through first matching
  control panel, including input and capture latency. First Elevated load is
  **process-first after Quick Drive**, repeat is in-process; no OS disk cache
  flush. Do not equate launcher duration with load time. Capture private bytes
  about twice per second; post-unload is the last sample before final menu
  capture, not a leak test. Enumerate module paths about every two seconds,
  hash observed lab images on set changes. Neither peak memory nor short-lived
  modules are exhaustively sampled.
- Water: [same 66-point green metric](../WaterSystem.md#jfp46) on the original
  WGC frame including border, not the scaled preview. Inspect adjacent frames
  and timestamp gaps. For the other comparisons remove the 1 px left and 26 px
  top frame, resize to 800×500 and compare within backend. Keep HUD and moving
  content separate. No per-side exposure adjustment or cross-API pixel verdict.

### Reproduction details

Coordinates here are on the 800×500 preview; multiply by 1.6 for client
messages. Click the Quick Drive check mark (346,357) and **verify removal**.
The first `dxl` capture was obscured: keep `frames-obscured` as a rejected
sample and use only the last `capture qbare` → `end water`. Later runs
allow 1.5 s after detecting the panel and check the cleared view before
sampling. Check Exit Driver (33,93) actually leaves the menu. It remained
open in `glb`; this allowed the long stationary measurement, followed by
a verified repeat. If prompted, verify the dialog before (305,265).
No inference about dropped device events from these two UI observations.

Elevated: click the briefing track (354,232); press W for the initial
control, switch 2 → 1 → 4, S, then 2. Use (734,446) twice for traction.
Brake with S, (713,427) and Stop (756,435). Confirm zero speed twice,
two seconds apart. Do not attribute acceleration or braking to keys alone.
`actions.jsonl` records intent **before** moving to a target; later `down`
and `up` entries bracket actual posting, not delivery. Count PresentMon
events separately. They do not measure held callbacks.

For water run `python -B tools/jfp_water_frames.py <frames-water> ...`
and `python -B -m doctest tools/jfp_water_frames.py`. Step is the largest
absolute adjacent change. Return is the smaller excursion from each endpoint
to an intervening peak/trough, maximized over spans of two or three intervals.
Units are mean green on 0–255. A lasting shift can have a large step and
small return. The [slow modulation](#slow-water-modulation-d061) needs a
different window; neither measurement imposes a pixel threshold.

## Historical Quick Drive failure (D059)

The archived `ui-reference01` is not a valid control. The original process
exited zero **with** a recorded exception. Its DX9 `c732c79680e0` matches the
archive but RenderSystem `00946c3add00`, Core `7a569ecb7d79`, Water `4fab16707618`
and daemon `238557d709ab` are not the current pair. The saved x86 chain stops
at `msvcr80+1500a` ← `RenderDirectX9+111a1`. Retail `11090` multiplies stride
by count, checks capacity and calls Lock at `1117f`. `1119c → 13606` jumps
through the CRT memcpy import at `14164`. The saved arguments and exception
are consistent with a read at the first byte of a non-null 64-byte source,
not a failed lock or a proven UI writer. Compare [UploadDynamic](../../src/jet/graphics/RenderDirectX9_7c/DisplayBuffers.cpp).

**JFP5.9.3 — resolved retrospectively.** The same failure is in
`tad-fp6-05ow3wm-stock` and `tad-u789-elevated01`. In all three dumps,
`memcpy(dst, 5, 64)` has a non-null destination and the exception is a
read at **5**. The saved stack words include DX9 `+113e1` and `+5e79`
immediately after calls, then Water `+11c72` at ESP+132. This is a stack
scan checked against instructions and arguments, not an EBP unwind.

The exact old Water image `4fab16707618` loads display `+10c`, pushes
format 35 and display on top of the four pending draw arguments, calls
at `11c64` and **does not pop those two words**. After pushing type and
display it calls `+e4` at `11c70`. Relative to the resulting `11c72`
return address the vertex slot (+20) is **5**, count (+24) is 2,
and the real quad (`.data` at image RVA `33128`) and 4 are still at
+28/+32. The same four words follow that return at ESP+300 in both
`gl-omp-control01` and `tad-u789-elevatedgl01` (`atioglxx+c55a4`).
Both used retail GL, not retail Water. This does not diagnose the
separate Moscow `atioglxx+a7a8fa` incident.

Retail Water `1128a → 11292 → 11297` removes eight bytes between
lookup and draw. [The earlier correction](../WaterSystem.md#2026-12-30-water-draw-abi)
`ccffec5ef7` restores that boundary. No unsafe replay. Current Water
`b2669b091b2e` passed Quick Drive and Elevated on DX9 `m59p` and WGL
`p59l`/`p59l2`, with matching retail controls `m59b` and `p59a`/`p59b`.
Run `20270101T230023445548Z`: U8a 3,246 checks, U7 111 scenarios,
U5 26 scenarios and 13 standalone checks, zero mismatches. These
supplement the actual scene, not a byte comparison of every GPU pass.
`ui-reference02` changed three DLLs and is not the isolating evidence.

## Slow water modulation (D061)

The reported slow change is visible on the **retail** WGL graph (`glb`).
Do not dismiss it as pixel noise or classify it as the old single-frame
flash. With the Quick Drive menu open at left, leave the stock camera
and train still. Capture only the verified client at about 4 Hz for one
minute. Take the midpoint of each WGC invocation as a sample time estimate,
not the presentation time. Preserve per-frame means in `slow/levels.csv`
with start and end times. Use unscaled client green, half-open rectangles:

| Patch | x | y | glb min–max | gll min–max |
|---|---|---|---|---|
| Water left | 203:363 | 173:220 | 93.34–112.00 | 93.38–111.95 |
| Water middle | 420:580 | 167:222 | 93.30–111.48 | 93.33–111.56 |
| Water right | 603:731 | 171:222 | 95.23–113.86 | 95.30–113.91 |
| Sky | 275:620 | 65:113 | 212.40–212.76 | 212.40–212.74 |
| Roof | 210:610 | 266:294 | 224.71–225.06 | 224.71–225.06 |
| Wall | 600:800 | 415:550 | 80.05–80.08 | 80.05–80.08 |

`glb`: 239 samples in 59.75 s, maximum gap 258 ms. Water areas move
together (pairwise Pearson r = 0.92–0.97). The equal-weight mean of the
three series repeats at lag 20 (median 5.021 s, r = 0.949; adjacent lags
19/21 give −0.315/−0.442). Frames 182 and 168 show darker and lighter
water with the roof and skyline in place. This is a recurring pattern,
not a claim of one flash every five seconds, a particular shader fault
or an alias-free estimate of every frequency. Keep the retail effect.

`gll`: start at the same offset, 92.4 s after detecting Quick Drive.
The first menu press left the scene unchanged; verify the open menu after
the second press before recording. Again 239 samples in 59.75 s, maximum
gap 264 ms. Lag 20 spans 5.020 s with r = 0.955. The composite mean,
standard deviation and range are 105.67, 4.14, 18.20 vs retail 105.68,
4.16, 18.05. Linear interpolation at exactly +5 s gives r = 0.957 vs
0.951. The modulation is shared; no phase alignment or shader change.

## Full runs

`dx` = DirectX 9, `gl` = OpenGL. `a`, `b` are independent retail
controls, `l` the rebuilt graph. `dxa` and `dxl` include operator pauses;
`glb` includes the user-requested water inspection. Compare bounded scene
windows, not whole-run FPS or startup-to-shutdown durations.

### Water sequences

Each row uses 40 unobscured frames. Distinct counts refer to the 66 green
samples, **not** to different presentations. For calibration the archived
`debug-jet01/off` gives 46.4848 for both step and return, while
`debug-water01/settled` gives 0.2273 for both. In `dxb` frames 4→5 a
distant edge fills in without the old reversal. Nearby frames in GL show
changing surface shading. The intervals below are shorter than the slow
cycle and cannot qualify it.

| Run | Step | Return | Span ms | Max gap ms | Distinct |
|---|---:|---:|---:|---:|---:|
| dxa | 0.2576 | 0.1970 | 800 | 54.55 | 40 |
| dxb | 3.6061 | 0.2424 | 709 | 18.18 | 40 |
| dxl | 0.2727 | 0.2424 | 1073 | 36.37 | 39 |
| gla | 1.7727 | 1.7727 | 867 | 163.65 | 40 |
| glb | 2.7424 | 0.3939 | 715 | 24.24 | 39 |
| gll | 2.2727 | 0.2576 | 861 | 54.55 | 40 |

### Frame times

Drive only. `Near` counts the subset of >250 ms intervals ending close
to a database write; `Away` is the maximum outside all such windows.
Counts are strictly greater than 100/250/500 ms, not disjoint bins.

| Run | N | FPS | p50 ms | p95 | p99 | Max | >100/250/500 | Near | Away ms |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| dxa | 905 | 43.02 | 18.507 | 54.530 | 149.772 | 410.220 | 16/4/0 | 0 | 410.2 |
| dxb | 1101 | 52.48 | 14.558 | 39.849 | 105.021 | 1130.471 | 12/2/1 | 1 | 256.2 |
| dxl | 1184 | 56.34 | 15.354 | 38.982 | 75.879 | 400.834 | 8/1/0 | 0 | 400.8 |
| gla | 1300 | 61.33 | 13.690 | 40.162 | 69.182 | 565.721 | 6/1/1 | 1 | 147.2 |
| glb | 1022 | 48.43 | 16.399 | 49.108 | 127.604 | 368.008 | 17/2/0 | 0 | 368.0 |
| gll | 922 | 45.15 | 18.554 | 51.865 | 97.412 | 238.774 | 9/0/0 | 0 | 238.8 |
| dxc | 688 | 33.04 | 18.211 | 74.120 | 181.597 | 357.267 | 23/3/0 | 0 | 357.3 |
| dxl2 | 1089 | 51.94 | 16.867 | 47.428 | 84.734 | 236.187 | 10/0/0 | 0 | 236.2 |
| gll2 | 1035 | 49.44 | 17.750 | 47.455 | 104.649 | 263.469 | 12/2/0 | 0 | 263.5 |
| glc | 1170 | 55.99 | 15.144 | 41.197 | 94.775 | 343.371 | 11/1/0 | 1 | 224.4 |
| glx | 757 | 36.43 | 18.978 | 62.161 | 126.756 | 193.061 | 11/0/0 | 0 | 193.1 |
| gly | 1103 | 52.51 | 17.780 | 42.540 | 59.641 | 365.985 | 1/1/0 | 0 | 366.0 |

### Loads and memory

Load times in seconds. Private MiB: Trainz peak, first unload before
reloading, final menu; TADDaemon peak and final menu. Gaps in seconds
are the larger of the two processes' measured sampling intervals, for
private bytes and module enumeration respectively. The final column
counts client enumeration failures after the close request.

| Run | Quick | First | Repeat | Trainz MiB | Daemon MiB | Gaps | Late |
|---|---:|---:|---:|---|---|---|---:|
| dxa | 33.70 | 28.87 | 19.32 | 985.0/607.1/482.5 | 295.2/295.1 | 0.53/2.06 | 6 |
| dxb | 32.69 | 19.67 | 18.67 | 914.7/605.6/526.9 | 293.9/293.9 | 0.53/2.06 | 5 |
| dxl | 33.84 | 20.48 | 18.59 | 966.1/665.6/592.5 | 321.2/321.1 | 0.53/2.06 | 4 |
| gla | 32.38 | 20.38 | 21.49 | 1022.4/732.7/668.8 | 294.4/294.3 | 2.01/3.54 | 5 |
| glb | 32.94 | 20.61 | 20.18 | 1039.3/757.7/645.4 | 294.7/294.4 | 0.87/2.42 | 5 |
| gll | 32.58 | 20.57 | 19.14 | 1077.0/812.4/712.3 | 321.4/321.3 | 0.53/2.06 | 5 |
| dxc | 31.68 | 19.34 | 18.21 | 970.9/652.2/565.8 | 294.9/294.8 | 0.53/2.06 | 5 |
| dxl2 | 32.14 | 20.08 | 20.10 | 1003.6/692.3/608.8 | 321.0/320.9 | 0.53/2.06 | 5 |
| gll2 | 32.11 | 20.16 | 27.39 | 1059.3/778.0/782.3 | 321.6/321.6 | 0.53/2.06 | 5 |
| glc | 32.07 | 20.09 | 27.60 | 1031.0/755.9/658.1 | 294.8/294.7 | 0.53/2.07 | 6 |
| glx | 32.09 | 20.09 | 26.68 | 1034.0/733.0/658.9 | 294.5/294.4 | 0.53/2.06 | 5 |
| gly | 32.10 | 20.10 | 26.64 | 1059.1/788.8/672.7 | 321.4/321.3 | 0.53/2.06 | 6 |

### Memory boundary (D062)

The same archived daemon, on the same restored profile, loads **eight**
Jet modules: all four core DLLs, DebugInterface, RenderSystem, Render3DCore
and Foundation. Neither graphics backend, Water, Input nor the UI pair
is present in its samples. No claim that a single DLL is responsible.

After returning to the final menu, group committed `MEM_PRIVATE` regions
by allocation base using `VirtualQueryEx`, not a dump or heap walk. Count
committed bytes within each reservation. In the WGL controls, respectively,
the daemon has 289.25/289.36 MiB of these pages, local 315.98. Fully
committed 1 MiB reservations account for **136/136 vs 130** MiB. The
increase is elsewhere: reservations of 16,192 KiB hold 126.61/126.70 vs
143.64 MiB, and partially committed 1/2/4/8 MiB reservations hold
16.38/16.39 vs 31.99 MiB. The same 16,192 KiB group in the client holds
257.67/262.67 vs 353.92 MiB. These groups describe virtual memory, not
allocator identities, useful payload, physical residency or object leaks.
Private bytes also include costs not visible as `MEM_PRIVATE`.

The local daemon already had 313.05 MiB of private committed regions in
Quick Drive. Recheck on sustained growth across repeat unloads or an
allocation trace with ownership. Do not mix allocator and registry owners
to assign the difference to a module.

The DX9 repeats give the same split after both unloads: daemon private
regions 289.98 vs 316.09 MiB, of which 136 vs 130 MiB are fully committed
one-MiB reservations. The corresponding client totals are 542.15 and
586.55 MiB. This is a repeatable footprint difference, **not** evidence
of equal memory consumption or an identified leak.

## JFP5.9

`dxc` and `dxl2` repeat the DX9 pair with a checked panel, 10 s wait
after opening the Driver menu and a one-minute capture as above.
Both have 239 samples, maximum gaps 272 and 257 ms. Composite mean
green is 109.87 in both, standard deviation 0.18/0.19 and range 0.84/0.89.
The five-second pattern is measurable (lag-20 r 0.814/0.857) but the
minimum pairwise water correlation is just 0.04/0.11. This is not the
large coherent oscillation seen in **both** WGL runs. The 40-frame
checks gave step/return 0.2576/0.1818 and 0.2273/0.2121 respectively
(max gap 24.24/54.55 ms, 40 distinct grids each).

### Camera and streaming

Check `station` on first entering camera 2, then `frames-stationary`
after a further six seconds without moving. Compare frame 23 of 24
at the same position, before Page Up. Mean absolute RGB channel errors
below use the original client pixels, not a rescaled screenshot:

| Pair | Depot | Horizon | Consist |
|---|---:|---:|---:|
| dxc vs dxl2 | 0.001 | 1.493 | 0.001 |
| glb vs gll | 0.005 | 0.282 | 0.005 |

Use the [previous depot and horizon crops](../RenderOpenGL.md#terrain-and-material-passes)
and x=626:835, y=295:628 for the consist. No depot pixels with all
channels ≥225 in these settled frames. WGL horizon error was 3.128 on
entry and fell after streaming. The long roof and its far cutoff were
present in both graphs. No persistent local-only truncation, grey overlay
or white ground seen here. This does not establish exact LOD thresholds,
fog equations or every light source.

An 85 ms Page Up is **not** a camera lock. For example, follow the 64×64
client patch centred at (859,626) by normalized cross-correlation in a
170×170 search window from `station` to `settled`. The shift is (18,21)
in `dxb` but (9,11) in `dxc`, both retail, and (8,9) in `dxl2`.
Do not treat different perspectives as shader differences. Check the
moving 24-frame burst separately, including neighbours of the largest
mean absolute change on a 4-pixel grid over x=60:1060, y=50:662.
Track motion is visible; repeated samples and gaps limit the observation.

### Input and briefing (D060)

In the six initial runs the two measured offsets in client pixels were
267/233 (`dxa`), 281/255 (`dxb`), 439/255 (`dxl`), 243/275 (`gla`),
406/248 (`glb`) and 32/279 (`gll`). These are real offsets, not truncated
matches: the original 204-row template had too little overlap for 439.
The common 100-row strip gives mean channel residual below one in all
twelve cases. In `glb` and `gll` the first down/up posts were 101.63
and 101.53 ms apart. **Neither** interval contained a presentation, yet
both moved the text. Do not equate frames with callbacks.

`dxc`/`dxl2`: the first hold (91.35/91.66 ms) moved 277/274 px. On
reload, posting release without a deliberate delay (0.99/1.06 ms)
moved 26/30 px. Neither pair moved farther at a second capture two
seconds later. This distinguishes brief from sustained input but does
not isolate callback deltas. [Fixed-count dispatch](../Interface.md#jfp48)
matches; see the later [in-game callback trace](#briefing-dispatch-d060).

### Reciprocal UI controls

Use the [previously exercised dependency sets](../Interface.md#jfp48)
without splitting InterfaceSystem and InterfaceResources. `dxu` is retail
with both UI modules rebuilt. `dxr` is rebuilt with both UI modules retail.
No other Jet substitution relative to the respective base. Keep both
Debug modules together. These shorter tests go through menu, Quick Drive,
Elevated briefing and the stationary external view, **not** motion or reload.
Both returned to menu. No old mixed graph was reassembled.

Release without a deliberate delay moved 31 and 36 px respectively,
unchanged after two seconds. Neither this nor the primary matrix assigns
D060 to the UI pair. At the final menu the daemon had 289.36 vs 315.64
MiB of private committed regions, following the **dependencies**, not UI.

### Motion through zero (D063)

Include the entire interval from first traction through `capture stopped`.
This includes changes of camera, braking and waiting for the HUD to settle.
Unlike adding two separate phase counts it retains the interval crossing
`braking` (503.3 ms in `gll`). `Away` excludes the write windows above.

| Run | FPS | p50 ms | p95 | p99 | Max | >100/250/500 | Near | Away ms |
|---|---:|---:|---:|---:|---:|---:|---:|---:|
| dxa | 49.58 | 11.1 | 56.6 | 170.2 | 1051.0 | 41/9/3 | 0 | 1051.0 |
| dxb | 40.87 | 16.3 | 61.5 | 168.9 | 1130.5 | 37/7/2 | 1 | 860.2 |
| dxl | 41.02 | 16.9 | 59.7 | 138.9 | 1652.4 | 37/4/1 | 1 | 430.0 |
| dxc | 26.87 | 23.6 | 97.5 | 223.9 | 1759.2 | 51/10/2 | 3 | 526.9 |
| dxl2 | 39.40 | 18.3 | 71.9 | 168.1 | 297.4 | 38/6/0 | 0 | 297.4 |
| gla | 48.59 | 16.3 | 50.3 | 93.9 | 565.7 | 14/3/1 | 1 | 321.2 |
| glb | 37.18 | 17.7 | 75.8 | 177.4 | 590.2 | 42/9/1 | 0 | 590.2 |
| gll | 30.73 | 20.0 | 92.4 | 233.5 | 932.9 | 52/10/2 | 0 | 932.9 |
| gll2 | 36.86 | 18.9 | 64.3 | 213.4 | 436.7 | 37/13/0 | 0 | 436.7 |
| glc | 41.67 | 16.9 | 58.0 | 184.3 | 401.6 | 39/8/0 | 1 | 401.6 |
| glx | 31.71 | 23.7 | 76.9 | 134.4 | 312.9 | 29/1/0 | 0 | 312.9 |
| gly | 39.20 | 19.0 | 64.8 | 129.3 | 554.4 | 26/3/1 | 0 | 554.4 |

`gll2` then `glc` reverse the order without the minute at the water.
The 933 ms maximum did not repeat, but more intervals above 250 ms and
a higher p99 remain on the rebuilt graph. On reload `gll2` needed a second
verified click to dismiss the panel. `warmstation` was taken 38.5 s after
the panel appeared vs 6.2 s in `glc`, with **more** scenery loaded (horizon
error 29.483). The matched pre-Page Up stationary crops give 0.121.
Do not treat these unequal warm screenshots as missing meshes or compare
their memory as equal-dwell samples.

Use the [previously tested display boundary](../RenderOpenGL.md#terrain-and-material-passes):
`glx` changes **only** RenderOpenGL on retail, `gly` restores **only**
retail RenderOpenGL on local dependencies. Both retain an intact graphics
owner graph on their respective sides of the plugin ABI. The lower average
in `glx` does not track the slow tail: only one interval over 250 ms,
vs 13 in `gll2`. Nor do local dependencies alone reproduce that tail.
The [subsequent trace](#wgl-profiling-d063) separates callback time from
buffer exchange. No single-DLL attribution or FPS guarantee.

The static window is the seven-second wait after Page Up. Steady motion
is `drive0` to the next cab switch, before braking. Each cell below is
FPS / p95 ms. Do not mix in first loads, the water pause or operator time.

| Pair | Static | Steady motion |
|---|---:|---:|
| dxc | 28.55 / 87.95 | 41.57 / 55.40 |
| dxl2 | 31.42 / 67.87 | 42.94 / 40.61 |
| glc | 33.70 / 60.66 | 44.85 / 44.10 |
| gll2 | 32.55 / 62.02 | 42.16 / 40.44 |
| glx | 29.47 / 73.84 | 40.45 / 50.50 |
| gly | 34.44 / 59.85 | 44.09 / 38.68 |

### Exit and coverage

- Twelve full paths and two shorter UI controls: 14 verified launches,
  both processes exited zero every time, no matching game exception or
  reporter, no unexpected or renamed Jet image observed. The client
  loaded 16 of 19: Extension, DebugSupport and the other backend were
  not observed. PresentMon reported D3D9 for DX9 and DXGI for WGL.
  Module sampling stops being reliable during shutdown. No statement
  about unsampled short loads or individual unused exports.
- The full paths showed movement, cab and exterior changes, advancing
  clock and odometer, braking to zero, in-process reload and no-save
  return. The `ride3` HUD readings are not speed maxima: `glb` and `gll`
  both showed 34 km/h and stopped at 178 and 181 m respectively.
  No Moscow, physical device, fullscreen, forced loss or actual monitor
  calibration test. No test of flying to a particular street block.
- No unknown command, unknown vertex, rejected command or exception in
  the sampled client logs. Do not call them warning-free: 73,230
  `InternalFindUnstitchedAttachmentPoint` lines per full run, 48,820 per
  short run, and the same eight `GSMachine` library load errors (−2) in
  each daemon log after removing timestamps. Traffic messages vary
  with time spent in Driver. Normal stock database close and termination.
- After final exit, restore the **incoming** mix and daemon `238557d709ab`,
  settings and logs, not the retail control. Verified all 23 mutable and
  seven fixed hashes, all 40,691 profile file records and eight Builtin
  archives. Per-run changes and the independent snapshot remain private.

**Initial decision (before the investigations below):** no unrestricted
sign-off. Preserve the measurements, not the initial attribution: D059
was a historical water caller defect, D061 is shared and the excess
archive storage in D062 has since been corrected. No automatic JFP6.

## Archive ownership (D062)

**JFP5.9.1 supersedes the earlier open attribution**, not the original
measurements. The stock daemon executable is byte-identical to archive
`7b066f745b65` throughout; neither the lab patch nor the reconstructed
daemon is used. New run suffixes follow the same directory convention.
Large private captures and deltas are archived under `jfp59-se3uag70`
on the local evidence drive, with hashes compared during transfer.

Compare after the stationary Quick Drive → Elevated → menu path, without
a second load. Sample private bytes first. Read only heap headers, block
counts and offsets from the verified lab process. Then attach a bounded
REA Frida probe to **that daemon**, identify VC80, UCRT and VC71 by
`_get_heap_handle`, lock one at a time, accumulate `HeapWalk` busy
`cbData` by size in native memory, unlock before reporting. All walks
ended with `ERROR_NO_MORE_ITEMS`. No payload retained. The UCRT handle
is also the process heap: these are heap totals, not a call-stack claim.
Do not use the instrumented launches as FPS controls.

| Run | Jet | Private MiB | Archive blocks | Carved bytes | UCRT busy bytes |
|---|---|---:|---:|---:|---:|
| m59b | retail | 294.64 | 12 | 11818996 | 312870 |
| m59l | old | 320.98 | 8 | 7926464 | 29091684 |
| m59f | compact index, CRT directory nodes | 294.92 | 12 | 11818996 | 824890 |
| m59p | corrected directory owner | 295.02 | 12 | 11818996 | 336930 |

`m59a` was an initial retail menu sample only. `m59l` also had an early
heap measurement; the original uninstrumented `dxl`/`dxl2` measurements
above independently show the excess. Every loaded graph had 152,432
live archive records in **both** processes. `m59l` retained 152,437
four-byte and 196,010 48-byte process-heap blocks, plus repeated name
buffers. The intermediate removed these but retained 24,219 twenty-byte
blocks. The final change moved the directory nodes to Jet's allocator.
The VC80 24-byte class rose from 10,694 to 34,858 (retail 35,021).
No exact match claimed for unrelated allocations or transient counters.
The [source and differential control](../KernelStandard.md#jfp591--archive-index-ownership-d062)
identify the cause; an absence of continued growth alone would not.

## WGL profiling (D063)

JFP5.9.2: alternate retail/local then local/retail. Use a bounded
client probe, QPC and wall-clock markers, PID-filtered PresentMon
intervals wholly between traction and the stopped capture, and process
I/O and CPU samples about 25 ms apart. The second pair includes the
actual virtual handlers from the TaskManager queue. Tracing changes
scheduling; these are not uninstrumented FPS results.

| Run | Intervals | p50 / p95 / p99 / max ms | >100 ms | Max in Present API ms |
|---|---:|---|---:|---:|
| p59a retail | 2130 | 17.39 / 30.77 / 62.95 / 228.59 | 4 | 0.66 |
| p59l local | 1900 | 19.09 / 35.31 / 66.48 / 197.53 | 7 | 0.80 |
| p59l2 local | 1917 | 19.11 / 34.92 / 64.38 / 221.79 | 6 | 0.66 |
| p59b retail | 2111 | 17.30 / 32.01 / 61.83 / 231.71 | 5 | 0.84 |

No interval exceeded 250 ms here. Timed `SwapBuffers` calls stayed
below 2 ms (not the same quantity as the last column). At the two
reverse-order maxima the game's `MainTask` took 214 / 223 ms. Samples
bracketing them included 598 / 622 reads (925.1 / 973.4 KiB), no
writes. This is correlation, not an attribution to disk or the driver.

Separately, at rest in the same exterior view for 12 seconds (`p59c`
retail, `p59d` local), group `Layer::UpdateLayer` by the virtual update
target. The `trainz.exe+3d3dce` import thunk resolves to
`Render3DCore!ViewPort::Update` (retail `737f0`). Its inclusive time
per parent `LayerManager::Update` was 8.678 / 10.448 ms, with 14.000 /
14.005 calls per parent. The scene outside the HUD differed by 1.468
mean channel units. The extra 1.77 ms is localized to the viewport
path, **not** evidence of a wrong traversal or an explanation for
932.9 ms. Separate `ViewPoint::RemoveAll` and scene traversal with
matched work counts before assigning a specific owner.

## Briefing dispatch (D060)

JFP5.9.4: the fixed-count `diff_ui_desktop` check still matched on
both dependency sets (`20270101T230225143666Z`, 3/6/9/12 then stationary).
**The game does not use that slider for this track.** The focus seen in
`NormalState::UpdateAutomatic` (retail `fba0`, local `25ff0`) has table
`trainz.exe+6d04ec`, FastLeft clear. One down/up pair (`f2780`, `f2880`)
reaches the game's own controls. The 16×612 track has table `6cef3c`,
mouse handler `e73c0`. A down (state 1) and each held update (state 3)
produce steps, without repeating Jet `Slider::LDown` or `Progress::IncPage`.

At client (566,371), starting at zero, mode `+104` is 2 and snap `+db`
is off. `e74ca` multiplies the current float at EXE RVA `835550` by 80;
slot `+dc` (`e76e0`) multiplies `+fc` (612) by that argument, then by
0.05, and adds the old `+f0`. `e5890` stores the position. Replaying
**each** operation in float32 from the measured input reproduced every
argument and resulting position exactly. No clamp in these samples.

| Run / press | Posted ms | Held updates | Step inputs (ms) | Position | Pixels / +2 s |
|---|---:|---:|---|---:|---:|
| i59a real | 91.20 | 4 | 24.5269 23.8663 24.5107 24.6569 24.3333 | 298.39676 | 299/299 |
| i59l initial | 91.11 | 7 | 13.1901 15.0311 15.2497 14.3251 13.7997 14.1153 14.1180 13.4640 | 277.34128 | 278/278 |
| i59a fast | 0.94 | 0 | 12.1479 | 29.73806 | 30/30 |
| i59l fast | 0.93 | 0 | 14.1513 | 34.64238 | 35/35 |

`i59a` retail, `i59l` rebuilt. Fresh briefing for each measured sequence,
except that `real` reused a verified top after an exploratory press with
zero image displacement. That intermediate routing probe and an earlier
failed hook are excluded, not counted as matches. On both graphs the
position stayed fixed at subsequent idle calls 1, 25 and 130; both image
measurements were within one pixel. Equal callback count alone is
insufficient even for a single step. This explains the measured variation
without changing the game's timing or inferring unrecorded past events.

## Final paired replay

JFP5.9.5: four full paths **without injected probes**. Same controls as
above; local `jfp59-se3uag70` changes only KernelStandard (`28ce9a169a1e`)
from `jfp47`. DX9 retail then rebuilt, WGL rebuilt then retail. The `a`
and `l` suffixes denote retail and rebuilt. PresentMon, process sampling
and verified-window capture were active. The first table uses the entire
traction-to-stop interval, not just the pre-braking window.

| Run | FPS | p50 ms | p95 | p99 | Max | >100/250/500 | Near | Away ms |
|---|---:|---:|---:|---:|---:|---|---:|---:|
| d59a | 66.86 | 14.6 | 28.6 | 60.3 | 152.0 | 10/0/0 | 0 | 152.0 |
| d59l | 61.53 | 16.1 | 31.0 | 60.1 | 156.8 | 8/0/0 | 0 | 156.8 |
| g59l | 58.75 | 17.1 | 32.1 | 62.5 | 138.3 | 8/0/0 | 0 | 138.3 |
| g59a | 63.14 | 15.7 | 28.7 | 62.9 | 154.1 | 7/0/0 | 0 | 154.1 |

Respectively 2,421 / 2,256 / 2,152 / 2,318 complete intervals. A
413.6 ms interval straddled the **start** of traction in `d59a` and
is not inside the window. Both rebuilt runs had lower average FPS.
The extreme WGL tail did not repeat. Do not infer a speedup from D062
or dismiss D063 on one more pair. Earlier runs had much wider variance.

Same [load and private-byte columns](#loads-and-memory); `Late` here
counts client / daemon enumeration errors, all after the close request.

| Run | Quick | First | Repeat | Trainz MiB | Daemon MiB | Gaps | Late |
|---|---:|---:|---:|---|---|---|---|
| d59a | 32.40 | 19.11 | 25.66 | 937.2/637.2/540.1 | 293.7/293.7 | 0.52/2.06 | 5/0 |
| d59l | 32.03 | 20.02 | 25.65 | 948.4/647.0/533.4 | 294.6/294.6 | 0.53/2.06 | 6/1 |
| g59l | 32.06 | 20.07 | 25.66 | 1036.7/736.3/656.8 | 294.9/294.9 | 0.52/2.06 | 5/0 |
| g59a | 30.94 | 20.07 | 26.62 | 1029.7/758.2/648.1 | 294.3/294.3 | 0.52/2.06 | 6/1 |

- No repeat of the roughly 26 MiB daemon excess. Each log records two
  database writes and the same eight `error -2` entries. No new unknown
  command, vertex format, exception or rejected command reports.
- Forty Quick Drive frames per run: short-return maxima 0.1667 / 0.1667 /
  0.3333 / 1.3788. No repeat of 46.4848. This does not remeasure the
  minute-long modulation. Both briefings scrolled in each run.
- Elevated: stationary, roof, cab, external, motion and braking to zero,
  exit without saving, reload and return to menu. Moving captures had
  24 / 21 / 24 / 24 distinct frames out of 24. The settled three-crop
  mean absolute differences were 3.350 / 2.935 / 3.396 on DX9 and
  0.206 / 0.489 / 0.172 on WGL. No general draw-distance claim.
- All 17 additional launches (five memory, six profiling, two UI, four
  full replays) verified, 0/0 exits and no primary exception. Sampled
  16 client and eight daemon Jet modules, no renamed originals. Restored
  the incoming mix including daemon `238557d709ab` **after** testing;
  verified 23 mutable files, seven fixed hashes, 40,691 profile records
  and eight Builtin archives with both processes gone.

D059 and D062 have failing and passing controls. D060 and D061 are
shared behavior. D063 stays open; no unrestricted performance or
integration sign-off, no new Moscow run or JFP6 decision.

## Viewport cost

JFP5.10.1: same stock daemon, common corrected TNI and restored profile.
Stationary Elevated Railroad, exterior WGL. Time complete parent
`LayerManager::Update` calls with QPC, grouping only children on that
thread. Each row has 240 parents and 3,120 calls to each Core entry.
Means in ms per parent, **inclusive**, not additive. The 13 actual
`ViewPort::Update` entries are narrower than the earlier `UpdateLayer`
grouping by slot. See [diagnostic failures](#diagnostic-failures)
before using either local sample.

| Run | LayerManager | ViewPort | RemoveAll | ViewPoint | Camera Cull |
|---|---:|---:|---:|---:|---:|
| v510a retail | 8.9122 | 8.8857 | 0.0134 | 8.8271 | 8.7536 |
| v510l old | 10.2375 | 10.2142 | 0.0124 | 10.1591 | 10.0928 |
| t510a retail | 12.3346 | 12.3098 | 0.0128 | 12.2535 | 12.1827 |
| t510l fixed | 12.9074 | 12.8825 | 0.0122 | 12.8278 | 12.7592 |

`Camera::Cull` (`14e70`) dispatches root slot +0c at `14ef2`. Eleven
calls per parent reached `trainz.exe+10f5f0`, one another root and one
no root. A second 180-parent pass counted 576,540 vs 418,807 entries
at `10f5f0` including recursion, **not** unique objects. No hits at
the selected `Cell::Cull` entry. Timings with recursive probes are not
comparable. The `v` pair starts early, the `t` pair 53 seconds after
the cab capture. Do not subtract these pairs to estimate a speedup.
REA timing evidence prefixes in table order: `ev_175339653011`,
`ev_0dd687bbb753`, `ev_cfa351648d07`, `ev_11e362bf1b69`.

## Traversal counts

JFP5.10.2: count separately, gated by `Camera::Cull` on the parent
thread. Totals over 32 updates (416 cameras) per row. `Visible` is
the sum of final ViewPoint counts, not distinct meshes. `Checks` is
base `Particle::CheckVisible`, `+78` its calls from the particle loop
identified by the return address. `+0c` counts calls from that loop
to the EXE handler above, not every virtual target. Allocations cover
Jet `Alloc::New/Delete` in scope, not all heaps or resource threads.

| Run | Visible | Particle Cull | Checks | AABB | +78 | +0c | New/Delete | New bytes |
|---|---:|---:|---:|---:|---:|---:|---|---:|
| w510a early | 18957 | 71504 | 751543 | 750903 | 749750 | 52011 | 137/488 | 9146 |
| w510l early | 18805 | 70910 | 746878 | 746238 | 745069 | 51564 | 225/81 | 19487 |
| w510a late | 34080 | 137504 | 1309030 | 1308678 | 1307200 | 100736 | 0/0 | 0 |
| w510l late | 34272 | 138848 | 1318913 | 1318561 | 1317120 | 101760 | 0/0 | 0 |

Old local first, then retail. Starts 18.85/19.04 and 52.53/52.72 s
after cab respectively. Matched late scene MAE 1.852 outside the HUD.
Both sides nearly doubled their work while stationary. Neither a fixed
extra traversal nor steady Jet allocation explains the gap. AABB tests
dominate the check count, not necessarily execution time. REA prefixes
in table order: `ev_75946f4b1f41`, `ev_83df75afaadc`, `ev_933050900f16`,
`ev_b6c49ced37bf`.

After the [Core fixes](../Render3DCore.md#jfp510-culling), the separate
late-work windows after `t510a/l` timing gave 34,304/34,464 visible,
1,317,972/1,333,466 checks, 101,600/103,168 EXE slot calls and no Jet
allocations or releases. The local +78 return filter initially pointed
at `2681a` rather than `26817`; its zero was invalid. A separate sample
at the corrected address counted 1,331,616. Do not combine its totals
with the first window. Residual Cull time and work counts differ;
no exact same-object comparison or attribution of the 933 ms tail.

## Diagnostic failures

Six instrumented starts, four clean. Retain the completed measurements
above but **exclude both failed runs from acceptance**:

- D066 `v510l`, old Core: after timing, the additional interior-site
  counter pilot (`ev_50c7150861a8`) produced no sample. Primary dump:
  `c0000005` reading `8bffffe1` at Core `4f839`, `ViewPoint::Add`,
  dereferencing the pointer from `[esi+8]`. Both exit codes zero but
  `gameException` true, report declined. No replay of interior hooks;
  fresh `w510l/a` entry-only runs both exited normally.
- D067 `t510l`, fixed Core: after repeated attachments, the last
  entry probe (`ev_c6a13f5e54a8`) returned counts but presentation,
  game clock and menu response stopped. Diagnostic minidump: main
  thread waiting in ntdll; stack words are not a causal unwind.
  No game exception. With explicit authorization, terminated only
  the revalidated hung lab client (−1); daemon exited normally (0).

Both causes are unresolved. Do not infer a production crash or blame
the driver from these runs. Retain dumps privately. Use external
sampling and a longer stationary control before attaching again.

## JFP5.10 replay

JFP5.10.4–5: six full unhooked paths, only Jet changed within each
pair. Same [measurement boundaries](#final-paired-replay). Order below.
`Drive` ends before braking; all other frame metrics include the stop.

| Run | Drive FPS | Intervals | FPS | p50 ms | p95 | p99 | Max | >100/250/500 |
|---|---:|---:|---:|---:|---:|---:|---:|---|
| d510a retail | 85.48 | 2474 | 67.40 | 14.6 | 27.1 | 58.5 | 151.3 | 10/0/0 |
| d510l fixed | 85.03 | 2415 | 66.14 | 14.8 | 28.4 | 54.7 | 161.0 | 5/0/0 |
| g510l fixed | 52.56 | 1478 | 40.39 | 18.5 | 54.2 | 186.0 | 393.7 | 32/9/0 |
| g510a retail | 50.80 | 1454 | 39.77 | 18.9 | 59.0 | 160.8 | 421.1 | 32/7/0 |
| g510b retail | 59.27 | 1739 | 47.31 | 17.5 | 49.9 | 88.3 | 503.4 | 13/1/1 |
| g510p fixed | 56.40 | 1676 | 45.74 | 18.7 | 50.9 | 93.7 | 193.9 | 16/0/0 |

The DX9 through-stop gap was 1.9% in this pair. WGL changed leaders
after reversing order; local p99 was higher both times. The worst frame
was **retail**, 1.91 s after braking, 0.11 ms in the Present API.
No >250 ms interval near a lock event and no repeat of 932.9 ms.
D063 remains open. A faster kernel is not a guaranteed frame-rate gain.

All six verified, 0/0 exits, two database writes each, no exceptions.
Quick Drive water short-return maxima ≤0.8636. Both briefings scrolled,
camera changes and movement were visible, speed returned to zero, then
reload, discard and menu exit. Post-menu stock daemon 294.7–296.0 MiB.
Two further unhooked WGL controls held the same stationary exterior view.
At 19, 53, 96, 122 and 160 seconds after the cab capture the HUD stayed
at zero speed and distance with advancing time. Between the first and
last samples, `s510o` (old Core) had 4,041 complete intervals, maximum
215.39 ms; `s510l` (fixed Core) had 4,257, maximum 391.97 ms. Both
responded to the menu, returned without saving and exited 0/0. Neither
diagnostic failure repeated. This bounds the observation, not its cause.

All fourteen starts used stock daemon `7b066f745b65`; twelve verified.
After shutdown restored 23 files including incoming daemon `238557d709ab`,
seven fixed hashes, 40,691 profile records and eight Builtin archives.
No Moscow, installed profile or x64 test. Hold unrestricted sign-off.

## External profiling

JFP5.11.1 (Win32 Release 61388): no debugger, injected probes, game
patches or DLL changes. Same controls as [JFP5.10](#jfp510-replay).
`a/b/y` retail, `o` pre-fix Core `28cb106d1d99` (`jfp59-se3uag70`),
`l/p/x/z` corrected Core `2d5aa2ff3b3b` (`jfp510-kpi0yy68`). Archive
daemon `7b066f745b65` without write suppression, client `4dfaaca5bd60`,
common shutdown-corrected TNI. Not a pristine TNI assessment.

Use an independent, bounded real-time ETW system logger, QPC clock,
no global interval change or saved system-wide ETL. Filter to the
verified game window thread before writing events. Retain sampled IP,
context switches, wakeups, logical file read/write sizes, disk read
initiations and hard faults. The observer self-test identified all
136 reads of 4,096 bytes and recorded CPU, switch and ready events.
All nine live traces stopped with zero reported event/buffer loss.
No remaining observer sessions. Private evidence `jfp511-16e0ovkq`,
keyed by run and PID/TID; retain no game data in source control.

Convert ETW timestamps to UTC and align PresentMon by PID, creation
time and wall clock. Count instruction addresses only, **not stacks**
or exact durations. The window thread is not the whole process.
Some consecutive switch events lacked alternating directions even
with no reported loss. Do not equate inferred scheduled time with
measured CPU time. Use logical read counts only for correlation.

### Stationary external controls

JFP5.11.2: 186 s capture from the stationary exterior view, no
traction. Complete Present intervals between the 19 and 190 s HUD
checks after cab capture. Speed and odometer stayed zero, clocks
advanced and the menu responded in all three cases.

| Run | Intervals | p50 ms | p99 | Max | >100/250/500 |
|---|---:|---:|---:|---:|---|
| s511o old | 4779 | 29.66 | 115.61 | 236.86 | 62/0/0 |
| s511l fixed | 5296 | 27.09 | 96.60 | 188.83 | 51/0/0 |
| s511a retail | 4400 | 29.02 | 119.45 | 278.35 | 118/1/0 |

Neither the old [D066 exception nor D067 hang](#diagnostic-failures)
recurred. The longest corrected-Core interval contained 189 window
thread CPU samples and no read events. This rejects a universal
read-stall explanation, not a particular failure mechanism.

### External Driver runs

JFP5.11.3–4: full Quick Drive, Elevated movement, camera changes,
braking, zero-speed check, discard, reload and menu exit. First six
with a 49 s ETW window starting three seconds before traction; final
three with only the usual harness, HUD and PresentMon. Same timing
script in both groups. Counts include complete traction-through-stop
intervals; API determined by module hash, not the DXGI runtime label.

| Run | Intervals | FPS | p50 ms | p95 | p99 | Max | >100/250/500 |
|---|---:|---:|---:|---:|---:|---:|---|
| g511a retail | 1675 | 45.52 | 18.3 | 51.8 | 92.4 | 216.7 | 13/0/0 |
| g511l fixed | 1029 | 27.94 | 25.7 | 84.7 | 167.0 | 296.9 | 38/1/0 |
| g511p fixed | 1035 | 28.15 | 25.5 | 84.8 | 141.7 | 550.9 | 34/2/1 |
| g511b retail | 1771 | 48.06 | 17.5 | 51.3 | 92.8 | 207.1 | 11/0/0 |
| d511l fixed | 1679 | 45.71 | 18.3 | 50.8 | 80.8 | 325.7 | 11/1/0 |
| d511a retail | 1114 | 29.62 | 24.0 | 81.5 | 140.3 | 294.8 | 33/3/0 |
| g511x fixed | 1069 | 29.15 | 25.4 | 83.6 | 140.3 | 291.4 | 37/2/0 |
| g511y retail | 1058 | 28.79 | 24.9 | 79.9 | 140.8 | 309.9 | 33/2/0 |
| g511z fixed | 1046 | 28.43 | 25.5 | 84.3 | 141.9 | 256.7 | 30/1/0 |

With ETW the WGL gap persisted in both orders. The four WGL runs
each had one swap-chain address through motion and no adjacent timestamp
gap differing from its PresentMon interval by more than 0.2 ms.
Identical camera commands and comparable captures do not establish
equal traversal work. In the 17–20 s overhead view, Core accounted
for 730/831/856/733 samples in order. The local `SetChildDirtyFlags`
(`31570`) calls the `+4c` getter, whereas retail `51fa0` reads the
field directly. Both propagate the mask and recurse; local `270b0`
is a folded getter address, not proof of a specific caller. No finding
of a wrong branch or an extra traversal from sampled IPs.

DX9 reversed the average ordering. Without the added observer, `g511x`
needed another Easy Mode confirmation and had a longer briefing dwell;
keep it separate. The matched `g511y/z` pair differed by 0.36 FPS.
Do not attribute that change to ETW alone: there was no randomized
control for ambient load and retail itself moved into the slower band.

### Shared Trainz stall

In the unchanged EXE, `202c9f–202cc0` walks links at +4, calls
`203340–2033a9` on the item at +10 hex, and compares a float at
+54 hex before insertion (`202cc1` or `202ced`). The helper checks
the field at +34 hex and can allocate it lazily. Its samples do not
count allocations or prove the caller. For each run choose the frame
with the most samples in these two ranges. End time is relative to the
logged `braking` marker, **not** a measured physics transition.

| Run | End s | Interval ms | Search | Helper | All thread samples | In Present API ms |
|---|---:|---:|---:|---:|---:|---:|
| g511a | 1.210 | 216.74 | 68 | 65 | 155 | 0.17 |
| g511l | 1.222 | 216.13 | 63 | 62 | 145 | 0.12 |
| g511p | 1.223 | 213.20 | 47 | 81 | 145 | 0.23 |
| g511b | 1.211 | 207.10 | 54 | 66 | 137 | 0.14 |
| d511l | 1.210 | 206.91 | 54 | 67 | 139 | 0.32 |
| d511a | 1.256 | 284.63 | 70 | 68 | 176 | 0.31 |

In a common +1.0 to +1.3 s window, the same ranges had 133, 125,
128, 125, 142 and 138 samples. The shared CPU burst is distinct
from the **550.914 ms** `g511p` interval ending at +2.170 s. That
interval contained just **1/309** samples in the two ranges, 865
logical reads (2,397,329 bytes), 0.11 ms in Present and no disk-read
initiation or hard fault attributed to that thread. Its switch stream
had 36 non-alternating transitions: exact wait attribution is unsafe.
No >250 ms interval near a database lock event in any of the nine runs.

The original `gll` 932.85 ms interval ended at +1.940 s and spent
0.1051 ms in Present. It overlaps the common burst in time but has no
concurrent IP trace. Do not assign the whole interval to that search,
disk, AMD or a specific Jet module. No change to the original EXE.

### External replay decision

JFP5.11.5: 12/12 verified 0/0 exits, no new dump, hang or exception.
Nine moving paths, short water return at most 1.2121 and daemon
294.1–295.3 MiB after return. Restored 23 mutable files including the
incoming daemon, seven fixed hashes, 40,691 profile records and eight
Builtin archives. D063 stays open for the variable workload and longer
tail. D066/67 remain historical failures of unknown cause, **not**
established game regressions or proven instrumentation defects.
Hold unrestricted sign-off. A useful next control is repeated fixed-view
work counts without patching any code, with host scheduling and CPU
frequency recorded. JFP6 not started.

## Fixed-view controls

JFP5.12.1, Win32 Release 61388, isolated WGL at 1280×800. Same client,
stock daemon **7b066f745b65**, common shutdown-corrected TNI and reset
profile as [JFP5.11](#external-profiling). No extra ETW sampler, debugger,
hooks, clock, affinity, priority or power changes. Keep PresentMon and
the normal lab monitor. Private series `jfp512-_s_ivupm`: protocol,
per-run numerical samples, one-second counters and derived windows.

Validate a PDH query on the observer first. Once per second collect
Processor Frequency, % Processor Performance (uncapped) and % Processor
Time for `_Total` and each of 16 logical processors, plus System
Processor Queue Length. Use the aggregate for matching, not the clock
of an assumed core. Frequency stayed at 4501 MHz in the main series;
performance varied. Neither identifies the exact clock of a migrating
thread. Check the HWND owner's PID, creation time, executable, client
size, loaded modules and hashes. Verify the thread handle belongs to
that PID. Sample process and window-thread kernel + user time, thread
cycles and logical process I/O. Cycles are comparative, not GHz.
Estimate other load as total busy percent minus client CPU seconds
× 100 / (16 × elapsed seconds). This includes daemon and observer.

### Completed-frame sampling

JFP5.12.2: query and read only. The scheduled task is the **EXE**
override at RVA `112040`, not the RenderSystem export. It forwards
the same receiver through `1120c4` to `RenderKernel::Update` (retail
`39c20`, local `2ddd0`). Use a complete task list between dispatches;
the running task can be absent. Check the import target, intrusive
links, counts, parent/kernel pointers and virtual targets including
the EXE `3d3dce` ViewPort thunk. Revalidate the graph every five seconds.

Offsets in hex: kernel +7c gives Display, +28 the inline LayerManager,
+2c its root. The display +44 virtual slot **begins** the frame before
layer updates; the later `39d12` call is on the texture manager. Take
the sum of the 14 root ViewPoint counts (ViewPort +e8, back-reference
+9c) only **outside** Begin/End, with unchanged frame (+3c), phase
(+70) and traversal counter bracketing the read. The latter is Core
RVA `dca30` retail, `f3c80` old, `f2c80` fixed. At 40 Hz discard
torn reads and retain one sample per observed completed frame. These
are retained list sizes, including potentially inactive layers, not
unique objects, actual submissions, all cull work or GPU load.

`s512o` old Core pilot: sample from +71 s, not part of the paired
series. 1,092 distinct completed samples through +191 s, 34 unstable
reads and five skipped polls. Adjacent sampled frame numbers one
apart showed both 13 and 19 traversal increments. Seven of the 14
slots had the visible flag at checkpoints. Do not infer update count
from either number. Display advanced 3,929 times between first and
last samples versus 3,108 PresentMon events. HUD checks at 96, 122,
160 and 190 s showed zero speed and distance travelled. No D066 repeat.

### Fixed-view series

JFP5.12.3: Quick Drive then Elevated Railroad, same briefing and
camera sequence as the [stationary controls](#stationary-external-controls).
Anchor to cab capture, not process start. Verify the exterior view,
advancing clock, zero speed and **0.000 km** at +19, 53, 96, 122, 160
and 190 s. Compare the 800×500 RGB crop `[7,675) × [38,407)` at
each checkpoint; require mean absolute channel error below 5/255.
Pair maxima 2.288 and 2.551. Order: retail, fixed, fixed, retail.
No longer briefing retry. Local `jfp510-kpi0yy68` includes D062/64/65.

Unfiltered `[19,189)` s. Samples are distinct completed snapshots;
Display and traversal deltas span the first to last such snapshot.
PM counts events by end time; percentiles and maximum are intervals
in ms. Last columns are median list sums at 53–96 and 160–189 s.

| Run | Samples | Display | Traversals | PM | p50 | p95 | p99 | Max | Mid | Late |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| s512a | 1668 | 6583 | 116179 | 5217 | 26.02 | 61.60 | 96.09 | 243.28 | 1034 | 1174 |
| s512l | 1686 | 6360 | 111750 | 5241 | 26.96 | 60.47 | 103.97 | 191.56 | 1060 | 1200 |
| s512p | 1659 | 6332 | 111236 | 5170 | 26.97 | 62.02 | 106.50 | 175.27 | 1059 | 1199 |
| s512b | 1683 | 6533 | 115103 | 5312 | 26.21 | 59.93 | 92.14 | 159.47 | 1067 | 1207 |

### Matched frame cost

JFP5.12.4: preselect 34 non-overlapping five-second bins per pair
starting at +19 s. Match only equal ages. Require ≥10 distinct samples
spanning ≥4 s on each side, median list sums within 3% of the smaller,
traversals per Display increment within 0.35, equal reported MHz,
mean performance and other load within 3 percentage points each and
mean queue ≤2 on each side. No timing-outcome filter. Reject +154–159 s
in both orders on visibility and +139–144 s in the first on missing
PDH performance at +143 s. **65/68** paired bins retained. Maximum
performance and other-load differences 0.74 and 1.86 points rounded up.

Estimate CPU ms per internal frame as window-thread CPU ms per elapsed
second over the whole bin divided by Display increments per second
between its first and last completed samples. Same denominator for
thread cycles. The first two time columns are separate medians;
changes are medians of **within-bin** local/retail ratios minus one,
in percent. Rate is Display increments/s, PM is events/s.

| Pair | Bins | Retail ms | Fixed ms | CPU % | Cycles % | Rate % | PM % | List % |
|---|---:|---:|---:|---:|---:|---:|---:|---:|
| a → l | 32 | 25.893 | 26.916 | 3.68 | 3.54 | -3.51 | 0.00 | 2.51 |
| p → b | 33 | 26.133 | 26.870 | 3.07 | 3.07 | -3.05 | -2.01 | -0.75 |
| Both | 65 | 25.969 | 26.876 | 3.34 | 3.22 | -3.22 | -1.23 | -0.66 |
| List ≤1% | 35 | 26.119 | 26.848 | 3.07 | 3.07 | -3.01 | -1.23 | -0.75 |

Fixed used more window-thread time in all 65 bins. The tighter list
cut is a sensitivity check, dominated by the reverse order (30/35).
Bins share four launches, **not** 65 independent trials. Neither the
sign change in list size nor similar host load isolates a module.
Keep this repeatable graph-level cost as D068, not a proven code defect.

### Sparse control and presentation gaps

Observer thread CPU time ranged from 0.10 to 2.56% of one logical CPU
in the main runs. Repeat separately with only Display and traversal
reads at 1 Hz between graph checks, **no** list sampling. Reject retail
`s512x`: despite 0 kph, the odometer reached 0.016 km and the camera
error exceeded 51. The original sequence includes W/S. Omit both keys
for both repeats, retain camera timing and check all six images and
odometers. `s512r/y` pair maximum error 2.123. Do not pool these with
the matched series or infer the cause of the wrong view.

Over +19–189 s, retail/fixed: 6,562/6,352 Display increments,
17.634/17.565 traversals per increment, 111.30/111.36% performance,
3.48/3.52% other load. Direct thread CPU deltas per Display increment
were 25.666/26.498 ms (**+3.24%**), positive in all five checkpoint
spans ending at +189 s. Frequent list reads are not required for this
direction of change. This control does not measure equal visibility.

PresentMon recorded 5,070/3,997 events. The longest retail gap was
443.310 ms, the longest local gap **833.946 ms** at +166.410–167.243 s
(836.396 ms between display changes, 0.1175 ms in Present). One
composed-flip chain per run; no missing timestamps or adjacent interval
error above 0.2 ms. In `s512y` at +166/167/168 s the internal counter
was 13,409/13,441/13,472; the thread used 1.0 CPU s in each surrounding
second. These boundaries cannot prove progress **inside** the gap.
Do not treat PM gaps as single Jet frames or assume missing events,
driver stalls or the [braking search](#shared-trainz-stall). D063 remains
open; this stationary test did not replay braking.

### Fixed-view decision

JFP5.12.5: 8/8 clean 0/0 exits including the rejected view. No new
exception, dump or hang. Old Core pilot and corrected Core repeats
add negative evidence for D066/67 without resolving either cause.
Restored all 23 mutable files including the incoming modified daemon;
verified seven control hashes, 40,691 profile entries and eight Builtin
archives. No engine change. Hold unrestricted sign-off and JFP6.
To distinguish D063 from D068, correlate subsecond Display progress
with actual presentation gaps before assigning cost to a Jet function.

## Subsecond controls

JFP5.13.1: same [Win32 WGL controls](#fixed-view-controls), stock daemon
`7b066f745b65` and corrected TNI. Compare retail Core `2a2ddc2222b4`
with corrected `2d5aa2ff3b3b` in their respective complete graphs.
Use the no-W/S camera sequence
on Elevated Railroad. Six runs, each with six stationary HUD checks
through +190 s. Maximum paired image errors 0.874, 2.117 and 0.370.
No injection, debugger, system tuning or focus change by the harness.

Private `jfp513-hlabc9b8`. Sample [Display, phase and traversal](#completed-frame-sampling)
every 10 ms from +17 to +192 s. Keep stable in-frame counters too, but
read list sizes only out of frame. Reject reads taking >2 ms. Recheck
the graph every five seconds. For `s513a/l/p/b` add the [window-thread
ETW observer](#external-profiling) for 178 s; `s513r/y` omit it.
All four reported zero event/buffer loss. Match by PID, thread,
creation time and wall clock. Use PM intervals ending in `[19,189)` s.

### Progress inside presentation gaps

JFP5.13.2: inspect **every** interval ≥100 ms. Discard 5 ms at each
edge when measuring counter progress. In the archived 25 ms data
`s512a/l/p/b`, Display advanced inside **205/210** such intervals,
including ≥2 increments in **190/210**. In the 243.276 ms `s512a`
interval ending at +126.051 s, nine samples spanning 199.60 ms showed
seven Display and 121 traversal increments. That was **not** a single
slow Jet update. The 1 Hz `s512y` extreme cannot be reclassified this way.

In the six new runs, cumulative Display minus cumulative PM event
count varied by at most **one** at sample times, versus 1,125–1,371
in the archived four. Count all stable samples here, not just completed
list snapshots. Same DXGI composed-flip label and sync interval zero;
PM counts are not guaranteed displayed frames. The series changed
sampling rate and camera preparation. No causal inference from the
change in cadence or from adding ETW.

| Run | PM events | ≥100 ms | Max ms | Skipped polls | Unstable reads |
|---|---:|---:|---:|---:|---:|
| s513a retail | 6742 | 2 | 142.139 | 36 | 169 |
| s513l fixed | 6501 | 3 | 145.406 | 27 | 150 |
| s513p fixed | 6536 | 3 | 147.525 | 25 | 141 |
| s513b retail | 6694 | 2 | 145.795 | 27 | 141 |
| s513r retail | 6815 | 2 | 153.490 | 31 | 132 |
| s513y fixed | 6501 | 1 | 153.940 | 23 | 129 |

In **12/13** new gaps Display did not advance between interior samples;
the remaining one advanced once. In all ten traced cases the longest
observed span outside Begin/End with the same frame and traversal
number was 80.10–110.09 ms, with only 1–7 thread CPU samples there.
Across the **whole** PM interval, 200–296 logical reads, 177–269 of
them two bytes. No attributed disk-read initiation or hard fault.
Switch/ready estimates give 88.78–114.86 ms waiting; no non-alternating
transition inside those ten intervals, though the full traces have
such errors. Treat wait times as estimates, not identified wait objects.

Both graphs show this pattern near +64 and +180 s. At +63.972 (`a`)
and +65.308 (`l`) both had 237 reads / 63,976 bytes, 208 two-byte
reads and <0.12 ms inside Present. `p/b` likewise shared 232 reads /
62,682 bytes near +64 s. The two fixed runs also had a gap near
+119 s. No overlapping logged daemon WriteDatabase start. Read sizes
do not identify files, RPCs or a cause. No >250 ms replay; do not
transfer this explanation to the 551/834/933 ms historical intervals.

### Sampled frame cost

JFP5.13.3: retain the [predeclared five-second gates](#matched-frame-cost).
First pair rejects +29, +44, +154 s on list size; reverse rejects +94,
+99 s on background load. **63/68** bins retained. Within each bin,
multiply measured window-thread CPU ms per Display increment by the
module's fraction of **all** thread IP samples, including unmapped
samples in the denominator. The estimates are self time, not stacks
or inclusive call timings. Table uses arithmetic means over bins;
last column is the median paired change in total thread cost.

| Order | Bins | Retail ms | Fixed ms | Retail Core | Fixed Core | Core Δ ms | CPU Δ % |
|---|---:|---:|---:|---:|---:|---:|---:|
| a → l | 31 | 25.349 | 26.331 | 6.061 | 7.051 | 0.990 | 3.93 |
| p → b | 32 | 25.297 | 26.019 | 6.011 | 6.923 | 0.912 | 2.70 |

Both total CPU and Core estimates increased in every retained bin.
Median paired CPU change **+3.19%**. The largest positive module
delta was Core: mean **+0.950 ms** versus **+0.850 ms** net, as some
other buckets decreased. KernelStandard added 0.096 ms, RenderOpenGL
0.045 and RenderSystem 0.041. A [same-input bounds test](../Render3DCore.md#jfp513-bounds-cost)
isolates a real local cost without assigning all of Core's excess to
one method. No identified output mismatch or exact per-call counts.

### Subsecond decision

JFP5.13.4–5: without added ETW, the same gates retained only 12/34
bins (list size or background load excluded the rest). The median
paired cost change remained positive (+4.41%). Keep separate. Six
verified 0/0 exits, no new dump, hang or exception, no observer
session left. Restored 23 mutable files including the incoming daemon,
seven fixed hashes, 40,691 profile entries and eight Builtin archives.
No D066/67 recurrence or closure. Keep D063 open for the historical
extremes and the cause of the two cadence regimes. D068 is localized
to a sampled module, not a proven functional defect. An isolated
Core code-generation change with strict floating-point comparisons
and a same-scene repeat would test how much is recoverable. Hold JFP6.

## Bounds replay

JFP5.14.4, private `jfp514-8owb1woy`. Repeat the [subsecond protocol](#subsecond-controls)
with the same [five-second gates](#matched-frame-cost) and 178 s ETW
observer. No W/S. Stock daemon `7b066f745b65`, corrected TNI and
identical starting profile. Before `o/q/u` = `jfp510-kpi0yy68`
Core `2d5aa2ff3b3b`, after `n/p/s/t` = [optimized Core](../Render3DCore.md#jfp514-bounds-rotation)
`30a3a4bc148f`. The other 18 DLLs are byte-identical between local
graphs, including DebugInterface. Use the new ViewPort Update `87460`
and traversal counter `f1c80` only on the matching Core. `r` is the
separate full retail graph. Verify zero speed and odometer at all six
checkpoints through +190 s; maximum paired image error 0.486/255.

Rows in launch order. Changes are after versus the named baseline
regardless of order. CPU, cycle and list changes are medians of
paired ratios. Core is the mean change in [sampled self time](#sampled-frame-cost)
per internal frame, not the time of one function.

| Order | Bins | CPU % | Cycles % | List % | Core Δ ms |
|---|---:|---:|---:|---:|---:|
| s514o → s514n | 32 | -1.12 | -1.06 | 0.28 | -0.338 |
| s514p → s514q | 6 | -0.77 | -1.08 | 1.01 | -0.206 |
| s514r → s514s (retail baseline) | 34 | 2.11 | 2.36 | 0.00 | 0.622 |
| s514t → s514u | 33 | -1.47 | -1.62 | -1.22 | -0.463 |

First pair excluded +124 s for coverage and +144 s for load. The
first reverse pair retained only early bins: at +94 s list medians
were 1,080.5 vs 1,034. Keep that pair and repeat the reverse order
once, with no change to the 3% threshold. Only +29 s failed the repeat.

Across the three local pairs **71/102** bins matched. Thread CPU fell
in 66, median **−1.38%**, cycles −1.33%, Display rate +1.35% and PM
event rate +1.20%. Mean thread and Core changes were −0.358 and
−0.385 ms. A 1% list tolerance retained 33 bins with −1.23% CPU.
Bins share launches. This measures the Core replacement, not a call
count or the isolated speedup multiplied by a guessed number of calls.

### Bounds replay decision

JFP5.14.5: the direct retail pair still used **+2.11%** window-thread
CPU per frame on the optimized graph. Core was the largest positive
sampled difference. Do not subtract medians from different series or
mark D068 fixed. All 15 PM intervals ≥100 ms had no Display increment
between interior samples; maximum 159.410 ms. No historical extreme
replay or new D063 explanation. The two failed diagnostic cases remain
unresolved; this series did not exercise the pre-D064/65 DLL.

Eight verified 0/0 exits and eight traces with zero reported loss.
No new dump, hang or exception, no observer sessions left. Restored
23 mutable files including the incoming daemon, seven fixed hashes,
40,691 profile entries and eight Builtin archives. Hold JFP6.

## Residual Core samples

JFP5.15.1: reprocess the [direct retail comparison](#bounds-replay)
`s514r/s` (34 matched bins). Use the loaded Core hashes and the
corresponding retail instructions or local map **and** instructions.
Assign each sampled IP once, only to a decoded instruction in the
selected bodies. Keep folded and shared code separate. Same
[window-thread estimator](#sampled-frame-cost); mean ms per Display
increment, not inclusive costs or call counts. Positive bins count
strictly higher local estimates.

| Instruction group | Retail | Local | Local − retail | Positive bins |
|---|---:|---:|---:|---:|
| Descendant marking | 0.88578 | 0.50408 | -0.38170 | 0 |
| Shared +4c getter | 0.00000 | 0.62893 | 0.62893 | 34 |
| AABB six planes | 0.39577 | 0.61511 | 0.21934 | 34 |
| Child AABB merge | 0.17075 | 0.07515 | -0.09560 | 0 |
| AABB recalculation | 0.03277 | 0.04306 | 0.01030 | 26 |
| OBB local to global and matrix build | 0.01417 | 0.06717 | 0.05300 | 34 |
| OBB transform and local lambda | 0.01765 | 0.07700 | 0.05934 | 34 |
| Global orientation | 0.02851 | 0.08623 | 0.05772 | 34 |
| Global position | 0.00420 | 0.01306 | 0.00886 | 28 |
| Quaternion multiply helper | 0.07820 | 0.08561 | 0.00742 | 21 |
| Shared scalar helpers | 0.00000 | 0.42849 | 0.42849 | 34 |
| Particle cull and model-view math | 3.06450 | 2.82236 | -0.24214 | 1 |
| Position/orientation setters and rotation | 0.24886 | 0.11166 | -0.13720 | 0 |
| Both AABB visibility wrappers | 0.05511 | 0.08018 | 0.02507 | 28 |
| Other Core | 1.08407 | 1.06406 | -0.02001 | 16 |
| All Core | 6.08035 | 6.70217 | 0.62182 | 34 |

Zero samples at a separate helper do not mean zero equivalent work.
Retail reads fields and performs much of the arithmetic in callers.
Local `270b0` folds both Particle volume getters and ViewPort clear
mode. Most of its samples land on `270b7` (return). Neither an IP
there nor the hot `629a` in the plane loop identifies the latency
of one instruction. Do not assign the whole getter cost to recursion.

Sensitivity check: cross the three available traced retail runs
`s513a/b`, `s514r` with the four optimized `s514n/p/s/t`, using the
same camera and [window gates](#matched-frame-cost). Each pairing
retained 31–34 bins. Across all 12 pairings the mean Core excess
was 0.536–0.697 ms and the six-plane excess 0.164–0.219 ms. These
are **seven reused launches**, not 12 new trials. The plane loop
was higher in every retained comparison. See the [isolated controls](../Render3DCore.md#jfp515-residual-cost)
before interpreting shared addresses. No game launch or system change.
