# Trainz 2012 / Jet, build 61388

- Reply in Russian. Keep source, comments and project documentation in English.
- Start with Git status, the latest relevant entries in [MODLOG](MODLOG.md), the module notes
  and [PORT_PLAN](PORT_PLAN.md). Previous chat summaries and local build directories can be stale.
- Prefer the smallest complete change. Reuse existing types and helpers. Delegate independent
  work with disjoint file scopes when useful; review and test the combined result.

## Code and evidence

- Win32 Release is the reference configuration; x64 is the eventual target. Check declarations,
  overrides and callers before editing. Use [clangd](README.md#win32-c-navigation) and text search.
  For binary-dependent behavior inspect the matching original instructions first. Close REA targets
  after use and keep evidence in ignored local storage.
- Preserve calling conventions, layouts, virtual slot order, ownership, side effects and floating
  point precision. Do not silently replace x87 intermediates, relax tests, add stubs or restore
  calls into the original module. Document intentional departures and outstanding uncertainty.
- After the last edit build and test affected targets and direct callers, not the entire project.
  Use the isolated differential fixture with fresh binaries. For standalone modules check exports,
  forbidden original imports, thunks, vtables and a run without the renamed original. See the
  [dispatch audit](PORT_PLAN.md#win32-abi-audit-before-further-cutover). Report known failures
  separately from new regressions; export counts are not behavioral coverage.

## Game and Git safety

- Never modify the installed game or real profiles. Only launch the isolated
  `.scratch/game61388/game` copy, following the [runbook](notes/agents/cutover.md#repeatable-game-checks).
  Wait for Trainz and TADDaemon to exit before swapping DLLs. Never save test sessions or routes.
  Long loads are normal. Do not seize focus, capture the desktop or send input to an unverified
  window. Leave the Moscow train stationary; test driving on Elevated Railroad.
- Preserve user changes and staging. When a commit is requested, use small verified commits
  with explicit path lists; never stage the whole tree or push without authorization. Keep game
  files, extracted shader text, analysis output, dumps, captures and build artifacts out of Git.
