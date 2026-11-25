# Vortex Rikers "Unwalkable Floor" Investigation

Branch: `investigate-walkable-geometry` (from `origin/master`, no VR-branch changes).
Date: 2026-08-06.

## Report

User reported a spot in Vortex Rikers (Unreal Gold's first level, `Vortex2.unr`) where a
piece of floor geometry that looks walkable blocks the player from proceeding, even
though nothing about it visually suggests a wall.

## Method

Since there's no unit test suite for this (per `CLAUDE.md`), diagnosed via temporary,
since-reverted debug probes (`fprintf`-to-file, not `LogMessage` — see
`Docs/Building.md`/prior debug notes on why) added at four points, then removed once the
root cause was confirmed:

1. `UActor::TickWalking` (`SurrealEngine/Packages/Engine/Actors/UActor_PhysWalking.cpp`)
   — periodic heartbeat of the player's location/rotation/velocity, plus a log line on
   every blocked `TryMove` (fraction < 1) including the hit normal and, critically,
   `hit.Actor`'s class/instance name when the hit was against an actor rather than world
   geometry.
2. `UActor::TryStepToGround` (`SurrealEngine/Packages/Engine/Actors/UActor_Phys.cpp`) —
   logged the floor-slope walkability check (`Normal.z < 0.7071f`) to rule in/out a
   floor-normal bug.
3. `TraceAABBModel::Trace`/`SweepCursor` (`SurrealEngine/Collision/BottomLevel/TraceAABBModel.{h,cpp}`)
   — added a `WasBevelHit()` flag to distinguish a real BSP hull-plane hit from a
   synthetic "bevel plane" (an edge/corner artifact of the AABB-vs-hull sweep — see
   `SweepCursor::ClipBevel`), plus a dump of the leaf's hull planes, to check whether the
   wall-like normal was a genuine polygon or a sweep artifact.
4. Once `hit.Actor` came back non-null (`BlockAll7`/`BlockAll8`), extended the blocked-log
   to print the blocking actor's `Location`/`CollisionHeight`/`CollisionRadius`/`Rotation`.

Two in-game repro runs (user walked to the stuck spot, waited, quit) were captured this
way, then a third after adding the actor-identity probe, then a fourth after adding the
blocker-geometry probe.

## Findings

- The obstruction is **not** BSP world geometry. Every blocked move at the reported spot
  had `hit.Actor` set to a `BlockAll` instance (`BlockAll7` at one nearby position,
  `BlockAll8` at the final stuck position).
- `BlockAll` is a stock UE1 `Keypoint`-derived class
  (`Unreal Gold/Engine/Classes/BlockAll.uc`, decompiled via SurrealDebugger's
  `export scripts Engine`) whose only `defaultproperties` are the block/collide flags:
  ```
  class BlockAll extends Keypoint;
  defaultproperties
  {
      bCollideActors=True
      bBlockActors=True
      bBlockPlayers=True
  }
  ```
  It does not set `CollisionRadius`/`CollisionHeight` itself, and its parent `Keypoint`
  sets them to a tiny `10`/`10` (a marker-sized cylinder, per `Keypoint.uc`).
- The actual runtime instances at the stuck spot measured **`CollisionRadius=200`,
  `CollisionHeight=32`** — nowhere near the class default of 10/10. Since nothing in the
  `BlockAll → Keypoint → Actor` class chain produces that size, it can only be an
  explicit per-instance property override baked into `Vortex2.unr`'s actor data by the
  original (1998) Unreal Gold level designers.
- Player location at the two stuck points: `(-1196.4, -375.9, 255.0)` and
  `(-1178.9, -340.2, 255.0)` (two slightly different approach angles across separate
  test runs). Blocker centers: `(-1135.2, -458.5, 199.0)` and `(-992.6, -452.8, 193.1)`
  respectively — the player was well inside the blocker's 200-unit radius footprint in
  both cases, not grazing an edge.

## Verdict (revised)

**Originally written off as intentional level design — that was wrong.** The user
confirmed against the original 1998 Unreal engine, same map file: the spot is walkable
there, the `BlockAll` sits flush with the floor and the player steps over it with no
obstruction. So this is a genuine SurrealEngine bug, not faithful reproduction of
original level design.

Root cause: `TraceTester::RayCylinderTrace`
(`SurrealEngine/Collision/TopLevel/TraceTest.cpp`) solves a quadratic for where a ray
crosses a cylinder's curved side. All actor collision cylinders share the world Z axis.
When the traced ray is itself exactly vertical (as it always is for the step-up/step-down
probes in `UActor::TickWalking`, `UActor_PhysWalking.cpp:104,112,117`), the dot product of
ray direction and cylinder axis is `±1`, which forces the quadratic's `a` and `b`
coefficients to exactly `0`. `GetQuadraticRoots` then takes its "near-zero discriminant"
branch and reports a bogus double root at `t≈0`, discarding `c` — the one term that
actually encodes horizontal distance from the axis. The function goes on to correctly
compute the real clearance distance to the actor's top cap, but a stale comparison against
the bogus `t≈0` root throws that answer away and returns 0 instead. Net effect: any purely
vertical trace against a nearby actor reports "blocked immediately," regardless of the
actor's actual height — so the step-up-and-retry algorithm can never step over *any*
actor-based obstacle, no matter how short. This was invisible for genuinely tall
obstacles (bug-free code would also report "can't clear it in one step" for those) and
only became obvious here because `BlockAll`'s `CollisionHeight=32` is trivially clearable
by `MaxStepHeight` in the original engine.

**Fix applied** (`SurrealEngine/Collision/TopLevel/TraceTest.cpp`):

- First attempt was wrong: made `GetQuadraticRoots` report zero roots for `a≈0`, intending
  the caller to fall through to its existing end-cap-only path (`validRoots == 0` branch).
  It doesn't — `RayCylinderTrace` has an *earlier*, unconditional
  `if (numRoots == 0) return tmax;` gate that the `validRoots == 0` logic sits behind, so
  every purely-vertical trace against an actor started reporting "no hit" outright. That's
  what let the player fall straight through elsewhere on a manual test pass — a regression
  from the first fix, not a separate pre-existing bug. Also, even the pre-existing
  `validRoots == 0` end-cap logic itself doesn't handle a ray whose origin starts already
  vertically *embedded* inside the target cylinder (only `caDotRl <= 0` or `>= ch`, i.e.
  origin above or below it) — exactly the case a step-up trace hits standing on a
  flush-with-floor actor, so routing there wouldn't have been enough even if reachable.
- Real fix: handle `a≈0` directly in `RayCylinderTrace`, before the quadratic is ever
  solved, instead of routing through `GetQuadraticRoots`. Check `c` (horizontal
  distance-from-axis vs. radius) to rule out a miss, then trace both end-cap discs
  (`RayCircleTrace` against top and bottom) and take the nearer valid forward hit — this
  covers the embedded-origin case too, since `RayPlaneTrace`'s `hd >= 0` check naturally
  keeps only the cap the ray is actually moving toward.
- Also fixed an unrelated operator-precedence bug in `GetQuadraticRoots`'s genuine
  near-tangent branch (`-(b / 2.0 * a)` computed `-a·b/2` instead of the quadratic
  double-root formula `-b/(2a)`), which would have given wrong distances for real
  near-tangent grazing hits (rare, unrelated to this map spot, fixed while in the
  function).

Rebuilt and redeployed to `build/Unreal Gold/System/`; awaiting a fresh manual retest.

## Loose thread for later, if revisited

While instrumenting `TraceAABBModel`, confirmed (but didn't need, since it wasn't the
cause here) that the AABB-vs-BSP-hull sweep can produce a **synthetic "bevel plane" hit
normal** at hull edges/corners (`SweepCursor::ClipBevel`,
`SurrealEngine/Collision/BottomLevel/TraceAABBModel.h`) that does not correspond to any
real polygon. When the bevel axis is Z, the resulting normal has `Normal.z == 0.0`
*by construction* (it's `cross(bevelDirection, linedir)` with `bevelDirection=(0,0,1)`,
which is always perpendicular to Z). This is architecturally sound (matches the
Quake-style hull-clip technique the comment in `TraceAABBModel.cpp` describes) but is a
plausible root cause for any *future* "player stuck against a diagonal wall with a
suspiciously exact zero Z-normal" report that turns out **not** to trace back to an
actor like this one. Worth checking `hit.Actor == nullptr` and `WasBevelHit()`-style
instrumentation early in any such investigation, before assuming intentional level
design.

## How to reproduce the probes if needed again

1. Add a tiny `fprintf`-based logger (own header, e.g. `WalkProbe.h`, `#include`d where
   needed) — see [[debug_runtime_workflow]] memory for why `LogMessage()` doesn't work
   for this (it only flushes to disk on a clean `Engine::Run` exit and isn't visible
   during play).
2. Gate probes to the player (`UObject::TryCast<UPlayerPawn>(this)`) to avoid flooding
   the log with every other pawn's movement.
3. Have the user reproduce interactively (walk to the spot, pause, quit normally) — this
   investigation has no headless/bot equivalent since it requires human navigation intent.
4. Revert probes and rebuild a clean binary before finishing; redeploy to
   `build/Unreal Gold/System/` (see `build_copy_binary` memory).
