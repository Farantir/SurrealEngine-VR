#include "Precomp.h"
#include "VRAimIndicator.h"
#include "VRPlayerInput.h"
#include "VRSubsystem.h"
#include "LauncherSettings.h"
#include "Render/RenderSubsystem.h"
#include "Render/VisibleFrame.h"
#include "RenderDevice/RenderDevice.h"
#include "Packages/Engine/Resources/Level/UModel.h"
#include <cmath>

namespace
{
	const float CmToUU = 0.01f * MetersToUnrealUnits;

	const vec4 LaserColor(1.0f, 0.2f, 0.15f, 0.35f);
	// Starts a little ahead of the muzzle, so it does not read as a bright dot on the gun
	const float LaserStartOffsetCm = 4.0f;

	const vec4 CrosshairColor(0.2f, 0.95f, 0.35f, 1.0f);
	// Radius per unit of distance to the eye, so the crosshair keeps its apparent size at any range
	const float CrosshairApparentSize = 0.015f;
	const float CrosshairSurfaceOffsetCm = 1.0f;
	const float CrosshairTickLength = 0.5f;
	const float CrosshairDotRadius = 0.15f;
	const int CrosshairSegments = 16;
}

void VRAimIndicator::Draw(RenderSubsystem* render)
{
	const VRSettings& settings = LauncherSettings::Get().VR;
	if (!input->GetAimRay().Valid || (!settings.AimLaser && !settings.Crosshair))
		return;

	// Draw3DLine uses the scene node that was set last
	render->Device->SetSceneNode(&render->MainFrame.Frame);
	if (settings.AimLaser)
		DrawLaser(render);
	if (settings.Crosshair)
		DrawCrosshair(render);
}

void VRAimIndicator::DrawLaser(RenderSubsystem* render)
{
	// Runs out to the full trace range when nothing is hit, rather than vanishing at the sky
	const VRPlayerInput::AimRay& ray = input->GetAimRay();
	vec3 start = ray.Origin + ray.Direction * (LaserStartOffsetCm * CmToUU);
	vec3 end = ray.Origin + ray.Direction * ray.Length;
	render->Device->SetSceneNode(&render->MainFrame.Frame);
	render->Device->Draw3DLine(LaserColor, LINE_DepthCued | LINE_Transparent, start, end);
}

void VRAimIndicator::DrawCrosshair(RenderSubsystem* render)
{
	// Nothing hit means no impact point to mark
	const VRPlayerInput::AimRay& ray = input->GetAimRay();
	if (!ray.Hit)
		return;

	VisibleFrame& frame = render->MainFrame;
	vec3 hitPoint = ray.Origin + ray.Direction * ray.Length;
	float sizeScale = LauncherSettings::Get().VR.CrosshairSizePercent * 0.01f;
	float radius = CrosshairApparentSize * sizeScale * length(hitPoint - frame.ViewLocation.xyz());
	vec3 center = hitPoint - ray.Direction * (CrosshairSurfaceOffsetCm * CmToUU);

	// Faces the eye, whatever the surface. Without depth test, so it reads on top instead of clipping
	// into the geometry it marks.
	vec3 right = frame.HeadLocalToWorld(frame.HeadCoords.YAxis);
	vec3 up = frame.HeadLocalToWorld(frame.HeadCoords.ZAxis);
	render->Device->SetSceneNode(&frame.Frame);
	auto line = [&](const vec3& from, const vec3& to) { render->Device->Draw3DLine(CrosshairColor, LINE_None, from, to); };

	vec3 previous = center + right * radius;
	for (int i = 1; i <= CrosshairSegments; i++)
	{
		float angle = radians(360.0f * i / CrosshairSegments);
		vec3 next = center + (right * std::cos(angle) + up * std::sin(angle)) * radius;
		line(previous, next);
		previous = next;
	}

	for (const vec3& axis : { right, -right, up, -up })
		line(center + axis * radius, center + axis * radius * (1.0f + CrosshairTickLength));

	float dot = radius * CrosshairDotRadius;
	line(center - right * dot, center + right * dot);
	line(center - up * dot, center + up * dot);
}
