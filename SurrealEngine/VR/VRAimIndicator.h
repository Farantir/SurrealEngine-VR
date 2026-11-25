#pragma once

class RenderSubsystem;
class VRPlayerInput;

// The optional aim indicator along the weapon hand's shot (VRPlayerInput::GetAimRay): a crosshair at the
// impact point, drawn on top of the geometry it marks, and a translucent laser from the muzzle.
class VRAimIndicator
{
public:
	explicit VRAimIndicator(const VRPlayerInput* input) : input(input) {}

	// After DrawScene, while the eye's MainFrame is set up. Leaves that scene node set.
	void Draw(RenderSubsystem* render);

private:
	void DrawLaser(RenderSubsystem* render);
	void DrawCrosshair(RenderSubsystem* render);

	const VRPlayerInput* input = nullptr;
};
