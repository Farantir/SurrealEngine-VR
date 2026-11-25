# Unreal Tournament GOTY (v436) UnrealScript vs. engine implementation audit

Companion to [`Docs/UnrealGold-Script-Native-Audit.md`](UnrealGold-Script-Native-Audit.md), same method,
applied to Unreal Tournament GOTY v436. **This file does not repeat anything already listed there** —
where a UT99 finding shares a root cause with a Gold finding, it's cross-referenced, not re-explained.
Multiplayer/network/replication gaps are excluded throughout, as are purely CTF/Domination/team-chat
mechanics (per the same "ignore multiplayer" instruction) — single-player and local botmatch behavior is
in scope, per `Docs/Status.md`'s "436 version of the game launches... botmatches can be played."

Run date: 2026-07-30.

## Scope and method

UT99's script packages (`Core`, `Engine`, `UnrealShare`, `UnrealI`, `BotPack`, `UWindow`, `UMenu`,
`UTMenu`, `Fire`) were decompiled via `SurrealDebugger`'s `export scripts` commandlet and cross-referenced
against `SurrealEngine/Native/` and `SurrealEngine/UObject/`, exactly as for Gold.

**Native function registration** is already covered for UT99 v436 specifically (230 declared indices, one
open registration bug — BUG-070, shared with Gold, tracked in `Docs/NonVR-Bugs-Open.md`/`Bugtracker.md`) —
not repeated here.

**UT99's native-function-bearing class set is nearly identical to Gold's.** Confirmed this run:
`PackageManager.cpp` has no UT99-specific (`IsUnrealTournament`) native-class-registration branch at all,
and `UnrealShare`/`UnrealI`/`BotPack` (1011 classes combined) declare **zero** native or intrinsic
functions of their own — every UT-specific gameplay system (Bot AI, `DeathMatchPlus`, Translocator, etc.)
is pure UnrealScript riding on the same native `Actor`/`Pawn`/`GameInfo`/etc. primitives Gold uses. The
only structural differences from Gold's native surface: UT99 adds **`Decal`** (not audited in the Gold
doc at all — covered below), and has no `UPak` package (so Gold's `PathNodeIterator`/`Predator` finding
doesn't apply here).

Because the C++ implementing the shared classes (`Canvas`, `Console`, `ScriptedTexture`, `Object`,
`Actor`, `Pawn`, `PlayerPawn`, `GameInfo`, `LevelInfo`, `ZoneInfo`, `WarpZoneInfo`, `NavigationPoint`) is
*the same code* for both games, this audit's job for those classes was narrower than Gold's: check
whether UT99's own shipped scripts actually **reach** a gap the Gold audit found and deprioritized as
unreachable-in-Gold — several do, which is reported below as a severity upgrade, not a new bug — and audit
the genuinely new UT99-specific gameplay layer (`BotPack`'s `Bot`, `Translocator`, `DeathMatchPlus`) for
its own event-dispatch/property correctness.

---

## Confirmed bugs

### 1. `Pawn.AlterDestination()` — the hook behind bots' tactical strafing-while-approaching — is never dispatched

- **Should happen:** `Engine/Classes/Pawn.uc:307` — `event AlterDestination(); // called when using
  movetoward with bAdvancedTactics true to temporarily modify destination`. `BotPack/Classes/Bot.uc:140-158`
  overrides it with real logic: it perpendicularly offsets the movement `Destination` (cross product with
  the up vector) so a bot zig-zags sideways while closing on a target instead of walking a straight line —
  UT99 bots' well-known strafing-approach behavior. `bAdvancedTactics` is set `true` routinely in normal
  play: any non-Novice bot that's recently seen its enemy (`Bot.uc:4411`/`:4716`), and any non-Novice bot
  with a non-melee weapon 75% of the time (`Bot.uc:5021`).
- **Actually happens:** `AlterDestination` isn't even in `SurrealEngine/VM/ScriptCall.h`'s `EventName`
  enum, so no `CallEvent` call site can reach it under any name (confirmed by exhaustive grep across
  `UActor.cpp`/`Native/*.cpp`). `UPawn::MoveToward`'s per-tick handler
  (`SurrealEngine/UObject/UActor.cpp:3963-3976`, inside `UPawn::Tick`) never checks `bAdvancedTactics()` or
  calls it — contrast `UpdateTactics`/`UpdateEyeHeight`, sibling probe hooks polled correctly nearby in the
  same `Tick` (`UActor.cpp:4058-4059`, `:4033`, both confirmed working in `Docs/AI-Investigation.md`).
  Looks like a sibling hook that was simply missed when those were wired up.
- **Consequence:** cosmetic/tactical-feel gap, not a stop-bots-from-functioning bug — bots still close
  distance and fight correctly. They just never sidestep/juke while approaching, making higher-skill bots
  easier to hit and less "UT-like" in combat than the original game. Novice-only botmatches wouldn't
  show this; any higher-skill bot encounter would. Distinct from `Docs/AI-Investigation.md`'s BUG 1-5
  (those are about perception/target-acquisition, not this movement-shaping hook) and from anything in the
  Gold audit (Gold's `ScriptedPawn` monsters don't declare `bAdvancedTactics` or override
  `AlterDestination` at all — this is UT-`Bot`-specific).

### 2. `Decal.AttachDecal` returns the wrong object type (`LevelInfo` instead of `Texture`)

- **Script:** `Engine/Classes/Decal.uc:11` — `simulated native function Texture AttachDecal(float
  TraceDistance, optional vector DecalDir);`.
- **Engine:** `UDecal::AttachDecal` (`SurrealEngine/UObject/UActor.cpp:4425-4564`) returns `Level()` on
  success (line 4563) — the decal's own `LevelInfo`, not the `Texture` the signature declares and not the
  decal texture that was actually attached.
- **Consequence:** every current UT99 caller (`Decal.uc:21`, `DirectionalBlast.uc:17`, `Pock.uc:24`) only
  null-checks the result, so this is inert today. Still a genuine type-safety bug in the native's contract
  — any script that used the return value as an actual `Texture` (e.g. read `.USize`) would dereference a
  `LevelInfo` through a `Texture`-typed reference.

### 3. `Decal.LastRenderedTime`/`MultiDecalLevel` are read by scorch-decal lifetime logic but never written by native code

- **Should happen:** `BotPack/Classes/Scorch.uc` (base class behind `Pock`, `DirectionalBlast`, and other
  bullet-hole/scorch decals — visible in essentially every UT99 firefight) uses `MultiDecalLevel < 6` and
  `Level.TimeSeconds - LastRenderedTime` in its `Timer()` (`Scorch.uc:34,39,44`) to decide whether a decal
  is still being looked at and should persist longer, vs. being destroyed on schedule.
- **Actually happens:** `Decal.LastRenderedTime` (`SurrealEngine/UObject/UActor.h:875`) is only ever
  *read* (by `Actor.LastRendered()`, `SurrealEngine/Native/NActor.cpp:447-457`) — nothing in
  `SurrealEngine/Render/` or `UActor.cpp` ever writes it, including `VisibleDecal::DrawDecals`
  (`SurrealEngine/Render/VisibleDecal.cpp:8-42`), the only code that draws a decal each frame.
  `MultiDecalLevel` is likewise never written by any C++ or by any UT99 script.
- **Consequence:** with both stuck at their zero-initialized defaults, `Scorch.Timer()`'s "still on-screen,
  keep alive longer" branch effectively never fires — bullet-hole/scorch decals age out on a fixed initial
  delay (5-7s under `bDropDetail`, 18-23s otherwise) regardless of whether the player is actually looking
  at them, instead of persisting while on-screen the way the script intends. Player/target shadow decals
  (`PlayerShadow`, `TargetShadow`, `FadeShadow`) don't use `Scorch.Timer()`, so they're unaffected.

### 4. `Pawn.FindStairRotation` is a stub, and it drives the player's own camera pitch when "look up/down on stairs" is enabled

- **Should happen:** `Engine/Classes/Pawn.uc:290` — `native(524) final function int FindStairRotation(float
  DeltaTime);`. Its only caller is `PlayerPawn.uc:3543`, inside the local player's per-tick view update:
  when `Physics == PHYS_Walking`, the player isn't dodging, isn't manually looking around
  (`!bKeyboardLook && bLook == 0`), and the `bLookUpStairs` option is on, `ViewRotation.Pitch =
  FindStairRotation(deltaTime)` — the function is meant to compute a pitch angle that auto-tilts the
  camera to follow the slope of a staircase.
- **Actually happens:** `NPawn::FindStairRotation` (`SurrealEngine/Native/NPawn.cpp:142-145`) is a stub —
  `LogUnimplemented("Pawn.FindStairRotation")`, returns `0` unconditionally.
- **Reachability:** `bLookUpStairs` is a `globalconfig bool` (`PlayerPawn.uc:58`), off by default in both
  shipped configs (`System/User.ini:238`, `System/SE-User.ini:239`: `bLookUpStairs=False`) but a normal
  user-facing options toggle, not gated behind any networking check (unlike its neighbor
  `CheckValidSkinPackage`, `Pawn.uc:939`, which *is* gated on `NetMode != NM_Standalone` and so is
  correctly out of scope here). Reachable in an ordinary single-player game the moment a player enables it.
- **Consequence:** with the stub always returning `0`, enabling "look up/down on stairs" pins the camera
  pitch to dead level while walking (instead of auto-tilting to the stair's slope) — the option is
  silently inert rather than doing what it says. Cosmetic, opt-in, and off by default, but a genuine,
  concretely reachable native gap distinct from `Docs/AI-Investigation.md`'s brief, unconfirmed mention of
  this same native (that note flagged it as "minor" without tracing the call site or confirming
  reachability; this entry supersedes it with a full trace).

## Severity upgrade vs. Gold: telefragging is live, routine, single-player-reachable gameplay in UT99, via the Translocator

The Gold audit found telefragging unimplemented (`UActor::Spawn`/`CheckLocation`/`SetLocation`,
`SurrealEngine/UObject/UActor.cpp:19-182,1529-1533`, nudge-or-fail instead of killing an occupant — root
cause not repeated here, see `Docs/UnrealGold-Script-Native-Audit.md`) and deprioritized it because
nothing in Gold's own scripts referenced it. **That reasoning does not hold for UT99.**

Traced the real trigger for `DeathMessagePlus`'s `case 8: // Telefrag` message: it fires whenever
`damageType == 'Gibbed'` (`BotPack/Classes/TournamentGameInfo.uc:219-220`), which only ever comes from
`Pawn.gibbedBy()` (UT99's own `Engine/Classes/Pawn.uc:704-715`, sets `Health = -1000` and calls `Died`).
`gibbedBy` is called from two places:

1. **`Pawn.EncroachedBy`** (`Pawn.uc:697-702`) — the Mover-crush path, which the Gold audit already
   confirmed dispatches correctly (`EncroachingOn`/`EncroachedBy` gated on `Brush()`,
   `UActor.cpp:1866,1882,1910`). **This already works correctly today** and produces the right message.
2. **`Translocator.Translocate()`/`Fire()`** (`BotPack/Classes/Translocator.uc:197,267`) — when the
   translocator disc gets shot down mid-flight, the owner gibs themself. Pure script, already correct.

**What doesn't work: landing the translocator disc on top of a live opponent — the actual telefrag.**
`Translocator.Translocate()` (`Translocator.uc:255`) moves the player with `Pawn(Owner).SetLocation(Dest)`
— the same native `SetLocation`/`CheckLocation` path already reviewed for Gold's `WarpZoneInfo.Warp`. It
nudges the destination to the nearest free cell or fails, and never reaches `EncroachingOn`/
`EncroachedBy`/`gibbedBy` (that path is gated on `Brush()`, i.e. Movers only). So translocating onto an
opponent silently displaces the player a few units off-target instead of instantly killing them — no gib,
no message, no feedback.

**Why this is UT-specific and reachable, unlike Gold:** the Translocator is UT99's signature
single-player-relevant weapon; translocating onto an enemy to frag them is core, well-known UT99
gameplay, and bots use it too — `Translocator.uc`/`TranslocDest.uc` have extensive bot-specific branches
(`Owner.IsA('Bot')`, `Bot(P).ShootTarget(self)`, `DeathMatchPlus.CanTranslocate`). This is reachable in an
ordinary single-player botmatch with no special setup.

*Residual, much lower-severity note:* bot/player respawn shares the same `Spawn`→`CheckLocation` gap, but
`DeathMatchPlus.FindPlayerStart` (`DeathMatchPlus.uc:1289-1380`) already applies a `-1000000` score
penalty to any spawn candidate near a live player, so respawn-time telefrag is an already-actively-avoided
edge case in normal play, not routine gameplay the way the Translocator case is.

## Reachability of already-known Gold gaps, re-checked for UT99

Per the "don't re-list" instruction, only reporting where the answer *differs* from Gold's finding — see
`Docs/UnrealGold-Script-Native-Audit.md` for the underlying root cause in each case.

- **`Object.ResetConfig` (no-op)** — reachable from two more places in UT99, same failure mode as Gold's
  `UMenuBotSetupClient`: `UTMenu/Classes/UTIndivBotSetupClient.uc:159` (Challenge-mode bot-setup screen's
  "reset bots" action) and `UTMenu/Classes/UTChallengeHUDConfig.uc:543-544` (Challenge HUD-config screen's
  "reset HUD to defaults" button, which resets both `class'HUD'` and `class'ChallengeHUD'` — neither does
  anything, so the HUD opacity/scale/color/visibility controls never actually revert on reset).
- **`Canvas.DrawPortal`, `Canvas.DrawActor`/`DrawClippedActor`'s `WireFrame` parameter,
  `ScriptedTexture.ReplaceTexture`** — checked, **no reachability difference from Gold**. UT99's
  `UWindow/Classes/UWindowWindow.uc` wraps `DrawClippedActor` and forwards a `WireFrame` *variable*
  instead of Gold's literal, but every concrete UT99 caller of that wrapper
  (`UMenuWeaponPriorityMesh.uc:30`, `UMenuPlayerMeshClient.uc:84,86`) still passes literal `False` — the
  dead code path remains unexercised in both games. `DrawPortal`/`ReplaceTexture` have no UT99 callers
  either, same as Gold.

## Also checked, no issues found

- **`BotDesireability`/`SpecialHandling`** (`SurrealEngine/UObject/UActor.cpp:3866,3526`): both correctly
  dispatched — on the candidate inventory item / found nav point respectively, with the asking pawn as
  argument — and confirmed load-bearing for UT99's own item-seeking bot AI (`Bot.uc:3073,3178,4203,4241`
  via `FindBestInventoryPath`).
- **`DeathMatchPlus`/`TournamentGameInfo` lifecycle** (`RestartPlayer`, `SpawnBot`/`AddBot`, `Killed`,
  `ScoreKill`, `FindPlayerStart`): pure script, no hardcoded UT-specific gameplay constants found anywhere
  in `UActor.cpp`/`Native/*.cpp` substituting for the property system. The only UT-version-conditioned
  branches in the engine gate on build **469** (a later UT branch), which doesn't apply to GOTY v436.
- **Translocator's teleport mechanism**: uses the same `SetLocation` native already reviewed for Gold's
  `WarpZoneInfo.Warp` — no separate native gap beyond the telefrag issue above.
- **`Decal.AttachDecal`/`DetachDecal`'s core behavior** (surface tracing, quad clipping, coplanar-node
  walking, attach/detach bookkeeping): a real, complete, correct implementation — not a stub — confirmed
  against five direct `BotPack` consumers (`DirectionalBlast`, `Pock`, `TargetShadow`, `PlayerShadow`,
  `FadeShadow`).
- **`SeeMonster`/`SeeFriend`**: re-confirmed neither is overridden anywhere in `Bot.uc` — not a UT99 gap
  (consistent with `Docs/AI-Investigation.md`'s Gold-side finding).
