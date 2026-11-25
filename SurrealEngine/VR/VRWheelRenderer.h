#pragma once

#include "Math/vec.h"

class RenderSubsystem;
class UInventory;
class VRWheel;

// Draws the open weapon/item wheel into the current eye: each entry as its 3D pickup mesh, or as its
// icon when it has none, plus a small cross at the centre.
class VRWheelRenderer
{
public:
	explicit VRWheelRenderer(const VRWheel* wheel) : wheel(wheel) {}

	// After DrawScene, while the eye's MainFrame is set up. Leaves that scene node set.
	void Draw(RenderSubsystem* render);

	// A camera-facing billboard of the item's icon, a fixed physical size scaled by WheelIconScalePercent
	static void DrawItemIcon(RenderSubsystem* render, UInventory* item, const vec3& position, bool highlighted);

private:
	void DrawEntryMesh(RenderSubsystem* render, UInventory* item, const vec3& position, const vec3& forward, const vec3& up, int scalePercent, bool highlighted);
	void DrawCenterMarker(RenderSubsystem* render);

	const VRWheel* wheel = nullptr;
};
