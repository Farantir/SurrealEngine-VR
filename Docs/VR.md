# VR

This fork can play Unreal Gold and UT99 in VR through OpenXR. It was developed and tested on a Valve
Index under SteamVR. Other headsets should work through the interaction profiles listed under Controls,
but nobody has tested them.

VR is compiled in by default (CMake option `ENABLE_OPENXR=ON`, which needs Python3 at build time, defines
`USE_OPENXR` and links `openxr_loader`). It is **opt-in at runtime** from the launcher's VR tab, and it
needs the Vulkan render device. If VR is disabled, built out, or no OpenXR runtime is reachable, the engine
runs with a `NullVRSubsystem` whose virtuals do nothing. A failed VR start never stops the desktop game.

## Architecture

All VR logic lives in new files, so rebasing onto upstream only conflicts on a few hook lines. Core code
includes only `VR/VRModule.h`.

### VRModule and its parts

`Engine` owns one `std::unique_ptr<VRModule> vr` for its whole lifetime. Until `Init()` creates a session,
and whenever VR is off, every hook is a cheap no-op. `VRModule` owns the parts below. Core code never sees
them.

| File (`SurrealEngine/VR/`) | Role |
| --- | --- |
| `VRModule.{h,cpp}` | The façade: creates the parts, forwards the engine hooks. |
| `VRSubsystem.{h,cpp}` | Abstract runtime interface and `NullVRSubsystem`. Callers branch only on `IsActive()`. Holds the `Button` enum, `EyeView`, `ControllerState`, `MetersToUnrealUnits`. |
| `OpenXRSubsystem.{h,cpp}` | The OpenXR implementation (only built with `ENABLE_OPENXR`). Takes part in Vulkan instance and device creation, runs the session, and returns poses already in engine axes and units. |
| `VRSettings.{h,cpp}` | The `VR` object in `Settings.json`. `LauncherSettings` owns one and passes it its JSON. |
| `VRPlayerInput.{h,cpp}` | Locomotion, turning, jump/crouch, button dispatch and keybindings, height calibration, hand aim, the aim ray, fire haptics. |
| `VRHands.{h,cpp}` | Controller poses in world space; the hand colliders that touch triggers, bump movers and pick up items. |
| `VRWheel.{h,cpp}` | The weapon and item wheel state machine. |
| `VRRenderer.{h,cpp}` | Draws a frame for the headset: the scene once per eye, the 2D layer to the UI canvas, the desktop mirror. A `friend` of `RenderSubsystem`. |
| `VRHud.{h,cpp}` | Places the HUD tablet on the forearm. |
| `VRMenu.{h,cpp}` | The pause menu plane and its pointer laser. |
| `VRWheelRenderer.{h,cpp}` | Draws the open wheel. |
| `VRAimIndicator.{h,cpp}` | Draws the crosshair and the aiming laser. |
| `VRActorDraw.{h,cpp}` | Draws an actor's mesh at a temporary transform (weapon in hand, wheel entries, held item) and restores the actor. |
| `VR.cmake` | The `ENABLE_OPENXR` option, the OpenXR loader, the VR source list. |

Outside `VR/` there are two more new files: `RenderDevice/Vulkan/VulkanRenderDeviceVR.cpp` (eye targets,
the UI canvas target, the textured 3D quad) and `UI/Launcher/VRSettingsPage.{h,cpp}` (the launcher tab).

### Hooks in core files

| Core file | Hook |
| --- | --- |
| `CMakeLists.txt` | `include(SurrealEngine/VR/VR.cmake)`, VR sources, `surreal_vr_configure(SurrealCommon)` |
| `Engine.h/.cpp` | `vr` member; `vr->Init()` before `OpenWindow`, `vr->OnWindowOpened()` after it; `vr->Tick(dt)` at the end of `UpdateInput`; `vr->AfterCalcView()` after `PlayerCalcView`; `vr->OnPlayerPossessed()` after login and after possessing a saved player; `vr->Shutdown()` in `CloseWindow` |
| `GameWindow.h/.cpp`, `RenderDevice::Create` | pass `VRSubsystem*` through to the Vulkan device |
| `RenderDevice.h` | default no-op virtuals `BeginEyeFrame`/`EndEyeFrame`/`EndStereoFrame`, `BeginUICanvasFrame`/`EndUICanvasFrame`, `DrawTexturedQuad3D` |
| `VulkanRenderDevice.h/.cpp` | VR members; instance/device extensions, device choice and `InitSession` in the constructor; eye-aware scene size, bloom and descriptor updates |
| `RenderSubsystem.h/.cpp` | `friend class VRRenderer`; `if (engine->vr->DrawFrame(...)) return;` in `DrawGame` |
| `RenderCanvas.cpp` | `if (engine->vr->DrawActor(...)) return;` in `DrawActor` |
| `LauncherSettings.h/.cpp` | `VRSettings VR` member; `VR.Load`/`VR.Save` |
| `LauncherWindow.h/.cpp` | the VR tab |

The fork also carries generic commits that VR needs but that make sense without it: `RotatorFromForwardUp`,
`FSceneNode::UseProvidedProjection` (asymmetric eye projections), the `LINE_Transparent` flag for
`Draw3DLine`, `VisibleFrame::ViewSetup` with `HeadCoords` (billboarding against the real head pose), the
split `DrawScene(view)`/`BeginSceneFrame`, `ResetCanvas(width, height, uiScaleBoost)`, a dynamic Vulkan
scene scissor, and `DescriptorSetManager::GetViewArrayIndex`.

### Frame flow

1. `Engine::UpdateInput` → `vr->Tick`: syncs OpenXR input, then `VRPlayerInput::Tick` writes movement axes,
   turns, runs button bindings, and redirects aim (see below). This runs before the level ticks.
2. `PlayerCalcView` → `vr->AfterCalcView`: puts the view back on the body anchor, then `VRHands::Tick`
   places the hands against the camera and dispatches their touches.
3. `RenderSubsystem::DrawGame` → `vr->DrawFrame`: `VRRenderer` draws the 2D layer to the UI canvas once,
   then for each eye the scene, hand markers, aim indicator, wheel, held item, overlays and HUD tablet (or
   only the menu plane while the menu is open). The desktop window mirrors the UI canvas.

**Units.** 1 Unreal unit = 1.905 cm (`MetersToUnrealUnits = 52.4934` in `VRSubsystem.h`). Anything that
crosses between Unreal units and metres (poses, world-anchored UI, the cm settings) converts through it.

## Controls

VR **takes over the Joy keys**. At startup, `VRPlayerInput::ApplyKeybindings()` overwrites `Joy1`–`Joy14`
from `VR.ButtonCommands` (hand-major, in `Button` order), so ini Joy bindings do nothing while VR is on.
`Joy15`/`Joy16` are reserved for stick jump/crouch. Bindings are applied from `VRModule::OnWindowOpened`,
because the session only becomes active once the render device exists.

Buttons, in `Button` enum order: `Trigger, Grip, A, B, ThumbstickClick, Menu, Trackpad`. Each slot takes
any console command or ini alias, like a key binding, plus four commands VR handles itself:
`OpenMenu`, `RecalibrateHeight`, `OpenWeaponWheel` and `OpenItemWheel`.

Defaults (left / right):

- **Trigger**: `ActivateItem` / `Fire`
- **A**: `OpenItemWheel` / `OpenWeaponWheel` (hold, aim at an entry, release)
- **B**: — / `OpenMenu`
- **ThumbstickClick**: `NextWeapon` / `NextWeapon`
- **Trackpad**: — / `AltFire` (Index only)

Not configurable:

- **Movement stick** on `MovementHand`. Forward is measured against a controller or the head
  (`MovementReference`); `MovementDirectionHand` picks the controller.
- **Turn stick**: the other hand's X axis (snap, smooth or off). Its Y axis jumps (up) and crouches (down).
- While the menu is open, the `MenuPointerHand` aims a laser at the menu plane and its trigger clicks.
- While a wheel is open, that hand's trigger and trackpad do nothing.

Interaction profiles: Valve Index, Oculus Touch, and the OpenXR simple controller. Trackpad is bound to
`trackpad/force` on the Index only and never reads as pressed on the other two.

## Features

**Stereo rendering and head tracking.** Per-eye views from OpenXR, rendered at `RenderScale` percent of
the runtime's recommended resolution.

**HUD wrist tablet.** The game's 2D layer (HUD *and* menus come out of the same `PostRender` script call
and cannot be split) is drawn once per frame to an offscreen UI canvas. In play, that canvas is a
transparent plane on the `HudHand` forearm, fixed to the controller like a watch face. The HUD gets a
larger UI scale so it stays legible on the small tablet.

**Pause menu.** While the console has the whole screen, the canvas is drawn opaque on a world plane
anchored in front of the gaze when the menu opens. The pointer hand's laser hit becomes the mouse cursor.

**Weapon in hand.** `Canvas.DrawActor` asks `vr->DrawActor` first. While an eye is drawn, the player's
weapon is drawn from the weapon hand's **aim** pose (not the grip pose, which runs along the handle) and
the actor is restored afterwards. First-person meshes are modelled tiny, so `WeaponScalePercent` defaults
to 500. The weapon hand gets a haptic pulse on each shot, read from the weapon's `FlashCount`. Unreal Gold's
weapons never change it, so the pulse only works in UT.

**Hand aiming (the aim/view split).** The view already follows the headset, so only *aim* is redirected,
with two writes per frame:

- `VRPlayerInput::UpdateAim()` maps the weapon hand's aim pose through the body anchor yaw into world space
  and writes it to `ViewRotation`, so script `AdjustAim` fires down the hand's ray. It forces `bLook` (so
  `PlayerWalking`'s stair-look cannot drag the pitch) and `MyAutoAim = 1` (no auto-aim). It also solves the
  weapon's `FireOffset` each frame so shots start at the hand, not the chest.
- `VRPlayerInput::OverrideViewAfterCalcView()`, right after `PlayerCalcView`, restores `CameraRotation`,
  `ViewRotation` and the body `Rotation` to the anchor, so the world stays put and movement follows the
  body, not the gun.

The anchor yaw rides in `ViewRotation.Yaw` between frames, so turning rotates aim and view together.

**Hand colliders.** Each hand is a ball of `HandColliderRadius` that sends `Touch`/`UnTouch` to triggers
and `Bump` to movers, as the player pawn. Contacts are tracked in `VRHands`, not in the pawn's `Touching`,
and anything the body already touches is left to the body.

**Touch to pick up.** The same collider classifies unowned `Inventory` actors (`VRHands::Classify` →
`HandTarget::{None, Trigger, Pickup}`) and sends them `Touch`, the path walking over an item uses. A
pawn→item world trace guards against reaching through walls (`Pickup.ValidTouch` does no trace of its
own). It is off on a hand while that hand's wheel is open, and `PickupHands` chooses which hands may grab.
A successful grab (the inventory chain changed, or the item was consumed, hidden or made uncollidable)
pulses that hand.

**Weapon and item wheel.** Hold the wheel button to fan that hand's weapons (or activatable items) into
a circle at the controller, move the hand to an entry, release to select; release at the centre to cancel.
Haptic tick on open and on each new entry. Selection sets `PendingWeapon`/`SelectedItem` on the exact
object. Entries draw as their 3D pickup meshes (lit as `bUnlit`), with an icon billboard as a fallback.
The selected item is drawn on the off hand.

**Aim indicator.** An optional crosshair at the impact point and an optional translucent laser from the
muzzle, both off by default. `UpdateAim` publishes the ray (`GetAimRay`), traced **once per frame** via
`UActor::Trace(bTraceActors=true)`, the native body of the script trace `TraceShot` uses. Range is
`AimTraceRangeUU = 10000`. The crosshair faces the eye, keeps a constant apparent size, and is drawn
without a depth test so it reads on top of the surface it marks. The laser opts into alpha with
`LINE_Transparent`.

**Billboarding.** Anything that faces the player must use `VisibleFrame::HeadLocalToWorld()`, which
combines `ViewRotation` with the per-eye `HeadCoords`. In VR `ViewRotation` is only the body anchor yaw,
so billboarding off it alone makes sprites face wherever the body points. On the desktop `HeadCoords` is
identity.

## Settings

All under `VR` in `~/.config/SurrealEngine/Settings.json`, edited from the launcher's VR tab (see the
comments in `VR/VRSettings.h` for defaults). Unknown keys are kept on save.

- **Session**: `Enabled`, `RenderScale`.
- **Locomotion**: `MovementReference`, `MovementHand`, `MovementDirectionHand`, `TurnMode`,
  `SnapTurnDegrees`, `SmoothTurnDegreesPerSecond`, `StickDeadzone`, `RoomScaleMovement`.
- **Hands**: `WeaponHand`, `MenuPointerHand`, `HudHand`, `HandColliderRadius`, `PickupHands`
  (0 off, 1 off hand only, 2 both; default both).
- **Weapon placement**: `WeaponScalePercent`, `Weapon{Forward,Right,Up}OffsetCm`,
  `Weapon{Pitch,Yaw,Roll}OffsetDegrees` (all offsets 0 = rigidly on the aim pose).
- **Held item placement**: `ItemScalePercent` and the same six `Item*` offsets.
- **Wheel**: `WheelRadiusCm`, `WheelSelectDeadzoneCm`, `WheelEntryScalePercent` (weapons),
  `WheelItemScalePercent` (items), `WheelIconScalePercent` (icon fallback).
- **HUD tablet**: `HudTabletWidthCm`, `HudTabletForearmOffsetCm`, `HudTabletWristOffsetCm`.
- **Aim indicator**: `Crosshair`, `CrosshairSizePercent`, `AimLaser`.
- **Bindings**: `ButtonCommands`, keyed `"<Hand>.<Button>"`.

The environment variable `SE_VR=1`/`0` overrides `Enabled` for one run.

## Testing

There is no unit-test suite. Changes are checked by running the game.

**Unattended (background, no headset).** `fork-tools/se-test.sh` runs the game with the window kept in the
background, window input ignored (`SE_NO_INPUT`), audio to a null sink, and the launcher skipped
(`SE_AUTOLAUNCH=0`):

```
fork-tools/se-test.sh [--vr] [--game "Unreal Tournament GOTY"] [--time 60] [--gdb] -- --url=DmAriza
```

`--vr` starts the Monado simulator (`monado-service`, QWERTY driver) and sets `SE_VR=1`. This exercises the
real OpenXR path: the session must reach `XR_SESSION_STATE_FOCUSED`, and stereo frames are submitted.
Monado's controller poses are static and no buttons are pressed, so behaviour that needs motion or input
(touch, wheel, firing) is checked with temporary env-gated hooks that place or trigger things, removed
before committing. Print from those hooks with `fprintf(stderr, ...)`: the engine log is only written on a
clean exit.

**Headset.** How anything looks, controller feel, haptics and real tracking can only be checked in the
headset. Tests where the player must do something need a long timeout (240 s); the player quits the game
when done.

## Known limitations

- **Swimming and flying** move along `ViewRotation`, which carries the aimed hand during the tick, so in
  those states the player moves where the gun points rather than where the body faces.
- **Arcing projectiles** (Bio Rifle, grenades) read wrong at range: the aim indicator is a straight line,
  while those projectiles fall. Rockets fly straight and are fine.
- **Firing with the hand against a wall** can spawn the projectile on the far side, since `FireOffset` puts
  the shot origin at the hand.
- The HUD tablet is always on the forearm; it cannot be hidden.
- Fire haptics only work in UT (Unreal Gold's weapons do not change `FlashCount`).
- Only the Vulkan render device supports VR.
- **SteamVR on Linux runs at 2/3 rate** (60 fps on a 90 Hz Index, with reprojection filling the gap),
  even though a frame takes about 5 ms CPU. Other apps show the same dropped-frame ratio in
  `vrcompositor.txt`, so the cap comes from SteamVR, not the engine. Measure only with the headset worn:
  off-head, SteamVR reports `shouldRender=false` and throttles further.
