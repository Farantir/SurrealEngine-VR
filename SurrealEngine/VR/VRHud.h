#pragma once

#include "Math/vec.h"
#include "Math/rotator.h"
#include "VRSubsystem.h"

class VRPlayerInput;

// The HUD tablet: the game's 2D layer (the UI canvas) placed on the back of a forearm, in front of the
// wrist of VRSettings::HudHand, so it is read by raising the arm like a watch.
class VRHud
{
public:
	VRHud(const VRSubsystem* vr, const VRPlayerInput* input) : vr(vr), input(input) {}

	// Places the tablet from the current controller pose, relative to the given camera. Returns false
	// when the hand is not tracked; nothing should be drawn then.
	bool Update(const vec3& cameraLocation, const Rotator& cameraRotation);

	// World space, clockwise from the top left, matching the canvas UVs
	vec3 Corners[4];

private:
	const VRSubsystem* vr = nullptr;
	const VRPlayerInput* input = nullptr;
};
