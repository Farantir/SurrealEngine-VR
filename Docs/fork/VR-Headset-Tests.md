# VR headset tests (branch `vr`)

The binary in `build/Unreal Gold/System/` and `build/Unreal Tournament GOTY/System/` is the current `vr` build.
Enable VR in the launcher's VR tab. Tick each box, and note anything that fails underneath it.
For crashes, the log is `~/.config/SurrealEngine/SE-Log-LastRun.txt` (written on a clean exit only); otherwise run `coredumpctl list SurrealEngine`.
A SIGSEGV on quit in `~VulkanRenderDevice` (AMD RADV) is a known pre-existing bug and can be ignored.

Default buttons: Trigger = fire (weapon hand) / use the item (off hand), A = wheel, B = menu (weapon hand),
thumbstick click = next weapon, trackpad = alt-fire (Index, weapon hand).

## 1. Image
- [ ] Image is upright, correctly oriented, and the stereo depth feels right (no cross-eyed or doubled view)
- [ ] Head rotation and head movement track without lag or drift
- [ ] Sky, mirrors and warp zones look right in both eyes
- [ ] Coronas / light flares are sized sensibly (suspected wrong)
- [ ] Brightness is acceptable (gamma/brightness are known not to apply in the headset)

## 2. Movement
- [ ] Stick movement with `MovementReference` = Controller goes where the controller points
- [ ] Stick movement with `MovementReference` = Head goes where the head points
- [ ] Snap turn (45°) works
- [ ] Smooth turn (90°/s) works
- [ ] Turn stick up = jump, down = crouch
- [ ] No creep at rest (deadzone)
- [ ] Walking around the room: the view stays with the pawn and does not drift away from it
- [ ] The height recalibration binding works

## 3. Pause menu
- [ ] B opens the menu as a plane in front of you (~1.5 m away, ~2.2 m wide)
- [ ] The laser starts at the controller and lines up with it
- [ ] The cursor sits where the laser hits the plane
- [ ] Trigger clicks menu items
- [ ] **Closing the menu returns to the HUD** (not testable in the background)
- [ ] Switching `MenuPointerHand` moves the laser to the other hand
- [ ] The intro / cinematic camera: the menu plane does not drift while the camera moves

## 4. Wrist HUD
- [ ] The tablet is on the left wrist, upright with the arm raised, and readable
- [ ] Forearm offset (18 cm) and wrist offset (4 cm) feel right
- [ ] It never disappears (back-face culling) when the wrist turns
- [ ] `HudHand` = Right: it is on the right wrist and upright (never tested on hardware, not even in legacy)

## 5. Weapon and aiming
- [ ] The gun sits in the hand at a sensible size (500%)
- [ ] It points where the hand marker (V shape) points
- [ ] Shots start at the muzzle and land where the hand points
- [ ] The view does not swing with the gun
- [ ] Walking follows the body, not the gun
- [ ] Snap turn turns aim and view together
- [ ] Charging weapons charge: dispersion pistol alt-fire (Unreal); flak / bio rifle alt-fire (UT)
- [ ] UT99: a haptic pulse on each shot, including held auto-fire (Unreal Gold has none, by design)

## 6. Weapon and item wheels
- [ ] Hold A on the weapon hand: the wheel opens, faces you, entries are side-on, upright and **lit**
- [ ] A haptic tick on open and on each entry crossing
- [ ] Release on an entry selects that weapon; release in the centre cancels
- [ ] The held weapon is hidden only while the weapon wheel is open
- [ ] Hold A on the off hand: items show top-down, upright and lit
- [ ] Release selects the item; it then rides the off hand; the off-hand trigger activates it
- [ ] The off-hand item is hidden only while the item wheel is open
- [ ] UT99 deathmatch: before the first fire press (spectating) the wheel is empty; expected

## 7. Touch
- [ ] Reaching into a trigger fires it once (not every frame)
- [ ] Pushing a mover button with the hand works
- [ ] Picking up a weapon, ammo, health and armour with **each** hand, with a pulse on each grab
- [ ] A refused pickup (e.g. full health) does not re-trigger while the hand stays inside it
- [ ] `PickupHands` = Off: no hand grabs
- [ ] `PickupHands` = off hand only: the weapon hand does not grab
- [ ] With a wheel open, that hand does not grab a pickup it rests in
- [ ] Reaching through a thin wall at an item on the other side does not grab it

## 8. Aim indicator (off by default; enable in the launcher)
- [ ] Crosshair sits at the impact point and faces the eye at any head tilt
- [ ] It keeps its size at range and draws on top of the geometry
- [ ] It disappears when aiming at the sky
- [ ] `CrosshairSizePercent` scales it
- [ ] The aim laser is translucent red, starts just ahead of the muzzle and ends at the impact point or full range
- [ ] Shots land where the laser and crosshair show (arcing projectiles are a known exception)

## 9. Launcher VR tab
- [ ] Every group lays out cleanly and scrolls: Session, Locomotion, Hands, HUD tablet, Controller buttons, Weapon placement, Active item placement, Weapon and item wheel, Aim indicator
- [ ] Changed values save and survive a restart

## 10. Desktop (VR off)
- [ ] Unreal Gold and UT99 play normally with VR disabled
- [ ] 3D lines drawn by scripts/debug stay opaque
