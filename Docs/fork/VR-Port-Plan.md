# VR port plan (working doc, delete when the port is done)

The `vr` branch rebuilds the VR work from the frozen tag `vr-legacy` on top of `origin/master`, as a
small stack of commits that is rebased onto upstream regularly. `vr-legacy` mixed VR with non-VR fixes
that have since landed upstream in different form; only VR code is ported.

Reference for behaviour: `git show vr-legacy:Docs/VR.md`. Reference for code: `git show vr-legacy:<path>`,
and `git diff eb035dd9 vr-legacy -- <path>` (eb035dd9 = where legacy forked from upstream). The legacy
diff to core files also contains non-VR save/travel/collision/lighting changes: **do not port those**.

## Branches

- `master` mirrors `origin/master` (never commit to it).
- `vr` = `origin/master` + VR stack. Default branch on the fork. Updated with
  `git fetch origin && git rebase origin/master` (rerere is on), then force-pushed to `fork/vr`.
- Non-VR fixes go on their own branch off `origin/master` as upstream PR candidates, never into `vr`.

## Modularity rules

Goal: upstream rebases conflict only on a few hook lines.

1. All VR logic lives in **new files**: `SurrealEngine/VR/*`, `UI/Launcher/VRSettingsPage.*`,
   `RenderDevice/Vulkan/VulkanRenderDeviceVR.cpp`. New code in new files never conflicts.
2. Core files get **hooks only**: a call, a forward declaration, a member, a `friend`. No VR algorithms
   in `RenderSubsystem.cpp`, `Engine.cpp`, `VulkanRenderDevice.cpp`, `LauncherSettings.cpp`.
3. **One façade.** `Engine` owns a single `std::unique_ptr<VRModule> vr` (`VR/VRModule.h`). It owns
   `VRSubsystem` (OpenXR or Null), `VRPlayerInput`, `VRHands`, `VRWheel`, `VRRenderer`. Core code
   includes only `VR/VRModule.h` and calls its methods; it never sees the parts.
   `VRModule` always exists; when VR is inactive every hook is a cheap no-op.
4. No `#ifdef USE_OPENXR` outside `VR/` (and CMake). The Null subsystem handles "built without VR".
5. `ENABLE_OPENXR` CMake option (default ON). OFF must build and run as plain upstream.
6. Generic engine changes VR needs (useful without VR) are separate commits at the bottom of the
   stack, written so they could be sent upstream on their own.
7. Every commit builds; the desktop game runs unchanged with VR off.
8. Commit messages: short, imperative, no bug IDs, no AI/Claude references, no Co-Authored-By.

## Hook surface (target)

| Core file | Hook |
| --- | --- |
| `CMakeLists.txt` | option, FetchContent OpenXR loader, VR source list |
| `Engine.h/.cpp` | `vr` member; create in `Run`; `vr->OnWindowOpened()`; `vr->Tick(dt)` in `UpdateInput`; `vr->AfterCalcView()` after `PlayerCalcView`; `vr->OnPlayerPossessed()` after login |
| `GameWindow`, `RenderDevice::Create` | pass `VRSubsystem*` through so Vulkan can create an OpenXR-compatible instance/device |
| `RenderDevice.h` | small virtual VR interface (eye frames, UI canvas frame, textured 3D quad), default no-op; `FSceneNode::UseProvidedProjection` |
| `VulkanRenderDevice.h/.cpp` | members + minimal hooks in ctor/`Lock`/`SetSceneNode`; implementations in `VulkanRenderDeviceVR.cpp` |
| `RenderSubsystem.h/.cpp` | `friend class VRRenderer;` and one branch in `DrawGame` that hands the frame to `VRRenderer` |
| `RenderCanvas.cpp`, `RenderScene.cpp`, `VisibleFrame` | minimal per-eye hooks (skip PreRender/PostRender per eye, weapon-in-hand `DrawActor` override, `HeadCoords` billboarding) |
| `LauncherSettings.h/.cpp` | `VRSettings VR;` member, load/save delegated to `VR/VRSettings.cpp` |
| `LauncherWindow.cpp` | add the VR tab |

## Commit stack (in order)

Generic, upstreamable:
1. `RotatorFromForwardUp` in `Math/coords.h`
2. `FSceneNode::UseProvidedProjection` (asymmetric projections)
3. `Draw3DLine` honours alpha (premultiply) in every backend
4. `HeadCoords` on `VisibleFrame` for billboarding (identity on desktop)
5. Launcher `ScrollWidget` scrollbar, if upstream still lacks one
6. Any `SurrealGPU` builder / `DescriptorSetManager` helpers the VR Vulkan path needs

Dev tooling:
7. `SE_AUTOLAUNCH=<index>` env var skips the launcher (calls `GameFolderSelection::UpdateList()` first)

VR:
8. Build: `ENABLE_OPENXR` option + OpenXR loader; `VRSubsystem` base + Null; `VRSettings`; `VRModule` façade wired into `Engine` (no behaviour yet)
9. OpenXR subsystem: instance/session, Vulkan instance/device participation
10. Stereo rendering + head tracking (Vulkan eye targets, `VRRenderer::DrawGame`)
11. Launcher VR tab (Session group: Enabled, RenderScale); later commits extend it with their group
12. Input foundation, locomotion, turning, jump/crouch, button mapping/keybindings, height recalibration
13. Pause menu on a world plane + pointer laser
14. Wrist HUD tablet
15. Hands + hand colliders (triggers, movers)
16. Hand aim + muzzle-origin fire, weapon in hand, fire haptics, charging-weapon fix
17. Weapon/item wheel incl. pickup-mesh materials (forced `bUnlit`, orientation), active item on off hand
18. Touch to pick up
19. Aim indicator: crosshair (drawn on top) + laser
20. `Docs/VR.md`, README fork section

## Parts (one agent each, ~150 tool calls)

- **A**: commits 1–4, 6–11 (desktop must still work; VR session verified by the user in headset)
- **B**: 12–14
- **C**: 15–17
- **D**: 18–20, 5 if needed, final pass on hook surface size

Each part ends with a report: commits, `git diff --stat origin/master..vr -- <core files>`, open risks.

## Status

- [x] `vr-legacy` tag pushed to fork, `vr` branch created, rerere on
- [x] fork docs moved to `Docs/fork/`
- [x] Part A (stack items 1-4, 6-11). Verified on Monado: session reaches FOCUSED and submits
  stereo frames in DmAriza; the desktop build reaches the level with audio. Deviations:
  - The OpenXR input actions came along inside OpenXRSubsystem (they are only polled by
    `VRModule::Tick`; nothing consumes them yet).
  - In VR the 2D layer (HUD, console, menus) is drawn once per frame to the desktop window
    over a black world. Part B replaces this with the UI canvas.
  - Dev tooling was added: `SE_AUTOLAUNCH`, `SE_NO_INPUT`, `SE_VR` and `fork-tools/se-test.sh`.
  - VR sources are listed in `SurrealEngine/VR/VR.cmake` (this includes `VulkanRenderDeviceVR.cpp`
    and the launcher's `VRSettingsPage`). `VRSettings::Available()` replaces the legacy
    `#ifdef` in the launcher page.
- [x] Part B (stack items 12-14). Verified on Monado (static controller poses): FOCUSED and
  stereo frames, the HUD tablet and menu plane draw paths run, the laser hits the plane and moves
  the cursor; the desktop build is unchanged. Not verified: how anything looks, and closing the
  menu back to the HUD (a second Escape left the Unreal menu open). Deviations:
  - `DescriptorSetManager::GetViewArrayIndex` (binding a render target view) is its own commit
    in the middle of the stack.
  - `RenderSubsystem::ResetCanvas` takes an optional UI scale boost, so the HUD stays legible
    on the small tablet.
  - The desktop window always mirrors the UI canvas; the 2D-over-black path is gone.
  - `OpenWeaponWheel`/`OpenItemWheel` are accepted as button commands but do nothing until
    Part C.
  - The `OnPlayerPossessed`/`AfterCalcView` hooks were not needed yet.
- [x] Part C (stack items 15-17). Verified on Monado (static poses) with temporary hooks: FOCUSED
  throughout; the hand tick runs every frame; aim redirects ViewRotation and solves FireOffset, and
  the view is restored after PlayerCalcView; the weapon-in-hand override runs and restores the actor;
  fire haptics fire per shot in UT99; a forced-open weapon wheel (UT99) and item wheel (Unreal) list
  entries and draw their meshes with bUnlit restored; the off-hand item draws. The charging fix was
  checked A/B (the dispersion pistol's alt fire charges with it, fires at once without). Desktop
  firing is unchanged on both games. Not verified: anything visual, the icon fallback, trigger and
  mover contacts, wheel selection. Deviations:
  - The input-ordering fix is the first commit of the part (it is generic).
  - `Canvas.DrawActor` has a single hook, `engine->vr->DrawActor(...)`, which draws (or hides) the
    held weapon itself. Mesh overrides share `VR/VRActorDraw.*`; the wheel draws from
    `VR/VRWheelRenderer.*`.
  - `VRHands` only knows triggers and movers; `HandTarget::Pickup`, `PickupHands` and the grab haptic
    come with touch pickup in Part D. The aim ray (`AimRay`) also waits for the aim indicator.
  - Fire haptics read `FlashCount`, which Unreal Gold's weapons never change, so they only pulse in UT.
- [x] Part D (stack items 18-20; item 5 not needed, upstream's ScrollWidget already has a scrollbar).
  Verified on Monado (static poses) with temporary hooks: FOCUSED throughout; a pickup teleported into the
  left hand gets its Touch from the hand and the grab is detected (ammo; weapons landing inside the body
  cylinder are taken by the body, as intended); the aim ray is traced once per frame (traces = frames)
  and the laser and crosshair draw once per eye, hitting at about 450 UU. Desktop (VR off) reaches the
  level on Unreal Gold and UT99. `ENABLE_OPENXR=OFF` builds and runs with `SE_VR=1` forced. Not verified:
  anything visual, the wall guard, the wheel gate and `PickupHands` modes, haptics. Deviations:
  - The `Draw3DLine` alpha is now opt-in (`LINE_Transparent`); plain lines stay opaque as upstream. The
    `fixup!` commit sits before the aim indicator commit, because the laser uses the new flag.
  - The aim indicator draws from `VR/VRAimIndicator.*`, called by `VRRenderer`.
  - `VRHands::Tick` takes the wheel, for the pickup gate.
  - No core-file leaks found; `VisibleFrame::ViewSetup` carries only generic view data.

## Next session (handover, 2026-11-25)

The port is complete: 30 commits on `vr`, every one builds, verified on Monado; nothing pushed yet.
The current binary is deployed to both `build/Unreal Gold/System/` and `build/Unreal Tournament GOTY/System/`.

1. The user works through `Docs/fork/VR-Headset-Tests.md` in the headset. Fix what fails, as new
   commits (or `fixup!` commits squashed with `GIT_SEQUENCE_EDITOR=: git rebase -i --autosquash origin/master`).
2. Then: drop the four "Mark Part X of the VR port done" commits, delete this file in the same step,
   push `vr` to `fork` (`git push -u fork vr`), and the user makes `vr` the default branch on GitHub.
3. Optional: send the generic commits upstream as PRs (RotatorFromForwardUp, provided projection,
   Draw3DLine opt-in alpha, VisibleFrame ViewSetup, Vulkan device-by-handle, the input-button ordering
   fix). Each one upstream shrinks the fork's rebase surface; ViewSetup (~170 lines in VisibleFrame)
   is the biggest conflict risk.
4. Ongoing: `git fetch origin && git rebase origin/master` (rerere on), rebuild, `fork-tools/se-test.sh --vr`,
   then `git push --force-with-lease fork vr`.

Testing default: `fork-tools/se-test.sh [--vr] [--game "Unreal Tournament GOTY"] [--time N] -- --url=<map>`
(background window via `kwin-bg`, no input, null audio sink, Monado qwerty for VR). Headset only for user tests.
