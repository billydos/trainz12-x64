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
Do not replay that unsafe mixed graph. Reopen on a matching failure with
known buffer producer, pointer lifetime and both loaded-image manifests.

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
matches; no in-game callback hook or change to the repeat algorithm.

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
Keep D063 open for a repeated, frame-aligned trace separating streaming,
driver waits and callback time. No single-DLL attribution or FPS guarantee.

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

**Decision:** integration exercised, not an unrestricted parity pass.
No confirmed new reconstruction error. Retain the old D059 failure and
unmeasured D060 callbacks; D061 is shared. D062 is a measured footprint
increase with unknown ownership. D063 has variable frame tails and
insufficient evidence for a cause. Do not sign off memory or performance
parity or automatically advance to JFP6.
