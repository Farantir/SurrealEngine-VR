#pragma once

#include "Math/vec.h"
#include "RenderDevice/RenderDevice.h"
#include "VRSubsystem.h"
#include "VRHud.h"
#include "VRMenu.h"
#include "VRWheelRenderer.h"
#include "VRAimIndicator.h"

class RenderSubsystem;
class VRPlayerInput;
class VRHands;
class VRWheel;
class UActor;

// Draws one game frame for a head-mounted display: the 3D scene once per eye, from the tracked head
// pose, into the render device's eye targets. The 2D layer goes to the UI canvas, which is shown on the
// HUD tablet on a wrist (VRHud) in play, or on a world-space plane while the menu is open (VRMenu). The
// desktop window mirrors that canvas.
// Lives entirely outside RenderSubsystem, which it reaches as a friend.
class VRRenderer
{
public:
	VRRenderer(VRSubsystem* vr, const VRPlayerInput* input, const VRHands* hands, const VRWheel* wheel)
		: vr(vr), input(input), hands(hands), wheel(wheel), menu(vr, input), hud(vr, input), wheelRenderer(wheel), aimIndicator(input) {}

	// Returns false (having drawn nothing) when no VR frame can be rendered right now; the caller then
	// draws the normal desktop frame.
	bool DrawFrame(RenderSubsystem* render, const vec4& flashScale, const vec4& flashFog);

	// Canvas.DrawActor while an eye is drawn: the player's first-person weapon is drawn on the weapon hand
	// instead of where the game placed it. Returns false for the normal draw.
	bool DrawActor(RenderSubsystem* render, UActor* actor, bool wireframe);

private:
	// Runs the 2D layer (PreRender/PostRender) once into the UI canvas. Opaque clears to black; otherwise
	// the canvas is transparent wherever nothing is drawn.
	bool DrawUICanvas(RenderSubsystem* render, bool opaque);
	void DrawMenuEye(RenderSubsystem* render, const VRSubsystem::EyeView& eye);
	void DrawHudEye(RenderSubsystem* render, const VRSubsystem::EyeView& eye);
	// A small V on each tracked hand, pointing along its aim, coloured per hand
	void DrawHandMarkers(RenderSubsystem* render);
	// The selected inventory item, held in the hand that is not the weapon hand
	void DrawActiveItem(RenderSubsystem* render);
	void DrawDesktopMirror(RenderSubsystem* render, const vec4& flashScale, const vec4& flashFog);

	// A scene node for drawing into an eye from the given camera
	void SetupEyeNode(SceneNode& node, const VRSubsystem::EyeView& eye, const vec3& cameraLocation, const Rotator& cameraRotation) const;

	VRSubsystem* vr = nullptr;
	const VRPlayerInput* input = nullptr;
	const VRHands* hands = nullptr;
	const VRWheel* wheel = nullptr;
	VRMenu menu;
	VRHud hud;
	VRWheelRenderer wheelRenderer;
	VRAimIndicator aimIndicator;

	// Set while the scene and overlays of an eye are drawn
	bool DrawingEye = false;

	// The device keeps the scene node pointer until Unlock, so these outlive the draw call
	SceneNode MenuNode;
	SceneNode HudNode;
	SceneNode MirrorNode;
};
