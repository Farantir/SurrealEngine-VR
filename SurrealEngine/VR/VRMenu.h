#pragma once

#include "Math/vec.h"
#include "Math/rotator.h"
#include "VRSubsystem.h"

class VRPlayerInput;

// The pause menu in VR. While the console has the whole screen, the 2D layer is rendered once per frame
// to the UI canvas and shown on a world-space plane, anchored in front of the player's gaze when the
// menu opens and held there until it closes. The menu pointer hand casts a laser at the plane, and where
// it hits becomes the menu's mouse cursor.
class VRMenu
{
public:
	VRMenu(VRSubsystem* vr, const VRPlayerInput* input) : vr(vr), input(input) {}

	// Size of the UI canvas. 1440 high is the first height at which ResetCanvas' derived UI scale reaches
	// 2 for both Unreal (768) and UT (960), so the menu is drawn large instead of minified. 4:3 is the
	// games' native menu aspect.
	static const int CanvasWidth = 1920;
	static const int CanvasHeight = 1440;

	// Call once per frame while the menu is open, before the eyes are drawn.
	void Update(const VRSubsystem::EyeView eyes[VRSubsystem::EyeCount]);
	// Call on frames the menu is closed, so the next open re-anchors to the gaze.
	void Reset() { Anchored = false; LaserValid = false; }

	// The plane, top-left, top-right, bottom-right, bottom-left, in world space.
	vec3 Corners[4] = {};
	// The camera the eyes are drawn from while the menu is open. Frozen (and levelled) when it opens, so a
	// moving scripted camera does not carry the menu away.
	vec3 CameraLocation = vec3(0.0f);
	Rotator CameraRotation = Rotator(0, 0, 0);

	bool LaserValid = false;
	vec3 LaserStart = vec3(0.0f);
	vec3 LaserEnd = vec3(0.0f);

private:
	void CaptureAnchor(const VRSubsystem::EyeView eyes[VRSubsystem::EyeCount]);
	void UpdateLaser();
	vec3 LocalToWorldDir(const vec3& v) const;

	VRSubsystem* vr = nullptr;
	const VRPlayerInput* input = nullptr;
	bool Anchored = false;
};
