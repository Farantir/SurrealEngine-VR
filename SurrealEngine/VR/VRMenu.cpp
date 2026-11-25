#include "Precomp.h"
#include "VRMenu.h"
#include "VRPlayerInput.h"
#include "VRSettings.h"
#include "Engine.h"
#include "LauncherSettings.h"
#include "Math/coords.h"
#include "Packages/Engine/UViewport.h"
#include "Packages/Extension/Windows/UWindow.h"
#include "Packages/Extension/Windows/TabGroup/URootWindow.h"
#include <algorithm>
#include <cmath>

namespace
{
	const float PlaneDistance = 1.5f * MetersToUnrealUnits;
	const float PlaneWidth = 2.2f * MetersToUnrealUnits;
}

vec3 VRMenu::LocalToWorldDir(const vec3& v) const
{
	Coords rotation = Coords::Rotation(CameraRotation);
	return rotation.XAxis * v.x + rotation.YAxis * v.y + rotation.ZAxis * v.z;
}

void VRMenu::Update(const VRSubsystem::EyeView eyes[VRSubsystem::EyeCount])
{
	// Anchored once per menu session; a dropped VR frame does not reset it, so the plane never jumps
	if (!Anchored)
	{
		CaptureAnchor(eyes);
		Anchored = true;
	}
	UpdateLaser();
}

void VRMenu::CaptureAnchor(const VRSubsystem::EyeView eyes[VRSubsystem::EyeCount])
{
	// Levelled: a scripted camera may be pitched or rolled, which is not how a person holds their head,
	// and freezing that tilt would leave the menu looking rotated.
	CameraLocation = engine->CameraLocation;
	CameraRotation = Rotator(0, engine->CameraRotation.Yaw, 0);

	vec3 localPos = input->RemoveRoomScaleOffset((eyes[0].Position + eyes[1].Position) * 0.5f);
	vec3 gaze = normalize(LocalToWorldDir(normalize(eyes[0].Forward + eyes[1].Forward)));
	vec3 eyePos = CameraLocation + LocalToWorldDir(localPos);

	// Square on to the gaze (pitch included) but never rolled: right is always horizontal
	vec3 right = cross(vec3(0.0f, 0.0f, 1.0f), gaze);
	if (length(right) < 0.01f)
		right = LocalToWorldDir(vec3(0.0f, 1.0f, 0.0f));
	right = normalize(right);
	vec3 up = cross(gaze, right);

	const float planeHeight = PlaneWidth * (float)CanvasHeight / (float)CanvasWidth;
	vec3 center = eyePos + gaze * PlaneDistance;
	vec3 halfRight = right * (PlaneWidth * 0.5f);
	vec3 halfUp = up * (planeHeight * 0.5f);
	Corners[0] = center - halfRight + halfUp;
	Corners[1] = center + halfRight + halfUp;
	Corners[2] = center + halfRight - halfUp;
	Corners[3] = center - halfRight - halfUp;
}

void VRMenu::UpdateLaser()
{
	LaserValid = false;

	const VRSubsystem::ControllerState& controller = vr->GetController(VRSettings::HandIndex(LauncherSettings::Get().VR.MenuPointerHand));
	if (!controller.PoseValid)
		return;

	vec3 rayOrigin = CameraLocation + LocalToWorldDir(input->RemoveRoomScaleOffset(controller.Position));
	vec3 rayDir = LocalToWorldDir(controller.Forward);
	if (length(rayDir) < 0.0001f)
		return;
	rayDir = normalize(rayDir);

	// u runs left to right, v top to bottom, like the cursor
	vec3 planeOrigin = Corners[0];
	vec3 uEdge = Corners[1] - planeOrigin;
	vec3 vEdge = Corners[3] - planeOrigin;
	vec3 normal = normalize(cross(uEdge, vEdge));

	float denom = dot(rayDir, normal);
	if (std::abs(denom) < 0.0001f)
		return;
	float t = dot(planeOrigin - rayOrigin, normal) / denom;
	if (t <= 0.0f)
		return;

	vec3 hit = rayOrigin + rayDir * t;
	vec3 relative = hit - planeOrigin;
	float u = std::clamp(dot(relative, uEdge) / dot(uEdge, uEdge), 0.0f, 1.0f);
	float v = std::clamp(dot(relative, vEdge) / dot(vEdge, vEdge), 0.0f, 1.0f);

	// The beam goes all the way to where the hand points; the cursor is clamped onto the menu
	LaserStart = rayOrigin;
	LaserEnd = hit;
	LaserValid = true;

	// Script (UWindow) menus read WindowsMouseX/Y in frame coordinates: canvas pixels divided by the UI
	// scale ResetCanvas derives for the canvas.
	int vertResolution = engine->LaunchInfo.ue1Version < 400 ? 768 : 960;
	int uiScale = std::max((CanvasHeight + vertResolution / 2) / vertResolution, 1);
	if (engine->viewport)
	{
		engine->viewport->WindowsMouseX() = u * CanvasWidth / (float)uiScale;
		engine->viewport->WindowsMouseY() = v * CanvasHeight / (float)uiScale;
		engine->viewport->bWindowsMouseAvailable() = true;
	}

	// Native root window menus (Deus Ex) track their own cursor in virtual coordinates
	if (engine->dxRootWindow)
		engine->dxRootWindow->SetRootCursorPos(u * UWindow::GetVirtualWidth(), v * UWindow::GetVirtualHeight());
}
