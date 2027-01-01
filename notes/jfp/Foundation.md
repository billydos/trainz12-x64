# JFP4.4 — Foundation and Extension

Win32 Release, `JFP_COHORT=jfp43b`. No DLL change: reuse the [audited graph](../Render3DCore.md#jfp43) after checking DLL and map hashes. Foundation `7bf2fd16a794`, Extension `d11fa58465d2`. `jfp_run.py` run `20270101T195934690151Z`: all 18 `diff_r3df_*` and `diff_r3de_*` probes passed, plus `graphics_plugins`. All 18 also passed with local RenderSystem and Render3DCore substituted together (`jfp4/foundation`). See [catalog](../../tools/jfp/graphics.tsv) for synthetic boundaries.

## Independent graphs

`python -B tools/jfp_core.py skin play haze volume` (`jfp4/run-sm8m60ul`): matching ordinary-name process pairs without renamed DLLs.

- [Playback](../../tools/jfp_play.cpp): generated KIN 1.02 via the database. Zero rate refused at offset 40, loader 5 and Animator 3. Eleven poses across pause, loop, seek and reverse; x87 selects sample 2 at frame 1. Events 3, 10, 3, 9, 11. `Remove` leaves the track attached until the next skeleton update releases the lock and drops refs 2 → 1.
- [Skin](../../tools/jfp_skin.cpp): two bones, rotation and independent scales, shared weights, separate cloned geometry. Frame 21 keeps X 4 after mutation, 22 refreshes to 8, two updates at zero give 10 then 4. Clone retains the last weight reference after source teardown. Software only. `volume` repeats ObjectLOD; projectors separately matched 10,913 trace bytes.
- [Haze](../../tools/jfp_haze.cpp): duplicate and wrapped keys, modifier detach at scroll 2.5, last texture reference and zero final manager delta. D038: retail `6bcc → 6cf5` leaves the result untouched; `533e` and `53e1` consume an unwritten temporary. Check a fingerprinted helper on initialized storage (91, -92), with positive control (6, 4), against local **public** setters. No retail public empty call. Decal clipping, draw order and depth restoration used a recorder; no claim about Elevated loading Extension.

## Paired and guarded branches

[Decisions D033–42](../../tools/jfp/differences.tsv) retain existing guards, not newly corrected engine behavior. Only run hazardous inputs on the protected side.

- D033/40: FlyThrough `39a9` reuses -1 after the current update; `39ba` is signed. Check -2, INT_MIN, past end and invalid current locally. Shallow copies have different arrays but identical paths; clear copies before destruction. 136 samples, 2,481 checks.
- D034/35/41: `248f0` selects offsets 38/3c hex for four weights in a 38-byte hex store. Local row zero is independent of two weights in both colors. Missing built-ins would clear the result at `2486d` and dereference it at `24875`; local rejects then retries successfully. VolumeMesh still needs valid shader pointers to find its registers. Never repeat flush on live fixed entries: `24650` releases without clearing. Shadow pass 672 checks, volume geometry 14,881; scene uses a 48-frame visibility cache and captured draws, not GPU pixels.
- D039: copy `24f60` calls `274f0` twice for index storage but takes neither counter. Both stay at two before and after copy and after explicitly compensated destruction. Final singleton and pool cleared. No independent hardware copy claim.
- D036: `1c53f` constructs the ownerless resource and `1c58d` locks without retaining it. Only local runs this overload (four tiles, player refs 1 → 5 → 1). Borrowed player playback matched 1,958 values, texture side 861. No codec loaded.
- D037/42: `108da..10912` bounds by float count, `1091a..10974` reads pairs. Local rejects indices 4 and 7 for eight floats and rolls back all chunks and vertices. Populated copy (`6bd0`, destructor `d610`) shares owned allocations; static evidence, no double teardown.
