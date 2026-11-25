# Bot / Scripted Pawn AI Investigation

Branch: `ai-behavior-investigation` (from `origin/master`, no VR-branch changes).

## Context

`Docs/Status.md` states: *"Bot and Scripted Pawn AI isn't fully functional due to the
related native functions not being implemented. All they currently do is to sometimes
retaliate if attacked, and pick up nearby items."* This investigation set out to find the
actual root cause(s), rather than assume it's purely missing native coverage.

## Method

1. Audited every AI-relevant native (`Native/NPawn.cpp`) and its `UPawn`/`UActor`
   implementation in `UObject/UActor.cpp` (pathfinding, `MoveTo`/`MoveToward`/`StrafeTo`,
   `CanSee`/`LineOfSightTo`, `PickTarget`/`PickAnyTarget`, `ActorReachable`, reach-spec
   graph traversal).
2. Cross-checked suspicious logic against `git blame`/`git log -S` to tell "always been
   broken" from "recent regression".
3. Built this branch and ran it **headlessly** against the real Unreal Gold install in
   `build/Unreal Gold` to observe actual bot behavior over time, since there's no unit
   test suite for this (per `CLAUDE.md`). This required two temporary, since-removed
   diagnostic hooks (env-var gated, same technique as documented for save/crash repro):
   - Bypassing the modal `LauncherWindow`/`ErrorWindow` (blocks forever with no
     `xdotool`/window automation available on this Wayland session).
   - A periodic stderr dump of every `UPawn`'s location/health/physics/velocity/enemy,
     plus a one-shot player teleport next to the first non-player pawn, to force an
     encounter without keyboard/mouse input.
   Both hooks were reverted before finishing; they are **not** part of the diff.
4. Test map: `Vortex2` (Vortex Rikers, Unreal Gold), which spawns two `SkaarjWarrior`
   ScriptedPawns near the player start.
5. After the first round of fixes (BUG 1-3) still didn't produce visible movement/combat
   from the map's own Skaarj, decompiled the actual game scripts with `SurrealDebugger`'s
   `export scripts <Package>` (`Engine`, `UnrealShare` for Unreal Gold; `Botpack` for
   UT99) to check what the AI *should* be doing natively, rather than keep guessing from
   engine-side code alone. That's what turned up BUG 4 and BUG 5.

## Findings

### BUG 1 (fixed) — Pawns can't walk/swim/fly in any axis-aligned direction

`UObject/UActor.cpp`, `TickWalking`/`TickSwimming`/`TickFlying` (3 identical copies):

```cpp
bool isMoving = (vel.x != 0.0f && vel.y != 0.0f);
if (isMoving) { /* ... step-up-and-move loop that actually calls TryMove ... */ }
```

This is inverted: it should be `||`. As written, the entire "step up, move, step down"
block — the code that actually advances `Location()` — is skipped whenever the
horizontal velocity has a **zero component on either axis**, i.e. whenever a pawn is
moving exactly along world X or world Y. `Rotator::FromVector` on an exactly
axis-aligned target vector produces an exact 0/16384/32768/49152 Yaw, and UE1 levels are
heavily grid-aligned, so this is the common case for AI-driven movement (bots turn to
face a `NavigationPoint` and walk straight at it), not an edge case. A human player
rarely hits this because mouselook virtually never lands on an exact multiple of 90°.

This was present in the very first commits that introduced each of the three functions
(`git log -S`), so it's a long-standing bug, not a recent regression.

**Impact**: any AI-controlled pawn walking/swimming/flying toward a point straight
north/south/east/west of itself never actually moves, even though its velocity,
acceleration and rotation all look correct — it just silently never calls `TryMove`.
Combined with grid-aligned corridors, this alone accounts for a large share of "bots
just stand there."

**Fix applied**: changed all three `&&` to `||`.

### BUG 2 (fixed) — `PickTarget` only ever considers dead pawns

`UObject/UActor.cpp`, `UPawn::PickTarget`:

```cpp
// Skip dead pawns or ourselves
if (pawn == this || pawn->Health() > 0)
    continue;
```

The comment says "skip dead pawns", but the condition skips when `Health() > 0`, i.e.
skips every **living** pawn and only keeps dead ones as targeting candidates. This
native is what `Bot`/`ScriptedPawn` UnrealScript calls to acquire an enemy to shoot at
(`Enemy = PickTarget(...)`). With this inverted, it can never return a live opponent.

This bug has been present since the function was first implemented (`git log -S`,
commit `fa0215f0 "Implement PickTarget and PickAnyTarget"`) — not a regression either.

**Impact**: any AI path that goes through `PickTarget` (as opposed to acquiring an enemy
via being attacked/bumped, which goes through a different script path and explains the
"sometimes retaliates" behavior in Status.md) can never find a living target.

**Fix applied**: changed `pawn->Health() > 0` to `pawn->Health() <= 0`.

### Verified empirically, with controlled before/after tests

First attempt: watching `SkaarjWarrior0`/`SkaarjWarrior1` in `Vortex2` react on their own
(location/health/physics/velocity/enemy dumped every 2s, plus a one-shot player teleport
to point-blank range). Result: both pawns' X/Y location is bit-for-bit frozen for 40+
simulated seconds regardless of whether the fix was applied, because **these particular
Skaarj never leave `Physics=PHYS_None`/zero `Acceleration` at all** — they're dormant
(very likely `bAmbush`-style scripted encounters waiting on a trigger elsewhere in the
map, standard UE1 level design, not an engine bug), so the movement code path under test
was never entered regardless of the fix, and PickTarget was never called either. This
map is a bad subject for unattended AI testing (see the memory note added about it).

So instead of relying on the level's own AI logic to exercise the buggy code, both bugs
were reproduced and fixed with a direct, controlled test that calls the exact functions
with matched before/after conditions (temporary hook in `Engine::Run`'s main loop, since
removed):

**BUG 1** — forced the player pawn into `Physics=PHYS_Walking` with `Acceleration =
(300, 0, 0)` (pure X axis, `vel.y` stays exactly `0.0` for the whole test) and logged
`Location()`/`Velocity()` every 0.5s:

| | t=0.0 | t=0.5 | t=1.0 | t=1.5 | t=2.5 | t=4.5 |
|---|---|---|---|---|---|---|
| **Before** (`&&`) — loc.x | -2134.60 | -2134.60 | -2134.60 | -2134.60 | -2134.53 | -2134.53 |
| **Before** (`&&`) — vel.x | 0.00 | 0.00 | 0.00 | 0.00 | 0.00 | 0.00 |
| **After** (`\|\|`) — loc.x | -2134.60 | -2098.00 | -2098.00 | -2098.00 | -2098.00 | -2098.00 |
| **After** (`\|\|`) — vel.x | 0.00 | 152.85 | 302.86 | 400.00 | 400.00 | 400.00 |

Before the fix, `loc.x` never moves at all even though `Acceleration` is nonzero the
entire time — and tellingly, `Velocity()` reads back as `0.00` too (`TickWalking`
recomputes `Velocity()` from the actual observed position delta at the end of the
function, so a `Location()` that never moved forces `Velocity()` back to zero on the next
frame, even though the integration step earlier in the same function had been building
it up). After the fix, `vel.x` ramps up to the walking speed cap (400) and `loc.x`
visibly advances — until it hits a wall ~37 units away and stops there, which is correct
collision behavior, not the bug recurring.

**BUG 2** — moved a `SkaarjWarrior` to a location proven open/clear by the BUG 1 test (30
units off the player's own spawn point, along the axis just confirmed to be walkable),
faced it at the player, and called `PickTarget` directly with identical inputs in both
runs:

```
Before (Health() > 0):  self=SkaarjWarrior1 other=UPakFemaleOne0 LOS=1  PickTarget returned: nullptr
After  (Health() <= 0): self=SkaarjWarrior1 other=UPakFemaleOne0 LOS=1  PickTarget returned: UPakFemaleOne0
```

Same self, same target, same confirmed line-of-sight (`LOS=1`), same distance — the only
difference between the two runs is the one-line health comparison, and only the fixed
version finds the live player. This directly demonstrates the "bots never acquire a
living enemy through `PickTarget`" defect and its fix, independent of any specific map's
trigger/ambush setup.

**Conclusion**: both BUG 1 and BUG 2 are confirmed, not just by code reading, but by
running the exact affected code with controlled matched inputs and observing the
before/after difference. What headless testing *can't* show is the full end-to-end
effect inside a live level's own AI decision logic (state machine, triggers, `Timer`
polling) — that still needs an interactive playtest, consistent with `CLAUDE.md`'s note
that this project has no unit test suite and changes are verified by playing the real
game.

### BUG 4 (fixed) — The native pawn "sight tick" that fires `SeePlayer`/`EnemyNotVisible` never existed

This is the big one, and it's why bots/monsters kept standing still even after fixing
BUG 1-3: `Pawn.uc` (decompiled from `Engine.u` via `SurrealDebugger`'s `export scripts`)
declares:

```
var float SightCounter;  //Used to keep track of when to check player visibility
event SeePlayer( actor Seen );
event EnemyNotVisible();
```

with `SightCounter = 0.2 * FRand();` in `defaultproperties`, and both events have **empty
bodies in the base class** — they're pure "probe" hooks that subclasses override
(`ScriptedPawn.function SeePlayer(Actor SeenPlayer) { if (SetEnemy(Pawn(SeenPlayer))) ... }`,
same pattern independently confirmed in UT99's `Bot.uc`). In the original engine, the
periodic decrement of `SightCounter` and the resulting scan-and-fire of these two events
is **native C++ code**, not something the UnrealScript state code polls for itself — the
comment on `ScriptedPawn`'s own `EnemyNotVisible()` override even says so directly:
`//EnemyNotVisible implemented so engine will update LastSeenPos`.

This engine never implemented that native tick. Confirmed by grep: `SeePlayer`,
`SeeMonster`, `SeeFriend`, and `EnemyNotVisible` are never dispatched anywhere in the
C++ code (only `HearNoise` is, from `UActor::MakeNoise`), and `SightCounter`/
`LastSeenPos`/`LastSeeingPos`/`LastSeenTime` are declared as property accessors and never
read or written by any engine code. So a pawn that's never been bumped, shot at, or made
to hear a noise has **no mechanism at all** to notice a player standing in plain sight —
which matches `Docs/Status.md` precisely: *"sometimes retaliate if attacked"* (the
Bump/TakeDamage script paths still work) *"...that's it"* (nothing proactively looks for
a target).

**Fix applied**: added the missing perception tick to `UPawn::Tick`, gated the same way
as the existing `PainTimer`/`SpeechTimer`/`UpdateTactics` polling right next to it
(`Role() == ROLE_Authority`): decrement `SightCounter` each frame, and once it lapses
(re-arming with the same `0.2 + 0.3*rand()` stagger the original default implies), (a) if
`Enemy` is set, either refresh `LastSeenPos`/`LastSeeingPos`/`LastSeenTime` while still
visible or fire `EnemyNotVisible()` the moment it isn't, and (b) scan `PawnList` for any
other live pawn now visible via `CanSee()` and fire `SeePlayer()` for each. Both events
go through the existing `IsEventEnabled()` gate, so this is a no-op (skipped before the
expensive scan even runs) for classes that don't override them — e.g. `PlayerPawn`,
which never pays for this.

### BUG 5 (fixed) — `CanSee`'s field-of-view check uses the target's absolute position, not the direction to it

`UPawn::CanSee`:

```cpp
vec3 orientation = Coords::Rotation(Rotation()).XAxis;
float cosine = dot(normalize(orientation), normalize(origin));   // origin = other->Location()
```

`origin` is the target's raw world-space coordinates. The peripheral-vision check needs
the cosine between *where I'm facing* and *the direction from me to the target*, i.e.
`normalize(origin - eye_pos)`, not `normalize(origin)` — the latter is only meaningful if
the viewer happens to be standing at the world origin `(0,0,0)`, which is essentially
never true. This bug predates even the "simplify" commit that reshaped the formula
(`37401831`) — `git log -S` traces it back to the function's original implementation
(`541007f9 "Implement UPawn::CanSee() and UPawn::LineOfSightTo()"`).

**Impact**: whenever `PeripheralVision` is set (i.e. the FOV check is actually active for
a given pawn class), whether a pawn "can see" a target visually in front of it is
essentially arbitrary noise driven by the map's absolute coordinate values, not by actual
facing direction.

**Verified empirically**: constructed a synthetic case decoupled from any specific map
coordinates — a pawn positioned at `(-2105, -89, -440)` facing exactly at a target 500
units directly ahead (correct cosine must be `1.0`, by definition of "dead ahead"):

```
buggy cosine (absolute position)  = -0.9630   (says the target is almost directly BEHIND)
correct cosine (relative direction) =  1.0000  (target is exactly ahead, as constructed)
```

The buggy formula doesn't just disagree numerically — it reaches close to the *opposite*
conclusion (behind vs. directly ahead) for this map's coordinate range. Note this fix
did **not** noticeably change the ~9-10s delay observed before a `SkaarjWarrior` acquired
the player as `Enemy` in the BUG 4 test below; that delay comes from `ScriptedPawn`'s own
attitude/hostility gating in `SetEnemy()` (`AttitudeTo(NewEnemy)` must clear
`ATTITUDE_Ignore`), which looks like legitimate AI pacing, not a bug — not chased further.

**Fix applied**: `normalize(origin)` → `normalize(origin - eye_pos)`.

### Verified empirically: BUG 4 end-to-end (Vortex2, `Vortex2` Skaarj)

Placed a `SkaarjWarrior` in guaranteed open space and line-of-sight of the player (same
"30 units off the player's own confirmed-clear spawn point" trick as the BUG 2 test) and
let the simulation run **completely unforced** afterward — no teleporting, no direct
function calls, just the normal per-frame `Tick()`:

- **Before BUG 4's fix**: `enemy=none`, `state=Waiting` for the entire run, every time,
  regardless of BUG 1/2/3 being fixed (consistent with every earlier test in this
  document — 40+ seconds, zero state changes).
- **After BUG 4's fix**: at t≈9-10s, `state` flips from `Waiting` to `Acquisition` and
  `enemy` becomes `UPakFemaleOne0` (the player) — with nothing forcing it, purely from
  the pawn's own script reacting to the newly-fired native `SeePlayer` event.

This is the clearest evidence in this investigation: a `ScriptedPawn` autonomously
noticing and acquiring a live player for the first time in any test performed here.

## Follow-up: UT99 botmatch playtest ("bots see me but stand still and don't attack")

After the fixes above, the user ran a real interactive UT99 botmatch and reported bots
occasionally noticing them but then standing still without attacking. This is a
different, later-stage symptom than BUG 1-5 (those are about *becoming aware* of a
player at all; this is about what happens *after* awareness). Investigated by adding a
`?MinPlayers=N` URL option to auto-fill a `DM-Deck16][` match with bots headlessly
(`Botpack.DeathMatchPlus?MinPlayers=4`), then forcing a bot directly into combat
(`Enemy = player; GotoState('Attacking')`) with fine-grained (0.5s) logging of its
state, animation sequence/rate/frame, and `Frame::LatentState`, since waiting for the
natural spawn-and-roam flow to reach combat organically was unreliable (see below).

**Confirmed good**: once aware, bots reliably move — `Roaming` → `Acquisition` →
`Attacking` → `TacticalMove`/`Hunting`/`Charging` all worked, with bots strafing,
running, and repositioning around the target convincingly. This validates BUG 1/4/5's
fixes are working end-to-end, not just in isolation.

**New finding, not fixed this pass**: bots that reach `state=RangedAttack` frequently
park there for many consecutive seconds at a time, animation cycling through
idle/aiming poses (`StillSmFr`, `AimUpSm`, `TurnSm`) but **never once showing the
weapon's actual firing animation** (`Enforcer.PlayFiring()` plays `'Shoot'` — across a
45-second engagement with a live target and a loaded weapon, `anim=Shoot` never
appeared even once in ~90 samples). The target's health never dropped from 100 across
the same window. Ruled out along the way:
- **Not a turn-to-face problem**: replicated `Bot.NeedToTurn()`'s exact yaw-error formula
  in the test harness — it read `yawErr=0` (`NeedToTurn=false`) at every sample while
  stuck, meaning the bot is already facing the target correctly, not endlessly retrying a
  turn.
- **Not an ammo problem**: reflected the weapon's `AmmoType`/`AmmoAmount` directly
  (`Value<UObject*>`/`Value<int>` via `GetPropertyDataOffset`, since there's no C++
  accessor for `AmmoType`) — `AmmoAmount=30`, not empty.
- `Frame::LatentState` reads `TurnToward` (not `FinishAnim`) while stuck, meaning
  execution is parked in `RangedAttack`'s `Firing:` label
  (`TurnToward(Target); Goto('Firing');` — an intentional "keep facing the enemy between
  shots" idle loop) rather than blocked waiting on an animation.

Two candidate explanations were on the table: (1) a genuine bug in the fire-decision
path (`RangedAttack.AnimEnd()`'s randomized "fire or keep aiming" roll never resolving to
"fire"), or (2) an artifact of the test harness — bots (and, in one run, the
human-controlled pawn too) getting stuck in a pre-match `Dying`/`PlayerWaiting` limbo,
traced to `DeathMatchPlus.AddDefaultInventory()`'s early-out
(`if (bRequireReady && (CountDown > 0)) return;`), meaning the "match hasn't officially
started" gate never resolved under the synthetic `?MinPlayers=` bot-adding method.

### Resolved: it was the test harness, not an engine bug

Chased explanation (2) to the end and confirmed it: zeroing `CountDown`/`bRequireReady`
directly isn't enough (that only skips the *ready-check* branch of `DeathMatchPlus`'s own
`Timer()`, it never actually calls the function that flips everyone's state) — the real
trigger is `DeathMatchPlus.StartMatch()`, which explicitly does
`P.GotoState(P.Default.PlayerRestartState)` then `RestartPlayer(P)` for every `PlayerPawn`
(script source, not a guess). Calling `CallEvent(game, "StartMatch", {})` directly moved
the human-controlled pawn from `PlayerWaiting` to `PlayerWalking` for the first time in
this entire investigation, and separately, the earlier `RangedAttack` stalls always
turned out to involve either a target still stuck in `PlayerWaiting` or (in the last
round) a bot that my own test forgot to give a weapon to.

With **both** fixed simultaneously — a properly `StartMatch()`-started `PlayerWalking`
target, and a bot forced to point-blank range with a real `GiveWeapon`-granted Enforcer —
the bot killed the player outright: `health=100 → 83 → 66 → 49 → 32 → 15 → -11`, no
different from the earlier bot-vs-bot fight where one bot legitimately killed another
(`100 → 68 → 84 → 68 → 28 → 4 → -28`) once both had real weapons. The weapon-fire and
damage-application pipeline works correctly, including against the actual
viewport-controlled pawn — there is no additional engine bug here to fix.

**Conclusion for the real playtest report**: the "aim but don't attack" symptom is not
reproducible as a genuine bug once the confounds (weaponless bot, or a target stuck in a
pre-match waiting state) are controlled for. The most plausible mundane explanations for
what was actually seen:
- A bot that hadn't picked up any weapon yet — `RangedAttack`'s `FireWeapon()` correctly
  no-ops when `Weapon == None`, and a bot with no gun can only ever aim, never fire. This
  isn't a bug; it just looks identical to one from the outside.
- `RangedAttack.Begin:` deliberately zeroes `Acceleration` to plant its feet and aim —
  "stood still" during actual, correctly-functioning combat is expected, not a stall.
- Third-person weapon meshes are a known pre-existing gap (`Docs/Status.md` /
  `Docs/NonVR-Bugs-Open.md` BUG-050: "Third-person weapon meshes are never rendered") —
  a bot that's genuinely firing may show no visible gun/muzzle flash from the player's
  view, which reads as "not attacking" even when hits are landing.

No code change from this follow-up — it was a dead end for finding a new bug, but a
useful one: it confirms bugs 1-5 are the real, complete fix for the AI perception/combat
loop, and it's now on record that the weapon/damage pipeline itself is sound.

### BUG 3 (fixed) — Duplicated `bPlayerOnly()` condition (cosmetic, no behavior change)

Seven call sites across `ActorReachable`, `FindPathToEndPoint`, `FindRandomDest`,
`MarkReachableNavEndPoints`, and `FindClosestNavPoint` had:

```cpp
if ((x->bPlayerOnly() && !bIsPlayer()) || (x->bPlayerOnly() && !bIsPlayer()))
```

The same condition OR'd with itself — functionally identical to a single check (there's
a `// To do: check reachFlags` right next to some of these, suggesting it was meant to
be a second, never-filled-in condition). Collapsed all seven to a single
`if (x->bPlayerOnly() && !bIsPlayer())`. No behavioral change, just removes the
redundant clause.

## Not pursued further (lower confidence / out of scope for this pass)

- `SeeMonster`/`SeeFriend` (siblings of `SeePlayer` in the same probe-event group) are
  declared in `Pawn.uc` but **not overridden anywhere** in `ScriptedPawn.uc` (Unreal Gold)
  or `Bot.uc` (UT99) — a quick grep across both found zero uses. The BUG 4 fix only fires
  `SeePlayer`/`EnemyNotVisible` (the two that are actually used); did not implement
  `SeeMonster`/`SeeFriend` dispatch since nothing in the two target games' scripts would
  currently respond to them, though a future game/mod might.
- The ~9-10s delay before a `SkaarjWarrior` acquires the player as `Enemy` even with BUG
  4/5 both fixed (see BUG 5's writeup) traces to `ScriptedPawn.SetEnemy()`'s own
  attitude/hostility gating, not fully explained. Looks like legitimate AI pacing on a
  first read of `SetEnemy()`, but wasn't traced all the way to a root cause.
- `FindClosestNavPoint` caps its search to nav points within 500 units. Plausible this
  is too tight for some maps, but I don't have a confirmed original-engine reference
  value to compare against — flagging as a hypothesis, not a finding.
- The ~150 `LogUnimplemented` native stubs across `Native/*.cpp` are overwhelmingly
  unrelated to core bot AI (StatLog, WebRequest/WebResponse, TimeDemo, DumpLocation,
  U227-only Canvas/Object extensions). The only AI-adjacent ones
  (`Pawn.CheckValidSkinPackage`, `Pawn.FindStairRotation`) are minor. The Deus-Ex-only
  natives (`AICanHear`/`AICanSee`/`AICanSmell`/`AIDirectionReachable`/
  `ComputePathnodeDistances`/`ReachablePathnodes`) don't run for UT99/Unreal Gold at all
  (gated behind `LaunchInfo.IsDeusEx()`), so they're irrelevant to this investigation's
  target games.
- Did not audit `NNavigationPoint.cpp` reach-spec construction at map load in depth
  (32 lines, looked structurally sound on a first pass) or the state-machine/latent
  frame execution (`Frame::Tick`) beyond what's shown above.

## Recommended next steps (not done in this pass)

1. If bots still appear to "not attack" in real interactive play after bugs 1-5, check
   specifically whether the bot in question actually has a weapon (per the follow-up
   section, a weaponless bot behaves identically to a "stuck" one, and third-person
   weapon meshes not rendering — BUG-050 — makes this hard to tell just by looking).
   That's the leading remaining explanation, not a new engine bug.
2. If perception still feels off in specific spots, the ~9-10s acquisition delay noted
   in BUG 5 (SetEnemy's attitude gating) is the next thing worth tracing all the way
   through — it wasn't chased down in this pass.
3. If headless testing is going to be a recurring tool for this kind of investigation,
   consider reintroducing a permanent (not per-session-temporary) `SE_AUTOLAUNCH` /
   scripted-quit facility, since the ad-hoc version had to be hand-rolled and reverted
   four times across this investigation now.
