# Session Transcript: BlockAll Step-Over Collision Bug

Branch: `investigate-walkable-geometry` (from `origin/master`).
Status as of this writing: **fix implemented, rebuilt, redeployed — awaiting a fresh manual
retest.**

## How we got here

1. Asked to find "the branch where we were investigating collision issues" from an earlier
   session. Found `investigate-walkable-geometry` — its own commits are already fully
   merged into `origin/master` (0 commits ahead), but the investigation notes were never
   committed, just sitting untracked in the working tree as
   `Docs/Vortex-Rikers-Walkability-Investigation.md`. Switched to that branch; the untracked
   doc came along (untracked files aren't tied to a branch).
2. That doc's original verdict (written in an earlier session) was **"not a bug — an
   intentionally oversized `BlockAll` actor from the original 1998 level data."** The user
   then reported they'd checked the *same map* in the original Unreal engine and could walk
   right over that spot — so the original verdict was wrong, and something in SurrealEngine's
   handling of `BlockAll`/actor collision is broken. Asked to re-investigate.
3. Re-investigation (see full writeup in `Docs/Vortex-Rikers-Walkability-Investigation.md`)
   found the real root cause in `TraceTester::RayCylinderTrace`
   (`SurrealEngine/Collision/TopLevel/TraceTest.cpp`): purely-vertical traces (used by the
   walking step-up/step-down algorithm in `UActor::TickWalking`,
   `UActor_PhysWalking.cpp:104,112,117`) against a Z-axis-aligned actor cylinder degenerate
   the quadratic solve (`a` and `b` coefficients become exactly `0`), producing a bogus
   `t≈0` root that gets treated as "blocked immediately," discarding the real (correctly
   computed but then thrown away) clearance distance. This silently breaks stepping over
   *any* short actor-based obstacle, not just this one `BlockAll` — it was only visible here
   because `BlockAll`'s `CollisionHeight=32` in this map is trivially clearable by
   `MaxStepHeight`, while for genuinely tall obstacles the bug is unobservable (both
   buggy and correct code report "can't clear it in one step").
4. **First fix attempt was wrong** and caused a regression: made `GetQuadraticRoots` report
   "0 roots" for the degenerate case, intending the caller to fall through to its existing
   end-cap-only handling. It doesn't — `RayCylinderTrace` has an *earlier* unconditional
   `if (numRoots == 0) return tmax;` gate in front of that logic, so the fix made every
   purely-vertical actor trace report "no collision at all." Deployed and manually tested by
   the user: confirmed better (could walk over the original spot) but **regressed** — fell
   through geometry elsewhere, height handling "not 100% correct."
5. **Corrected fix**: handle the degenerate `a≈0` (ray parallel to cylinder axis) case
   directly inside `RayCylinderTrace`, before any quadratic solving — check horizontal
   distance vs. radius via `c`, then trace both end-cap discs (`RayCircleTrace`) and take the
   nearer valid forward hit. This also covers a case the *original* (pre-bug) code never
   handled either: a ray whose origin starts already vertically embedded inside the target
   cylinder (only `caDotRl <= 0` or `>= ch` were handled before — i.e., origin already above
   or below the cylinder, not inside it). Also fixed an unrelated operator-precedence bug in
   `GetQuadraticRoots`'s genuine near-tangent branch (`-(b / 2.0 * a)` should be
   `-b/(2.0*a)`).
6. Rebuilt, redeployed to `build/Unreal Gold/System/SurrealEngine` (checksums verified
   matching). **Not yet retested by the user** — this is the next step when resuming.

## Current code state

`SurrealEngine/Collision/TopLevel/TraceTest.cpp` has uncommitted changes (not committed
per project convention — only commit when explicitly asked):
- `GetQuadraticRoots()`: only the operator-precedence fix (`-b / (2.0 * a)` instead of
  `-(b / 2.0 * a)`) in the near-zero-discriminant branch. No longer touches the `a≈0` case
  (that was the reverted first attempt).
- `RayCylinderTrace()`: new early-exit block right after computing `a`/`b`/`c`, handling
  `std::abs(a) <= FLT_EPSILON` (ray parallel to cylinder axis) directly instead of going
  through `GetQuadraticRoots` at all.

## Next steps when resuming

1. User manually retests: the original stuck spot near
   `(-1196.4, -375.9, 255.0)` / `(-1178.9, -340.2, 255.0)` in `Vortex2.unr` (Unreal Gold),
   blocker instances `BlockAll7`/`BlockAll8`, plus general walking/falling around other
   actors nearby (the bug affected *all* vertical actor-collision traces, so worth checking
   broadly, not just this one spot).
2. If good: consider whether to commit (user has not asked for this yet — per
   `CLAUDE.md`, never commit without being explicitly asked). Small, concise commit(s),
   no bug IDs/cryptic numbers in the message.
3. If still broken: re-read `Docs/Vortex-Rikers-Walkability-Investigation.md`'s "Fix
   applied" section (kept up to date across both attempts) and this transcript before
   re-diagnosing — don't repeat the two approaches already tried and ruled out.
4. Also still open, lower priority, noted during the original investigation but not
   addressed: `UActor_PhysWalking.cpp:136-140` has a bare `// TODO: We hit a non-movable
   actor` — unlike the BSP-wall case just below it, there's no wall-sliding fallback when
   blocked by a non-pushable actor that genuinely can't be stepped over (e.g. a real
   wall-height blocker). Worth revisiting once the primary bug is confirmed fixed.

## Related docs / memory

- `Docs/Vortex-Rikers-Walkability-Investigation.md` — the technical investigation writeup,
  updated in place across both fix attempts.
- Memory `vortex_rikers_walkability_investigation.md` is now **stale** (still says "not a
  bug") — should be corrected/superseded once this is confirmed fixed and the session
  wraps up.
