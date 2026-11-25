#include "Precomp.h"
#include "VRModule.h"
#include "VRSubsystem.h"
#include "VRRenderer.h"
#include "VRPlayerInput.h"
#include "VRHands.h"
#include "VRWheel.h"
#include "LauncherSettings.h"
#include "Utils/Logger.h"

VRModule::VRModule() : subsystem(std::make_unique<NullVRSubsystem>())
{
}

VRModule::~VRModule()
{
}

void VRModule::Init()
{
	const LauncherSettings& settings = LauncherSettings::Get();
	if (!settings.VR.IsEnabled())
		return;

	if (settings.RenderDevice.Type != RenderDeviceType::Vulkan)
	{
		LogMessage("VR: requires the Vulkan render device - continuing without VR");
		return;
	}

	subsystem = VRSubsystem::Create(true, settings.VR.RenderScale);
	hands = std::make_unique<VRHands>(subsystem.get());
	wheel = std::make_unique<VRWheel>(subsystem.get(), hands.get());
	input = std::make_unique<VRPlayerInput>(subsystem.get(), hands.get(), wheel.get());
	renderer = std::make_unique<VRRenderer>(subsystem.get(), input.get(), hands.get(), wheel.get());
}

void VRModule::Shutdown()
{
	renderer.reset();
	input.reset();
	wheel.reset();
	hands.reset();
	subsystem = std::make_unique<NullVRSubsystem>();
}

bool VRModule::IsActive() const
{
	return subsystem->IsActive();
}

void VRModule::OnWindowOpened()
{
	if (!IsActive())
		return;
	LogMessage("VR: session active");
	// Not next to LoadKeybindings: the session only becomes active once the render device exists
	input->ApplyKeybindings();
}

void VRModule::Tick(float timeElapsed)
{
	if (!IsActive())
		return;
	subsystem->SyncInput();
	input->Tick(timeElapsed);
}

void VRModule::AfterCalcView()
{
	if (!IsActive())
		return;
	input->OverrideViewAfterCalcView();
	hands->Tick(*input, *wheel);
}

void VRModule::OnPlayerPossessed()
{
	if (hands)
		hands->Reset();
	if (wheel)
		wheel->Close();
}

bool VRModule::DrawFrame(RenderSubsystem* render, const vec4& flashScale, const vec4& flashFog)
{
	return renderer && IsActive() && renderer->DrawFrame(render, flashScale, flashFog);
}

bool VRModule::DrawActor(RenderSubsystem* render, UActor* actor, bool wireframe)
{
	return renderer && IsActive() && renderer->DrawActor(render, actor, wireframe);
}
