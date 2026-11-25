#pragma once

#include "Math/vec.h"
#include "Math/rotator.h"
#include "VRSubsystem.h"

class VRHands;
class VRWheel;

// Drives the player from the headset and motion controllers: thumbstick movement and turning,
// jump/crouch on the turn stick, controller buttons, and walking the pawn so it stays under the headset.
//
// Ticked at the end of Engine::UpdateInput, before the level ticks, so everything written here is seen by
// the same frame's PlayerInput/PlayerTick. Movement goes through the aBaseY/aStrafe axes the keyboard
// drives and turning through ViewRotation like the mouse, so the game's scripts stay in charge.
//
// Aim is split from the view. The view already follows the headset, so ViewRotation is free to carry the
// weapon hand's aim through the tick (UpdateAim, so script AdjustAim fires down the hand's ray), and
// OverrideViewAfterCalcView puts the camera, ViewRotation and body Rotation back on the body yaw anchor
// once PlayerCalcView has run. The anchor yaw rides in ViewRotation.Yaw between frames.
class VRPlayerInput
{
public:
	VRPlayerInput(VRSubsystem* vr, const VRHands* hands, VRWheel* wheel) : vr(vr), hands(hands), wheel(wheel) {}

	// Overwrites the Joy1..Joy16 bindings with VR's own (VRSettings::ButtonCommands). Call once after the
	// session is active; the stock ini Joy bindings are gamepad-shaped and wrong for hands.
	void ApplyKeybindings();

	void Tick(float timeElapsed);

	// Restores the view and body to the anchor yaw after PlayerCalcView, if UpdateAim redirected aim.
	void OverrideViewAfterCalcView();

	static int WeaponHandIndex();

	// Strips what room-scale walking has already applied by moving the pawn (horizontal) and the
	// calibrated standing height (vertical) from a play-space position, leaving only the offset relative
	// to the camera. The eyes and everything placed from a controller pose must go through this, or they
	// drift apart as the player walks around the room.
	vec3 RemoveRoomScaleOffset(const vec3& playSpacePosition) const
	{
		return vec3(playSpacePosition.x - AppliedHeadXY.x, playSpacePosition.y - AppliedHeadXY.y, playSpacePosition.z - HeadZOffset);
	}

	// Re-anchors standing height on the current head height. Applied automatically on the first head
	// pose; also bindable as the "RecalibrateHeight" button command.
	void RecalibrateHeight() { HasHeadZReference = false; }

	// Whether the console/menu has taken the whole screen.
	static bool IsMenuOpen();

	// The weapon hand's shot this frame, traced once by UpdateAim for the aim indicator. Only valid on
	// frames the hand aims (a weapon, a tracked pose, no menu or wheel).
	struct AimRay
	{
		vec3 Origin = vec3(0.0f);
		vec3 Direction = vec3(1.0f, 0.0f, 0.0f);
		float Length = 0.0f;
		bool Valid = false;
		bool Hit = false;
	};
	const AimRay& GetAimRay() const { return CurrentAimRay; }

	static constexpr float AimTraceRangeUU = 10000.0f;

private:
	void UpdateButtons();
	void UpdateMovement(bool allowStick);
	void UpdateTurning(float timeElapsed);
	void UpdateAim();
	void UpdateFireHaptics();
	void UpdateJumpCrouch();
	void ReleaseStickAction();
	void UpdateRoomScale();
	void UpdateHeightCalibration();

	int MovementHand() const;
	int TurnHand() const { return 1 - MovementHand(); }

	VRSubsystem* vr = nullptr;
	const VRHands* hands = nullptr;
	VRWheel* wheel = nullptr;

	// The body yaw captured by UpdateAim this frame, for OverrideViewAfterCalcView to restore
	Rotator AimAnchor = Rotator(0, 0, 0);
	bool AimAnchorValid = false;
	AimRay CurrentAimRay;

	// A shot is a FlashCount change on the same weapon; compared by identity only, never dereferenced
	const void* LastFlashWeapon = nullptr;
	int LastFlashCount = -1;

	vec2 AppliedHeadXY = vec2(0.0f);
	bool HasHeadReference = false;
	float HeadZOffset = 0.0f;
	bool HasHeadZReference = false;

	bool ButtonWasDown[VRSubsystem::HandCount][VRSubsystem::ButtonCount] = {};
	// Whether the pointer trigger's press went to the menu as a click, so its release goes the same way
	// even if the click closed the menu.
	bool PointerTriggerIsMenuClick = false;
	// Snap turn and jump fire once per flick, not every frame the stick is held over.
	bool SnapTurnArmed = true;
	bool JumpArmed = true;
	enum class StickAction { None, Jump, Crouch };
	StickAction StickActionHeld = StickAction::None;
};
