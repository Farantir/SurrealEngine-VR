#include "Precomp.h"
#include "VRHud.h"
#include "VRMenu.h"
#include "VRPlayerInput.h"
#include "VRSettings.h"
#include "LauncherSettings.h"
#include "Math/coords.h"

bool VRHud::Update(const vec3& cameraLocation, const Rotator& cameraRotation)
{
	const VRSettings& settings = LauncherSettings::Get().VR;
	const VRSubsystem::ControllerState& hand = vr->GetController(VRSettings::HandIndex(settings.HudHand));
	if (!hand.PoseValid)
		return false;

	Coords rotation = Coords::Rotation(cameraRotation);
	auto toWorld = [&](const vec3& v) { return rotation.XAxis * v.x + rotation.YAxis * v.y + rotation.ZAxis * v.z; };

	// The canvas runs along the forearm (towards the fingers) and across it. The axes mirror between the
	// hands so the canvas reads the right way up on either wrist.
	float side = settings.HudHand == VRHand::Left ? 1.0f : -1.0f;
	vec3 forward = normalize(toWorld(hand.Forward));
	vec3 right = forward * side;
	vec3 up = normalize(toWorld(hand.Right)) * -side;
	vec3 back = normalize(toWorld(hand.Up));

	const float cmToUnits = 0.01f * MetersToUnrealUnits;
	float width = settings.HudTabletWidthCm * cmToUnits;
	float height = width * (float)VRMenu::CanvasHeight / (float)VRMenu::CanvasWidth;

	vec3 position = cameraLocation + toWorld(input->RemoveRoomScaleOffset(hand.Position));
	vec3 center = position + back * (settings.HudTabletWristOffsetCm * cmToUnits) - forward * (settings.HudTabletForearmOffsetCm * cmToUnits);
	vec3 halfRight = right * (width * 0.5f);
	vec3 halfUp = up * (height * 0.5f);
	Corners[0] = center - halfRight + halfUp;
	Corners[1] = center + halfRight + halfUp;
	Corners[2] = center + halfRight - halfUp;
	Corners[3] = center - halfRight - halfUp;
	return true;
}
