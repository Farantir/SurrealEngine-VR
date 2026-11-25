#pragma once

#include "Math/vec.h"

class RenderSubsystem;
class VRSubsystem;
class VRPlayerInput;

// Draws one game frame for a head-mounted display: the 3D scene once per eye, from the tracked head
// pose, into the render device's eye targets, then the 2D layer (HUD, console, menus) to the desktop
// window. Lives entirely outside RenderSubsystem, which it reaches as a friend.
class VRRenderer
{
public:
	VRRenderer(VRSubsystem* vr, const VRPlayerInput* input) : vr(vr), input(input) {}

	// Returns false (having drawn nothing) when no VR frame can be rendered right now; the caller then
	// draws the normal desktop frame.
	bool DrawFrame(RenderSubsystem* render, const vec4& flashScale, const vec4& flashFog);

private:
	VRSubsystem* vr = nullptr;
	const VRPlayerInput* input = nullptr;
};
