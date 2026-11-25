#pragma once

#include <memory>
#include "Math/vec.h"

class VRSubsystem;
class VRRenderer;
class VRPlayerInput;
class VRHands;
class VRWheel;
class RenderSubsystem;
class UActor;

// The single entry point core engine code uses for VR. Engine owns one for its whole lifetime; until
// Init() succeeds (and whenever VR is disabled, built out or unreachable) every hook is a cheap no-op.
// Core files include only this header.
class VRModule
{
public:
	VRModule();
	~VRModule();

	// Creates the VR runtime connection if the settings ask for VR. Must run before the game window
	// (and with it the render device) is created, because Vulkan instance/device creation depends on it.
	void Init();

	// Tears the runtime session down. Must run while the render device still exists.
	void Shutdown();

	// The subsystem the render device participates with. Never null.
	VRSubsystem* Subsystem() const { return subsystem.get(); }
	bool IsActive() const;

	// Engine hooks
	void OnWindowOpened();
	void Tick(float timeElapsed);
	// Right after PlayerCalcView, before the frame is drawn
	void AfterCalcView();
	// After the player pawn was logged in or a saved one possessed: everything held from the old level goes
	void OnPlayerPossessed();

	// Draws the game frame for the headset (and the 2D layer to the window). Returns false when VR is
	// not active, in which case the caller draws the normal desktop frame.
	bool DrawFrame(RenderSubsystem* render, const vec4& flashScale, const vec4& flashFog);

	// Called by Canvas.DrawActor; returns true when VR drew (or hid) the actor itself.
	bool DrawActor(RenderSubsystem* render, UActor* actor, bool wireframe);

private:
	std::unique_ptr<VRSubsystem> subsystem;
	std::unique_ptr<VRPlayerInput> input;
	std::unique_ptr<VRHands> hands;
	std::unique_ptr<VRWheel> wheel;
	std::unique_ptr<VRRenderer> renderer;
};
