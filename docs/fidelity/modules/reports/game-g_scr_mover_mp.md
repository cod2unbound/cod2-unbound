# game/g_scr_mover_mp module reconciliation

Updated 2026-11-04; baseline `b56d712`.

**29/29 reconciled: 25 equal, 4 fixed.** Mac 1.3 is the authority; Linux 1.3 was read only. The legacy source is unchanged.

All 12 script methods in the table match Mac. The Linux-only helpers are inlined on Mac.

## Corrections

**A `moveGravity` entity snapped when it finished.** Mac 0x1b908d keeps the evaluated position. Native
then overwrote it with the stale end position.

**A move issued while already moving took the wrong delta.** Mac takes the delta once before
re-evaluating at 0x1b963b. Native recomputed it from the evaluated position.

**An accelerating move rescaled its peak speed.** Mac stores the peak speed vector directly at 0x1b96ad.
Native rescaled it through the truncated duration.

**A negative total time was accepted.** Mac 0x1b8364 reports any value at or below zero. Native reported
only exact zero. This last fix was compiled and reviewed; no test covers it.

`tests/lp64/game/scr_mover.py` covers the first three. It fails on the previous commit and passes both
builds.

## Verification and limits

This module was reconciled in one batch with `g_scr_mover_mp`, `g_spawn_mp`, `g_trigger_mp`,
`g_svcmds_mp`, `g_team_mp`, `scr_const_mp` and `player_use_mp`. The local CI steps 02 to 12 passed on
this batch, and the source-based fixture step passed on a rerun after the last fix below. Both builds
compile. `check_legacy_guards.py` found source changes only in the configuration with the port on.

Both 2,000-frame replays agree with each other and move closer to the original Mac recording. Against the original, the differences in `viewangles`, `pm_flags` and `pm_time` fell from 1,228, 80 and 104 to zero, `velocity` fell from 1,313 to 1,257, and `origin` fell from 3,786 to 3,781. The first player difference stays at frame 102, a last-bit float in `velocity[1]`, and the first state difference stays at frame 116. The trace first differs from the previous commit at frame 648. Which fix moved these counts was not isolated.

One fresh local review checked every source hunk against the binary and spot-checked about 22 functions
marked equal. It found the item table error in `Player_UpdateCursorHints`, which the first comparison
had passed, so a single `equal` row can still hide a slip. It did not check `g_team_mp`, `scr_const_mp`,
`Reached_ScriptMover`, `InitScriptMover`, `ScriptEntCmd_RotateVelocity`, `AddIP`, `G_LoadStructs`,
`SP_worldspawn`, `Scr_GetEnt` or `Scr_GetEntArray`.

The supporting records are private.
