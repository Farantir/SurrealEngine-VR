# Unreal Gold UnrealScript vs. engine implementation audit

A targeted audit comparing Unreal Gold v226's actual UnrealScript (decompiled straight out of the
game's own packages) against SurrealEngine's C++ implementation: native function completeness,
default-property correctness, and native-triggered script-event dispatch. Multiplayer/network/replication
gaps are excluded throughout (already tracked as missing by design, per `Docs/Status.md`), as are Deus
Ex-only and UT-only natives that Unreal Gold's own packages never register.

Run date: 2026-07-30. Only genuinely missing or faulty implementations are listed — see the "Scope and
method" section for what was checked and found clean.

**Repo-reorganization note (2026-08-02):** the engine source moved from a flat `SurrealEngine/UObject/`
layout into `SurrealEngine/Packages/<Package>/...` between this audit's run date and the follow-up work
below (e.g. `UActor.cpp`'s `Pawn`-specific logic is now `SurrealEngine/Packages/Engine/Actors/Pawn/UPawn.cpp`).
File:line citations below that predate 2026-08-02 point at the old layout; treat the class/function names
as authoritative and re-locate them if a cited path 404s.

## Scope and method

Unreal Gold's script packages (`Core`, `Engine`, `UnrealShare`, `Fire`, `UWindow`, `UMenu`, `UPak`) were
decompiled via `SurrealDebugger`'s `export scripts <Package>` commandlet and read directly, then
cross-referenced against the C++ under `SurrealEngine/Native/` and `SurrealEngine/UObject/`.

**Native function *registration* was already exhaustively audited** (index-by-index diff of every
`native(N)` declaration against every `RegisterVMNativeFunc_*` call site, findings folded into
[`Bugtracker.md`](../Bugtracker.md) RP-2 and [`Docs/NonVR-Bugs-Open.md`](NonVR-Bugs-Open.md)) — that work
is not repeated here. Its headline still holds as of this audit: Gold's native table is ~complete, with
one still-open registration bug (**BUG-070**, `Object.>`/`Greater_StrStr` registered at the wrong index)
and five stubbed handlers (`Commandlet.Main`, `InternetLink.ParseURL`/`Validate` — network,
`Object.ResetConfig`, `Object.SaveConfig` partial-227k-only). This audit instead covers three things that
registration diff didn't: **behavioral correctness** of natives that *are* registered and reachable,
**default-property correctness** (does C++ read the property system or a hardcoded substitute), and
**event-dispatch correctness** (does native code invoke the right script event, on the right object, with
the right argument, at the right time).

Cross-checked throughout against `Docs/Status.md`, `Docs/NonVR-Bugs-Open.md`,
`Docs/NonVR-Bugs-Fixed-Unmerged.md`, and `Docs/AI-Investigation.md` so nothing here duplicates an
already-tracked bug; where a finding is closely related to an existing entry, that's called out
in-line.

Classes with real native-function surface in Gold's own packages (everything else — `UnrealShare`,
`Fire`, `UWindow`, `UMenu` — declares no native/intrinsic functions of its own for this game; see
"Also checked, no issues found" below): `Object`, `Locale`, `Actor`, `Canvas`, `Console`, `GameInfo`,
`LevelInfo`, `NavigationPoint`, `Pawn`, `PlayerPawn`, `ScriptedTexture`, `StatLog`/`StatLogFile`,
`WarpZoneInfo`, `ZoneInfo`, plus `UPak`'s `PathNodeIterator`/`PawnPathNodeIterator`.

---

## Confirmed bugs

### 1. `Pawn.FootZoneChange`/`Pawn.HeadZoneChange` are dispatched on the wrong object and never run

**Status (2026-08-02): Fixed**, on the `bugfixes` branch — both call sites now dispatch
`CallEvent(this, EventName::FootZoneChange/HeadZoneChange, {ExpressionValue::ObjectValue(newRegion.Zone)})`
in `UPawn::UpdateActorZone` (`SurrealEngine/Packages/Engine/Actors/Pawn/UPawn.cpp`, the file this logic
moved to since the audit was run — see the repo-reorganization note below). User-tested and confirmed
working.

- **Should happen:** `Pawn.FootZoneChange(ZoneInfo newFootZone)` and `Pawn.HeadZoneChange(ZoneInfo
  newHeadZone)` (`Engine/Classes/Pawn.uc:1414`, `:1471`) are declared only on `Pawn`, meant to be called
  *on the Pawn* with the *new* zone as the argument. `HeadZoneChange` drives drowning-surface behavior
  (`bDrowning = false`, `Gasp()` sound, `Inventory.ReduceDamage(0,'Breathe'/'Drowned',...)`, resetting
  `PainTime`); `FootZoneChange` drives water entry/exit splash sound/effects (`EntrySound`/`ExitSound`,
  `EntryActor`/`ExitActor`).
- **Actually happens:** `UPawn::UpdateActorZone` (`SurrealEngine/UObject/UActor.cpp:3919,3935`) calls
  `CallEvent(oldfootregion.Zone, EventName::FootZoneChange, {this})` and
  `CallEvent(oldheadregion.Zone, EventName::HeadZoneChange, {this})` — dispatched *on the ZoneInfo*, with
  the *Pawn* as the argument. That's backwards on both axes from the script signature. `ZoneInfo` never
  declares either event, so `FindEventFunction` (`SurrealEngine/VM/ScriptCall.cpp:100-130`) always fails
  to resolve a handler — these are the only call sites for these two events anywhere in the engine, so
  `Pawn.FootZoneChange`/`Pawn.HeadZoneChange` never run, for any pawn, ever.
- **Consequence:** drowning *damage* still works (`PainTimer` is dispatched correctly and independently,
  `UActor.cpp:4050`, and re-polls the live water-zone state each tick). What's lost: no water
  entry/exit splash sound/effect, no gasp/exhale sound on resurfacing, `bDrowning` is set `true`
  (`UnrealShare/Classes/Bots.uc:512`) but never reset `false`, and carried items never get the
  zone-transition `ReduceDamage` notification.
- **Fix shape:** swap to `CallEvent(this, EventName::FootZoneChange, {ExpressionValue::ObjectValue(newfootregion.Zone)})`
  (and the equivalent for `HeadZoneChange`/`newheadregion.Zone`) — dispatch on the Pawn, pass the new
  zone.

### 2. `Actor.Buoyancy` is declared and readable but never consulted — `TickSwimming` has no gravity/buoyancy term

- **Script:** `Engine/Classes/Actor.uc:363` — `var(Movement) float Buoyancy; // Water buoyancy.` Property
  binding is correct and name-resolved (`SurrealEngine/UObject/PropertyOffsets.cpp:300`,
  `SurrealEngine/UObject/UActor.h:611`).
- **Engine:** `Buoyancy()` is never called anywhere in `SurrealEngine/UObject/UActor.cpp` or any
  `Native/*.cpp` (exhaustive grep). `UActor::TickSwimming` (`UActor.cpp:820-938`) computes fluid
  friction and caps speed at `WaterSpeed()`, but applies **no vertical gravity/buoyancy term at all** —
  contrast `TickFalling`/`TickFlying`, both of which apply `ZoneGravity()`. Line 875 has a dead,
  commented-out gravity line, suggesting this was started and abandoned rather than never considered.
- **Consequence:** a swimming pawn's vertical velocity is governed purely by input acceleration and
  friction decay — it never sinks or rises toward a `Buoyancy`-determined equilibrium the way UE1
  swimming should. Distinct from the already-fixed BUG-025 (`isMoving` `&&`/`||` bug) and from BUG-021
  (semisolid brushes).

### 3. `PathNodeIterator` (UPak) is an almost-total native stub, and one shipped Unreal Gold monster depends on it

`UPak/Classes/PathNodeIterator.uc`'s seven `intrinsic` functions are implemented in
`SurrealEngine/UObject/UActor.cpp:4620-4674` as:

| Function | file:line | Status |
| --- | --- | --- |
| `BuildPath` | `UActor.cpp:4620` | Stub — logs unimplemented, sets `NodeIndex=0`, never populates `NodePath`/`NodeCount`/`NodeCost`/`NodeStart` |
| `GetFirst`/`GetPrevious`/`GetCurrent`/`GetNext`/`GetLast` | `UActor.cpp:4631-4667` | Stubs — each unconditionally `return nullptr`, with the correct-looking fix (indexing into `NodePath()`) already sketched in a comment but never wired up |
| `GetLastVisible` | `UActor.cpp:4670` | Stub — `nullptr`, no attempt sketched (needs a real line-of-sight scan back down the path) |
| `PawnPathNodeIterator.SetPawn` | `UActor.cpp:4676` | Correct, trivial property store — **not the bug** |

This class is not used by the engine's own pawn pathfinding at all — `FindPathToEndPoint`/
`FindPathToward`/`ActorReachable` (`UActor.cpp:3551-3840`) is a separate, working, from-scratch
Dijkstra-style search directly over `ULevel::ReachSpecs`, and standard bot/monster AI (e.g.
`SkaarjWarrior`, the subject of `Docs/AI-Investigation.md`) goes through that path exclusively. So this
stub has **zero effect on general bot AI**.

It does have one real, live, shipped consumer: `UPak/Classes/Predator.uc:PickDestination()` (line 908+)
calls `Spawn(class'PathNodeIterator')` → `BuildPath(Location, Home.Location)` →
`GetFirst()`/`GetCurrent()` to path the `Predator` monster back to its home spot. Because `BuildPath`
never populates anything and the accessors always return `None`, this always takes the "no path found"
branch, regardless of whether a real path exists — `Predator`'s home-seeking/patrol-return behavior is
permanently broken. `Predator` appears only in Unreal Gold's bonus `UPak` single-player maps:
`Crashsite.unr`, `DuskFalls.unr`, `Inter1.unr`, `SpireLand.unr`, `NagomiSun.unr`, `Nevec.unr`. This is
the concrete detail behind `Docs/Status.md`'s vague "Some UPak native functions are not implemented
yet."

(`NavigationPoint.describeSpec`, `PathNodeIterator.CheckUPak`, and `PawnPathNodeIterator.SetPawn` were
also audited — all either correct or genuinely dead code with no Gold script relying on them; see the
pathfinding scratch findings folded into this section. `describeSpec` in particular
(`SurrealEngine/Native/NNavigationPoint.cpp:13-32`) is a fully correct implementation, just unreferenced
by any shipped Gold class.)

### 4. `Object.ResetConfig` is a no-op, and Unreal Gold's own bot-setup menu calls it

- **Script:** `Core/Classes/Object.uc:297` — `native static final function ResetConfig();`. Called from
  `UMenu/Classes/UMenuBotSetupClient.uc:28`, inside `ResetBots()` (the bot-setup screen's "reset bots to
  defaults" action).
- **Engine:** `SurrealEngine/Native/NObject.cpp:1404-1406` — `LogUnimplemented("Object.ResetConfig")`,
  does nothing, but is registered so the call doesn't throw.
- **Consequence:** clicking "reset" on the single-player botmatch bot-setup screen respawns the
  `BotInfo` object but never resets its configuration. Already one of Gold's five stubbed natives from the
  registration diff (above); this adds the concrete detail that it's reachable from a real menu action in
  Gold, not just a theoretical gap.

## Confirmed no-ops / incomplete natives (no current Unreal Gold script reaches them)

These are real gaps, verified by reading the C++ implementation, but grepping all of Gold's decompiled
scripts (`Core`/`Engine`/`UnrealShare`/`Fire`/`UWindow`/`UMenu`/`UPak`) found no call site that
currently reaches them — listed for completeness/future correctness, not currently visible in-game.

- **`Canvas.DrawPortal`** (`Engine/Classes/Canvas.uc:53`, `native(480)`) — `SurrealEngine/Native/NCanvas.cpp:73-75`
  is a completely empty function body: reads no parameter, renders nothing. This is the
  recursive-camera-into-a-canvas-region feature (security cameras, live-mirror textures). No Gold script
  calls it.
- **`Canvas.DrawActor`/`DrawClippedActor`'s `WireFrame` parameter** (`Canvas.uc:48,52`) is threaded down
  to `VisibleMesh::DrawMesh` (`SurrealEngine/Render/VisibleMesh.cpp:9`) and then dropped — there is no
  wireframe render path anywhere in `SurrealEngine/RenderDevice/` (Vulkan or D3D11). Every Gold call site
  passes `WireFrame=false` today, so this is dead plumbing rather than an observed bug, but it would
  silently misbehave the moment any script requests `true`.
- **`Canvas.DrawTile`/`DrawTileClipped` discard `Canvas.Z`** — both read `SelfCanvas->Z()`
  (`SurrealEngine/Native/NCanvas.cpp:153,190`) but the render calls hardcode `Z=1.0f`
  (`NCanvas.cpp:176,215`) instead of using it. `Canvas.Z` toggles the screen-flash blend variant (1 vs.
  2); nothing in Gold's scripts ever sets it away from its `Reset()` default of `1.0`, so this happens to
  match today, but the code path to honor a non-default value doesn't exist.
- **`Canvas.DrawClippedActor`'s `ClearZ` clears the entire depth buffer**, not the caller's clip
  rectangle: `RenderSubsystem::DrawClippedActor` correctly scopes the *color* viewport to `X,Y,XB,YB`
  (`SurrealEngine/Render/RenderCanvas.cpp:251-282`), but `ClearZ()` itself
  (`SurrealEngine/RenderDevice/Vulkan/VulkanRenderDevice.cpp:786-798`,
  `SurrealEngine/RenderDevice/D3D11/D3D11RenderDevice.cpp:2292-2297`) always clears the full render
  target. Used by Gold's menu mesh previews (`UWindow/Classes/UWindowWindow.uc:1231-1245`,
  `UMenu/Classes/UMenuPlayerMeshClient.uc:88-90`); not confirmed as a visible glitch (previews are drawn
  to disjoint 2D rectangles, so painter's-order compositing likely hides it), but the clear-scope gap is
  real and could show wrong self-occlusion if two clipped-actor previews are drawn in the same frame
  (e.g. `UMenuWeaponPriorityMesh`'s per-row weapon icons).
- **`ScriptedTexture.ReplaceTexture`** (`ScriptedTexture.uc:24`, `native(475)`) —
  `SurrealEngine/UObject/UTexture.cpp:835-838` is a no-op with an existing code comment acknowledging it
  ("Nothing calls it in UT it seems"). No Gold class overrides `RenderTexture()`/calls `ReplaceTexture`
  — the whole dynamic-scripted-texture feature (animated computer screens) is unused by base Gold
  content.

## Low-priority / deprioritized

- **Telefragging is not implemented.** `UActor::Spawn` has its own acknowledgment of this
  (`SurrealEngine/UObject/UActor.cpp:84`: `// To do: we need to call EventName::EncroachingOn events
  here?`). `UActor::CheckLocation` (`UActor.cpp:154-182`, used by both `Spawn` and `SetLocation` — the
  latter is what `WarpZoneInfo.Warp`/`UnWarp` use) nudges an occupied destination to a nearby free cell,
  or fails the placement, instead of killing the occupant per `Pawn.EncroachingOn`/`EncroachedBy`
  (`Engine/Classes/Pawn.uc:637-664`). Real divergence from UE1, but telefragging is fundamentally a
  deathmatch spawn-collision mechanic; Gold's own scripts don't rely on it (`bNoTeleFrag`/`bWarping` are
  only ever read, never written, outside `WarpZoneInfo.uc`; no `Telefrag` string anywhere in Gold's
  script tree).
- **`Locale.GetDisplayLanguage`/`SetLanguage` have no C++ implementation** (only `GetLanguage` does, and
  it's bound to `Object`, not `Locale` — `SurrealEngine/Native/NObject.cpp:306`). `ULocale` isn't even
  registered as a native class. Not filed as an actionable gap: nothing in Gold's decompiled script tree
  references the `Locale` class at all.
- **`TimeDemo`'s native functions are unregistered for Gold** (`NTimeDemo::RegisterFunctions()` is only
  called under `IsDeusEx()`, `SurrealEngine/Package/PackageManager.cpp:893`). Borderline demo/benchmark
  tooling adjacent to the already-excluded networking gap (UE1 demos are recorded net streams) — noted,
  not filed as a priority finding.

## Tooling bug found while producing this audit (affects future decompiles, not gameplay)

**Status (2026-08-02): Fixed**, on the `bugfixes` branch. Root cause confirmed exactly as diagnosed
below. The fix adds a dedicated `Exporter::ExportClassDefaultProperties(UClass* cls, int tablevel)`
(`SurrealEngine/Editor/Export.cpp`) used only by `ExportClass`, instead of routing through the shared
`ExportObject`: it iterates `cls->Properties` directly (this already includes inherited properties —
`UStruct::Load` seeds a struct's `Properties` from `BaseStruct->Properties` before appending its own —
so no separate inheritance walk was needed) and diffs against `cls->BaseStruct`'s default object rather
than `obj->Class->BaseStruct` (the metaclass's unrelated base chain). `ExportObject` itself was left
unchanged since its existing `obj->Class`-based logic is correct for its other callers (real object
instances — actors, textures — where `obj->Class` legitimately is the class being exported).

Re-running `export scripts` against all seven audited Gold packages after the fix: 786 of 805 classes
now export a non-empty `defaultproperties` block (verified against `Engine`: `GroundSpeed=320`,
`WaterSpeed=200`, `ZoneGravity=(Z=-950.000000)`, etc. — plausible real UE1 values, not placeholders).
The remaining 19 empty blocks (`Player`, `Mutator`, `ScriptedTexture`, `TriggerMarker`, `ZoneTrigger`,
`MapList`, `LevelSummary`, and 13 others, all in `Engine`) were spot-checked and are legitimately empty —
minor/helper classes that add no property overrides beyond their parent, not a residual tooling bug.

Originally: **`SurrealDebugger`'s `export scripts` commandlet exports every class with an empty
`defaultproperties {}` block**, regardless of what defaults the class actually ships — confirmed across
804 of 805 exported Gold classes. Root cause: `Exporter::ExportClass`
(`SurrealEngine/Editor/Export.cpp:54-65`) builds the block from `cls->GetDefaultObject<UObject>()`,
which per its own code comment is "a horrible hack" that `static_cast`s the `UClass*` itself to
`UObject*` rather than returning a real default-object instance. `ExportObject` (`Export.cpp:18-50`)
then iterates `obj->Class->Properties` — the *metaclass*'s properties, not the class's own declared
properties — so it almost always finds nothing to print. This did **not** affect runtime correctness
(`PropertyDataBlock::Load`, the deserializer actually used when a class's defaults load from the
package at runtime, is a separate, untouched code path) — it only meant the decompiler's own
`defaultproperties` output couldn't be trusted, which limited how deep the property-correctness portion
of this audit could originally go (see below, now re-run with the fix).

## Property-correctness pass (re-run 2026-08-02 with the tooling fix above)

Two of the three items flagged as unconfirmed in the original pass could now be checked against real
shipped default values (the third, eye-height, turned out not to be a default-value question at all —
see "Also checked, no issues found" below):

- **Confirmed bug:** `UPawn::EAdjustJump` (now `SurrealEngine/Packages/Engine/Actors/Pawn/UPawn.cpp:359`)
  falls back to a hardcoded `vec3(0,0,-980)` when a pawn's foot region hasn't resolved to a zone yet.
  `ZoneInfo`'s real shipped default (`Engine/Classes/ZoneInfo.uc:197`, confirmed via the fixed exporter)
  is `ZoneGravity=(Z=-950.000000)` — a genuine 30-units/sec² mismatch, not just a suspicious-looking
  constant. Low severity/narrow: only affects AI jump-arc prediction in the single frame(s) before a
  pawn's `FootRegion` first resolves, but now a confirmed rather than suspected bug. Fix shape: use the
  same `-950.0f` `LevelInfo`/`ZoneInfo` default the rest of the engine implicitly relies on, or better,
  read it from the level's actual default `ZoneInfo` rather than hardcoding either constant.
- **`ZoneVelocity()`'s `* 25.0f` literal** (5 call sites, still present under their new
  `Packages/Engine/Actors/UActor_Phys*.cpp` paths) — not resolved by this pass. `ZoneVelocity`'s own
  shipped default is `(0,0,0)` (unset in every checked class), so there's no default-value ground truth
  to check the multiplier against; would need comparison against original UE1 engine source, not the
  decompiler.
  - `Actor.Buoyancy` re-checked at the same time: shipped default is `0.0` (unprinted, matches the
    `IsDefaultValue` default-suppression already understood pre-fix) — consistent with, not a new angle
    on, bug #2 above.

## Already tracked elsewhere — not re-filed here

- **BUG-070** (`Docs/NonVR-Bugs-Open.md`): `Object.>`/`Greater_StrStr` registered at the wrong native
  index (1186 instead of 116) — still open as of this audit, directly relevant to "compare script
  functions against their implementation" but already fully documented there and in `Bugtracker.md`.
- **BUG-060**: bot/ScriptedPawn AI gaps from stubbed natives (StatLog/WebRequest/cache/skel-anim) —
  already scoped in `Docs/NonVR-Bugs-Open.md`/`Bugtracker.md`; none of those are reachable in Gold
  specifically (Gold's own five-item stub list is the `Object.ResetConfig` etc. set covered above).
- **BUG-024**: movers too-easy-to-trigger — checked whether the `EncroachedBy`/crush-damage dispatch
  audited here (finding: correct, see "also checked" below) was a duplicate or related cause; it isn't
  — BUG-024 is specifically about `Touch` firing from step-up sub-moves, a different code path.

## Also checked, no issues found

- **`Pawn.BaseEyeHeight()`/`EyeHeight()` "mixing"** (re-investigated 2026-08-02, resolved as not a bug):
  the original pass only grepped C++ call sites and couldn't see that the real camera math lives in
  UnrealScript. `Engine.cpp:218-231` dispatches `CallEvent(viewport->Actor(), EventName::PlayerCalcView,
  ...)` every frame — the actual first-person camera position is computed entirely by
  `PlayerPawn.PlayerCalcView` (`PlayerPawn.uc:2590`), whose first-person branch does
  `CameraLocation.Z += EyeHeight; CameraLocation += WalkBob;`, i.e. the bobbing height, exactly as
  original UE1 intends — not hardcoded in C++ at all. `EyeHeight` itself is kept current by another
  correctly-dispatched script event, `UpdateEyeHeight` (`UPawn.cpp:1093` →
  `PlayerPawn.uc:2235`'s `UpdateEyeHeight`, which smooths toward `BaseEyeHeight + ShakeVert` each tick).
  Given that, the C++-side split is intentional and correct on all three counts: AI aim/trace/LOS origins
  (`UActor.cpp:307` and several `UPawn.cpp` functions) use the static `BaseEyeHeight`, matching Gold's own
  script trace-origin code (`Pawn.uc:1152`); head-zone/water-submersion detection
  (`UPawn::UpdateActorZone`) uses the bobbing-*and*-stair-smoothed `EyeHeight`, matching its own doc
  comment ("Current eye height, adjusted for bobbing and stairs") — the physically accurate current head
  position is exactly what submersion detection wants; and `RenderScene.cpp::DrawViewport`'s
  `bUseEyeHeight`/`bWatchEyeHeight`-gated `BaseEyeHeight` reads are an unrelated code path (embedded
  `UViewportWindow` previews — menu 3D previews / picture-in-picture — not the main player camera).
- **UWindow/UMenu native surface**: neither package declares any `native`/`intrinsic` function in
  Unreal Gold's own build (`grep` over both decompiled trees finds only bare class-level `native;`
  flags). SurrealEngine's `N*Window.cpp` classes exist but are registered only under `IsDeusEx()`
  (Deus Ex ships an extended `UWindow.u` with additional natives Gold's doesn't have). Nothing to audit
  on this axis for Gold — matches `Docs/Status.md`'s "Menu options work most of the time."
- **`Console.ConsoleCommand`**: confirmed to be the exact same dispatcher real typed console input uses
  (`Engine/Classes/Console.uc:585` calls the identical native), correctly returns success/failure, and
  implements every command Gold's own menus invoke.
- **`ScriptedTexture.DrawTile`/`DrawText`/`DrawColoredText`**: all correctly implemented, including
  honoring the `color` parameter (palette-nearest-match) — not silently ignored.
- **`Canvas.DrawText`/`DrawTextClipped`/`TextSize`/`StrLen`/`DrawTile`'s U/V handling**: all correct.
- **Telefrag aside**, `WarpZoneInfo.Warp`/`UnWarp`: driven entirely by the `WarpCoords()` property, no
  hardcoded geometry.
- **GameInfo lifecycle events** (`InitGame`, `PreLogin`, `Login`, `Possess`, `PostLogin`,
  `NotifyLevelChange`): all dispatched from `SurrealEngine/Engine.cpp` in the order `GameInfo.uc`'s own
  comments describe, and all are single-player-relevant (`Login` is what spawns the local player's
  `PlayerPawn`), not purely networking concepts.
- **Console "kill"/suicide**: `PlayerPawn.Suicide()` (an `exec function`) correctly reaches
  `KilledBy(None)` → `Died(...)` through the generic `ExecCommand` dispatcher — full script hook runs,
  no `Health`-only shortcut.
- **Mover crush / `EncroachedBy`**: dispatch is correct on both the mover (`EncroachingOn`, with the
  encroached actor as argument) and the encroached actor (`EncroachedBy`, with the mover as argument);
  only `PlayerPawn` overrides `KilledBy` so `ME_CrushWhenEncroach` only insta-kills the player, never AI
  — matches original UE1 script design (no monster class overrides `KilledBy`), not an engine gap.
- **`TakeDamage`/`Died`/`KilledBy`/`Trigger`/`UnTrigger`** are declared `event` on `Actor`/`Pawn` but in
  practice are invoked by *other UnrealScript* calling them as ordinary functions (e.g. `Trigger.uc`'s
  own `Touch()` calls `A.Trigger(...)` directly; `PlayerPawn.Landed()` calls `TakeDamage(...)` on itself
  for fall damage). This is normal UE1 design — the absence of a native `CallEvent(...,
  EventName::TakeDamage, ...)` call site is *not* a bug.
