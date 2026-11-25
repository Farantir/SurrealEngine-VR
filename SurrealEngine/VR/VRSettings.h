#pragma once

#include "Utils/JsonValue.h"
#include "VRSubsystem.h"
#include <string>

enum class VRHand
{
	Left,
	Right
};

// Which real-world direction the movement thumbstick is measured against.
enum class VRMovementReference
{
	Controller, // the direction the movement hand's controller points
	Head        // the direction the headset faces
};

// Which hands collect a pickup by touching it. Stored as its number.
enum class VRPickupHands
{
	Off,
	OffHand, // every hand but the weapon hand
	Both
};

enum class VRTurnMode
{
	Snap,   // a flick of the turn stick rotates by SnapTurnDegrees
	Smooth, // holding the turn stick rotates at SmoothTurnDegreesPerSecond
	Off     // turn with the mouse (or your neck) only
};

// The "VR" object in Settings.json, edited from the launcher's VR tab. LauncherSettings owns one of
// these and hands it its JSON object; the keys are unchanged from the original VR fork, so existing
// settings files keep working.
struct VRSettings
{
	// Session
	bool Enabled = false;
	// Percentage of the OpenXR runtime's recommended per-eye resolution to render at.
	int RenderScale = 100;

	// Locomotion. The movement stick is on MovementHand, the turn stick (X turns, Y jumps/crouches) on
	// the other one. MovementDirectionHand is the controller that points the way in Controller mode.
	VRMovementReference MovementReference = VRMovementReference::Controller;
	VRHand MovementHand = VRHand::Left;
	VRHand MovementDirectionHand = VRHand::Left;
	VRTurnMode TurnMode = VRTurnMode::Snap;
	int SnapTurnDegrees = 45;
	int SmoothTurnDegreesPerSecond = 90;
	// [0, 1). Not every runtime applies its own, and a resting stick would otherwise creep.
	float StickDeadzone = 0.15f;
	// Move the pawn so it stays under the headset when the player physically walks.
	bool RoomScaleMovement = true;

	// Hands. WeaponHand holds and aims the weapon and opens the weapon wheel. MenuPointerHand aims the menu
	// laser; its trigger clicks while the menu is open. HudHand carries the HUD tablet.
	VRHand WeaponHand = VRHand::Right;
	VRHand MenuPointerHand = VRHand::Right;
	VRHand HudHand = VRHand::Left;
	// Radius of each hand's collider for triggers, movers and pickups, in Unreal units. Roughly a fist.
	int HandColliderRadius = 6;
	VRPickupHands PickupHands = VRPickupHands::Both;

	// Weapon placement on the weapon hand's aim pose. All zero is the weapon rigidly on the raw pose.
	// First-person meshes are modelled tiny, hence the large default scale.
	int WeaponScalePercent = 500;
	int WeaponForwardOffsetCm = 0;
	int WeaponRightOffsetCm = 0;
	int WeaponUpOffsetCm = 0;
	int WeaponPitchOffsetDegrees = 0;
	int WeaponYawOffsetDegrees = 0;
	int WeaponRollOffsetDegrees = 0;

	// The selected item on the other hand, placed like the weapon. Separate knobs, because item and
	// weapon meshes are unrelated sizes.
	int ItemScalePercent = 500;
	int ItemForwardOffsetCm = 0;
	int ItemRightOffsetCm = 0;
	int ItemUpOffsetCm = 0;
	int ItemPitchOffsetDegrees = 0;
	int ItemYawOffsetDegrees = 0;
	int ItemRollOffsetDegrees = 0;

	// Wheel, in centimetres. The three scales are separate on purpose: pickup meshes of weapons and of
	// items model at unrelated sizes, and the icon fallback is a fixed-size billboard.
	int WheelRadiusCm = 20;
	int WheelSelectDeadzoneCm = 4;
	int WheelEntryScalePercent = 7;
	int WheelItemScalePercent = 15;
	int WheelIconScalePercent = 36;

	// HUD tablet, in centimetres. The height follows the canvas aspect; the forearm offset slides it back
	// from the hand towards the elbow, the wrist offset lifts it off the back of the wrist.
	int HudTabletWidthCm = 18;
	int HudTabletForearmOffsetCm = 18;
	int HudTabletWristOffsetCm = 4;

	// Aim indicator along the weapon hand's shot: a crosshair where it lands and/or a translucent laser.
	bool Crosshair = false;
	int CrosshairSizePercent = 100;
	bool AimLaser = false;

	// What each controller button runs, [hand][button] in VRSubsystem::Button order. Any console command
	// or ini alias works, like a key binding; empty is unbound. "OpenMenu", "RecalibrateHeight",
	// "OpenWeaponWheel" and "OpenItemWheel" are handled natively by VRPlayerInput.
	std::string ButtonCommands[VRSubsystem::HandCount][VRSubsystem::ButtonCount] =
	{
		// Trigger, Grip, A, B, ThumbstickClick, Menu, Trackpad
		{ "ActivateItem", "", "OpenItemWheel", "", "NextWeapon", "", "" },
		{ "Fire", "", "OpenWeaponWheel", "OpenMenu", "NextWeapon", "", "AltFire" },
	};
	static const char* const ButtonNames[VRSubsystem::ButtonCount];

	// Whether this build was compiled with OpenXR at all.
	static bool Available();

	// Enabled, unless the SE_VR environment variable overrides it (1 = on, 0 = off) for this run only.
	bool IsEnabled() const;

	static int HandIndex(VRHand hand) { return hand == VRHand::Left ? VRSubsystem::HandLeft : VRSubsystem::HandRight; }

	void Load(const JsonValue& vr);
	JsonValue Save() const;

private:
	// What was loaded, so keys this build does not know about survive a save.
	JsonValue Loaded = JsonValue::object();
};
