#include "Precomp.h"
#include "VRWheelRenderer.h"
#include "VRWheel.h"
#include "VRActorDraw.h"
#include "VRSubsystem.h"
#include "LauncherSettings.h"
#include "Render/RenderSubsystem.h"
#include "Render/VisibleFrame.h"
#include "RenderDevice/RenderDevice.h"
#include "Packages/Engine/Actors/Inventory/UInventory.h"
#include "Packages/Engine/Resources/Level/UModel.h"
#include "Packages/Engine/Resources/Textures/UTexture.h"
#include "Math/coords.h"

namespace
{
	const float CmToUU = 0.01f * MetersToUnrealUnits;
	// Highlighted entries draw this much larger, so the pick reads at a glance
	const float HighlightScale = 1.2f;
}

void VRWheelRenderer::Draw(RenderSubsystem* render)
{
	if (!wheel->IsOpen())
		return;

	const VRSettings& settings = LauncherSettings::Get().VR;
	const float radius = settings.WheelRadiusCm * CmToUU;

	render->Device->SetSceneNode(&render->MainFrame.Frame);

	const Array<VRWheel::Entry>& entries = wheel->GetEntries();
	int highlighted = wheel->GetHighlighted();
	for (size_t i = 0; i < entries.size(); i++)
	{
		UInventory* item = entries[i].Item.get();
		if (!item || item->bDeleteMe())
			continue;

		vec3 position = wheel->GetCenter() + entries[i].SlotForward * radius;
		bool isHighlighted = ((int)i == highlighted);

		// Weapons side-on: barrel along the plane's right, up kept vertical. Items top-down: forward along
		// the plane's up and the item's top facing the viewer (+normal; the negated normal is upside down).
		if (wheel->IsWeaponWheel())
			DrawEntryMesh(render, item, position, wheel->GetPlaneRight(), wheel->GetPlaneUp(), settings.WheelEntryScalePercent, isHighlighted);
		else if (item->PickupViewMesh())
			DrawEntryMesh(render, item, position, wheel->GetPlaneUp(), wheel->GetPlaneNormal(), settings.WheelItemScalePercent, isHighlighted);
		else
			DrawItemIcon(render, item, position, isHighlighted);
	}

	DrawCenterMarker(render);
}

void VRWheelRenderer::DrawEntryMesh(RenderSubsystem* render, UInventory* item, const vec3& position, const vec3& forward, const vec3& up, int scalePercent, bool highlighted)
{
	// The pickup mesh: the first-person mesh is modelled tiny and only reads welded to the camera
	UMesh* mesh = item->PickupViewMesh();
	if (!mesh)
		return;

	VRActorOverride draw;
	draw.Mesh = mesh;
	draw.Location = position;
	draw.Rotation = RotatorFromForwardUp(forward, up);
	draw.Scale = (scalePercent * 0.01f) * (highlighted ? HighlightScale : 1.0f);
	draw.ForceUnlit = true;
	DrawActorOverridden(&render->MainFrame, item, draw);
}

void VRWheelRenderer::DrawItemIcon(RenderSubsystem* render, UInventory* item, const vec3& position, bool highlighted)
{
	UTexture* texture = item->Icon();
	if (!texture)
		return;
	texture = texture->GetAnimTexture();
	if (!texture)
		return;

	render->UpdateTexture(texture);

	TextureInfo texinfo;
	render->UpdateTextureInfo(texinfo, texture);
	texinfo.UScale = 1.0f;
	texinfo.VScale = 1.0f;

	float texwidth = (float)texture->UsedMipmaps.front().Width;
	float texheight = (float)texture->UsedMipmaps.front().Height;
	if (texwidth <= 0.0f || texheight <= 0.0f)
		return;

	uint32_t renderflags = PF_TwoSided;
	if (texture->bMasked())
		renderflags |= PF_Masked;
	renderflags |= texture->PolyFlags();
	if (renderflags & PF_Invisible)
		return;

	const float baseHalfHeight = 4.0f * CmToUU;
	float scale = (LauncherSettings::Get().VR.WheelIconScalePercent * 0.01f) * (highlighted ? HighlightScale : 1.0f);
	float halfHeight = baseHalfHeight * scale;
	float halfWidth = halfHeight * (texwidth / texheight);

	// Faces the eye itself, head tilt included
	const VisibleFrame& frame = render->MainFrame;
	vec3 sideAxis = frame.HeadLocalToWorld(frame.HeadCoords.YAxis) * halfWidth;
	vec3 upAxis = frame.HeadLocalToWorld(frame.HeadCoords.ZAxis) * halfHeight;

	GouraudVertex vertices[4];
	vertices[0].Point = position - sideAxis - upAxis;
	vertices[0].UV = { 0.0f, 0.0f };
	vertices[1].Point = position + sideAxis - upAxis;
	vertices[1].UV = { texwidth, 0.0f };
	vertices[2].Point = position + sideAxis + upAxis;
	vertices[2].UV = { texwidth, texheight };
	vertices[3].Point = position - sideAxis + upAxis;
	vertices[3].UV = { 0.0f, texheight };
	for (GouraudVertex& v : vertices)
	{
		v.Light = vec3(1.0f);
		v.Fog = vec4(0.0f);
	}

	render->Device->SetSceneNode(&render->MainFrame.Frame);
	render->Device->DrawGouraudPolygon(&render->MainFrame.Frame, texinfo, vertices, 4, renderflags);
	render->Stats.Actors++;
}

void VRWheelRenderer::DrawCenterMarker(RenderSubsystem* render)
{
	// Shows where "centred, release cancels" is before any entry lights up
	const vec4 color(0.9f, 0.9f, 0.9f, 1.0f);
	const float size = 1.0f * CmToUU;
	const vec3& center = wheel->GetCenter();
	SceneNode* node = &render->MainFrame.Frame;
	render->Device->Draw3DLine(node, color, LINE_DepthCued, center - wheel->GetPlaneRight() * size, center + wheel->GetPlaneRight() * size);
	render->Device->Draw3DLine(node, color, LINE_DepthCued, center - wheel->GetPlaneUp() * size, center + wheel->GetPlaneUp() * size);
}
