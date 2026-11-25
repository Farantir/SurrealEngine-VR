#pragma once

#include "Math/vec.h"
#include "VRSubsystem.h"

// Drives the player from the headset and motion controllers: thumbstick movement and turning,
// jump/crouch on the turn stick, controller buttons, and walking the pawn so it stays under the headset.
//
// Ticked at the end of Engine::UpdateInput, before the level ticks, so everything written here is seen by
// the same frame's PlayerInput/PlayerTick. Movement goes through the aBaseY/aStrafe axes the keyboard
// drives and turning through ViewRotation like the mouse, so the game's scripts stay in charge.
class VRPlayerInput
{
public:
	explicit VRPlayerInput(VRSubsystem* vr) : vr(vr) {}

	// Overwrites the Joy1..Joy16 bindings with VR's own (VRSettings::ButtonCommands). Call once after the
	// session is active; the stock ini Joy bindings are gamepad-shaped and wrong for hands.
	void ApplyKeybindings();

	void Tick(float timeElapsed);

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

private:
	void UpdateButtons();
	void UpdateMovement(bool allowStick);
	void UpdateTurning(float timeElapsed);
	void UpdateJumpCrouch();
	void ReleaseStickAction();
	void UpdateRoomScale();
	void UpdateHeightCalibration();

	int MovementHand() const;
	int TurnHand() const { return 1 - MovementHand(); }

	VRSubsystem* vr = nullptr;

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
