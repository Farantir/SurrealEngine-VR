#include "Precomp.h"
#include "VRRenderer.h"
#include "VRSubsystem.h"
#include "VRPlayerInput.h"
#include "VRHands.h"
#include "VRWheel.h"
#include "VRActorDraw.h"
#include "LauncherSettings.h"
#include "Packages/Engine/UViewport.h"
#include "Packages/Engine/Actors/Pawn/UPlayerPawn.h"
#include "Packages/Engine/Actors/Inventory/UWeapon.h"
#include "Packages/Engine/Actors/Inventory/UInventory.h"
#include "Engine.h"
#include "Render/RenderSubsystem.h"
#include "Render/VisibleFrame.h"
#include "RenderDevice/RenderDevice.h"
#include "Packages/Engine/UConsole.h"
#include "Packages/Engine/Resources/Level/UModel.h"
#include <cmath>

namespace
{
	const vec2 QuadUVs[4] = { vec2(0.0f, 0.0f), vec2(1.0f, 0.0f), vec2(1.0f, 1.0f), vec2(0.0f, 1.0f) };

	Coords HeadRotation(const VRSubsystem::EyeView& eye)
	{
		Coords head;
		head.Origin = vec3(0.0f);
		head.XAxis = eye.Forward;
		head.YAxis = eye.Right;
		head.ZAxis = eye.Up;
		return head;
	}

	// The head pose is relative to the camera (the play space anchor, still driven by PlayerCalcView as
	// usual), not a replacement for it.
	//
	// The head's orientation and its position go in as two separate terms. Coords::ToMatrix() emits the
	// origin as a plain negated translation without rotating it into the axes, which only agrees with
	// Coords' own operator* when the axes are identity; folding both into one Coords would place the eye
	// at -Position, i.e. head movement would come out inverted.
	mat4 EyeWorldToView(const VRSubsystem::EyeView& eye, const vec3& headPosition, const vec3& cameraLocation, const Rotator& cameraRotation)
	{
		return
			Coords::ViewToRenderDev().ToMatrix() *
			HeadRotation(eye).Inverse().ToMatrix() *
			Coords::Location(headPosition).ToMatrix() *
			Coords::Rotation(cameraRotation).Inverse().ToMatrix() *
			Coords::Location(cameraLocation).ToMatrix();
	}

	// Render device eye space is y-down (Coords::ViewToRenderDev) while mat4::frustum's bottom/top
	// follow the GL convention, so bottom/top are -AngleUp/-AngleDown. Passing them straight only
	// looks right on headsets with symmetric vertical FOV.
	mat4 EyeProjection(const VRSubsystem::EyeView& eye)
	{
		const float n = 1.0f; // same near plane as every other projection in the renderer
		return mat4::frustum(
			std::tan(eye.AngleLeft) * n, std::tan(eye.AngleRight) * n,
			-std::tan(eye.AngleUp) * n, -std::tan(eye.AngleDown) * n,
			n, 32768.0f, handedness::left, clipzrange::zero_positive_w);
	}

	VisibleFrame::ViewSetup EyeViewSetup(const VRSubsystem::EyeView& eye, const vec3& headPosition, int width, int height)
	{
		VisibleFrame::ViewSetup view;
		view.Location = engine->CameraLocation;
		view.ViewRotation = Coords::Rotation(engine->CameraRotation);
		view.ViewportWidth = width;
		view.ViewportHeight = height;
		view.HeadCoords = HeadRotation(eye);
		view.HeadPosition = headPosition;
		view.WorldToView = EyeWorldToView(eye, headPosition, engine->CameraLocation, engine->CameraRotation);
		view.UseProvidedProjection = true;
		view.ProvidedProjection = EyeProjection(eye);
		return view;
	}

	void SetupNodeViewport(SceneNode& node, int width, int height)
	{
		node.XB = 0;
		node.YB = 0;
		node.X = width;
		node.Y = height;
		node.FX = (float)width;
		node.FY = (float)height;
		node.FX2 = node.FX * 0.5f;
		node.FY2 = node.FY * 0.5f;
		node.FovAngle = engine->CameraFovAngle;
		node.ObjectToWorld = mat4::identity();
		node.UseProvidedProjection = true;
	}
}

void VRRenderer::SetupEyeNode(SceneNode& node, const VRSubsystem::EyeView& eye, const vec3& cameraLocation, const Rotator& cameraRotation) const
{
	SetupNodeViewport(node, vr->GetRecommendedEyeWidth(), vr->GetRecommendedEyeHeight());
	node.WorldToView = EyeWorldToView(eye, input->RemoveRoomScaleOffset(eye.Position), cameraLocation, cameraRotation);
	node.Projection = EyeProjection(eye);
	node.NearClip = vec4(0.0f, 0.0f, 1.0f, -1.0f);
}

bool VRRenderer::DrawFrame(RenderSubsystem* render, const vec4& flashScale, const vec4& flashFog)
{
	if (!vr || !vr->IsActive() || !vr->WaitFrame())
		return false;

	RenderDevice* device = render->Device;
	bool menuOpen = engine->LaunchInfo.ue1Version > 219 && VRPlayerInput::IsMenuOpen();
	bool drewCanvas = false;

	// Every BeginFrame must be matched by an EndFrame, whatever happens in between
	vr->BeginFrame();
	VRSubsystem::EyeView eyes[VRSubsystem::EyeCount];
	if (engine->Level && vr->LocateViews(eyes))
	{
		int width = vr->GetRecommendedEyeWidth();
		int height = vr->GetRecommendedEyeHeight();

		if (menuOpen)
		{
			menu.Update(eyes);
		}
		else
		{
			menu.Reset();
		}
		drewCanvas = DrawUICanvas(render, menuOpen);
		bool drawHud = drewCanvas && !menuOpen && hud.Update(engine->CameraLocation, engine->CameraRotation);

		render->BeginSceneFrame();
		for (int i = 0; i < VRSubsystem::EyeCount; i++)
		{
			if (!device->BeginEyeFrame(i))
				break;

			if (menuOpen)
			{
				device->Lock(flashScale, flashFog, vec4(0.0f, 0.0f, 0.0f, 1.0f), nullptr, nullptr);
				if (drewCanvas)
					DrawMenuEye(render, eyes[i]);
				device->Unlock(false);
			}
			else
			{
				device->Lock(flashScale, flashFog, vec4(0.0f), nullptr, nullptr);
				render->ResetCanvas(width, height);
				DrawingEye = true;
				render->DrawScene(EyeViewSetup(eyes[i], input->RemoveRoomScaleOffset(eyes[i].Position), width, height));
				DrawHandMarkers(render);
				aimIndicator.Draw(render);
				wheelRenderer.Draw(render);
				DrawActiveItem(render);
				render->RenderOverlays();
				DrawingEye = false;
				if (drawHud)
					DrawHudEye(render, eyes[i]);
				if (engine->LaunchInfo.IsDeusEx())
					render->PostRenderFlash();
				device->EndFlash();
				device->Unlock(false);
			}

			device->EndEyeFrame(i);
		}
		device->EndStereoFrame();
	}
	vr->EndFrame();

	if (drewCanvas)
		DrawDesktopMirror(render, flashScale, flashFog);
	return true;
}

bool VRRenderer::DrawUICanvas(RenderSubsystem* render, bool opaque)
{
	RenderDevice* device = render->Device;
	if (!device->BeginUICanvasFrame(VRMenu::CanvasWidth, VRMenu::CanvasHeight))
		return false;

	device->Lock(vec4(0.5f, 0.5f, 0.5f, 1.0f), vec4(0.0f, 0.0f, 0.0f, 1.0f), vec4(0.0f, 0.0f, 0.0f, opaque ? 1.0f : 0.0f), nullptr, nullptr);
	// The tablet is small, so the HUD gets a larger UI scale to stay legible on it; the menu plane is
	// large enough at the normal scale.
	render->ResetCanvas(VRMenu::CanvasWidth, VRMenu::CanvasHeight, opaque ? 0 : 3);
	render->PreRender();
	render->PostRender();
	device->Unlock(false);
	device->EndUICanvasFrame();
	return true;
}

void VRRenderer::DrawMenuEye(RenderSubsystem* render, const VRSubsystem::EyeView& eye)
{
	SetupEyeNode(MenuNode, eye, menu.CameraLocation, menu.CameraRotation);
	render->Device->DrawTexturedQuad3D(&MenuNode, menu.Corners, QuadUVs, 0);

	// Not depth tested, so the thin beam reads on top of the plane it ends on
	if (menu.LaserValid)
		render->Device->Draw3DLine(&MenuNode, vec4(0.2f, 0.8f, 1.0f, 1.0f), 0, menu.LaserStart, menu.LaserEnd);
}

void VRRenderer::DrawHudEye(RenderSubsystem* render, const VRSubsystem::EyeView& eye)
{
	// Same camera as the scene just drawn, so the tablet stays fixed to the hand it is placed from
	SetupEyeNode(HudNode, eye, engine->CameraLocation, engine->CameraRotation);
	render->Device->DrawTexturedQuad3D(&HudNode, hud.Corners, QuadUVs, PF_Highlighted);
}

bool VRRenderer::DrawActor(RenderSubsystem* render, UActor* actor, bool wireframe)
{
	if (!DrawingEye || !engine->viewport)
		return false;
	UPlayerPawn* pawn = UObject::TryCast<UPlayerPawn>(engine->viewport->Actor());
	if (!pawn || pawn->Weapon() != actor)
		return false;

	// The weapon wheel is picking a replacement, so the held weapon keeps out of the way
	if (wheel->IsOpen() && wheel->IsWeaponWheel())
	{
		render->Device->SetSceneNode(&render->Canvas.Frame);
		return true;
	}

	const VRHands::HandPose& hand = hands->GetHand(VRPlayerInput::WeaponHandIndex());
	if (!hand.Valid)
		return false;

	// On the aim pose, not the grip: the grip runs along the handle, off the pointing direction by its rake
	const VRSettings& settings = LauncherSettings::Get().VR;
	VRHands::Placement placement;
	placement.ForwardCm = settings.WeaponForwardOffsetCm;
	placement.RightCm = settings.WeaponRightOffsetCm;
	placement.UpCm = settings.WeaponUpOffsetCm;
	placement.PitchDegrees = settings.WeaponPitchOffsetDegrees;
	placement.YawDegrees = settings.WeaponYawOffsetDegrees;
	placement.RollDegrees = settings.WeaponRollOffsetDegrees;

	// First-person meshes are modelled tiny for being parked centimetres from the camera
	VRActorOverride draw;
	VRHands::PlaceOnHand(hand, placement, draw.Location, draw.Rotation);
	draw.Scale = settings.WeaponScalePercent * 0.01f;
	DrawActorOverridden(&render->MainFrame, actor, draw, wireframe);

	render->Device->SetSceneNode(&render->Canvas.Frame);
	return true;
}

void VRRenderer::DrawActiveItem(RenderSubsystem* render)
{
	// The item wheel opens on this hand and is about to replace it
	if (wheel->IsOpen() && !wheel->IsWeaponWheel())
		return;

	UPlayerPawn* pawn = engine->viewport ? UObject::TryCast<UPlayerPawn>(engine->viewport->Actor()) : nullptr;
	UInventory* item = pawn ? pawn->SelectedItem() : nullptr;
	if (!item || item->bDeleteMe())
		return;

	const VRHands::HandPose& hand = hands->GetHand(1 - VRPlayerInput::WeaponHandIndex());
	if (!hand.Valid)
		return;

	render->Device->SetSceneNode(&render->MainFrame.Frame);

	// A held mesh where the item has one (rare), else how it looks lying in the world, else its icon
	const VRSettings& settings = LauncherSettings::Get().VR;
	UMesh* mesh = item->PlayerViewMesh();
	bool pickupMesh = false;
	if (!mesh)
	{
		mesh = item->PickupViewMesh();
		pickupMesh = true;
	}
	if (!mesh)
	{
		VRWheelRenderer::DrawItemIcon(render, item, hand.Position, false);
		return;
	}

	VRHands::Placement placement;
	placement.ForwardCm = settings.ItemForwardOffsetCm;
	placement.RightCm = settings.ItemRightOffsetCm;
	placement.UpCm = settings.ItemUpOffsetCm;
	placement.PitchDegrees = settings.ItemPitchOffsetDegrees;
	placement.YawDegrees = settings.ItemYawOffsetDegrees;
	placement.RollDegrees = settings.ItemRollOffsetDegrees;

	VRActorOverride draw;
	VRHands::PlaceOnHand(hand, placement, draw.Location, draw.Rotation);
	draw.Mesh = mesh;
	// A pickup mesh models at the wheel's item size; ItemScalePercent is for real held meshes
	draw.Scale = (pickupMesh ? settings.WheelItemScalePercent : settings.ItemScalePercent) * 0.01f;
	draw.ForceUnlit = true;
	DrawActorOverridden(&render->MainFrame, item, draw);
}

void VRRenderer::DrawHandMarkers(RenderSubsystem* render)
{
	// Draw3DLine uses the scene node that was set last, so set the eye's own after DrawScene
	render->Device->SetSceneNode(&render->MainFrame.Frame);

	// Pushed 10cm out along the aim ray, leaving the space at the hand to whatever it holds
	const float cmToUU = 0.01f * MetersToUnrealUnits;
	const float markerOffset = 10.0f * cmToUU;
	const float armLength = VRHands::HandRadius() * 1.3f * 0.15f;
	const float armSpread = armLength;
	for (int hand = 0; hand < VRSubsystem::HandCount; hand++)
	{
		const VRHands::HandPose& pose = hands->GetHand(hand);
		if (!pose.Valid)
			continue;

		vec4 color = (hand == VRSubsystem::HandLeft) ? vec4(0.35f, 0.75f, 1.0f, 1.0f) : vec4(1.0f, 0.65f, 0.25f, 1.0f);
		vec3 apex = pose.Position + pose.Forward * markerOffset;
		vec3 tip = apex + pose.Forward * armLength;
		vec3 left = apex - pose.Forward * (armLength * 0.5f) - pose.Right * armSpread;
		vec3 right = apex - pose.Forward * (armLength * 0.5f) + pose.Right * armSpread;
		render->Device->Draw3DLine(&render->MainFrame.Frame, color, LINE_DepthCued, tip, left);
		render->Device->Draw3DLine(&render->MainFrame.Frame, color, LINE_DepthCued, tip, right);
	}
}

void VRRenderer::DrawDesktopMirror(RenderSubsystem* render, const vec4& flashScale, const vec4& flashFog)
{
	// The canvas, letterboxed into the window. Corners are given directly in clip space.
	int width = engine->window->GetPixelWidth();
	int height = engine->window->GetPixelHeight();
	if (width <= 0 || height <= 0)
		return;

	SetupNodeViewport(MirrorNode, width, height);
	MirrorNode.WorldToView = mat4::identity();
	MirrorNode.Projection = mat4::identity();
	MirrorNode.NearClip = vec4(0.0f, 0.0f, 0.0f, 1.0f);

	float canvasAspect = (float)VRMenu::CanvasWidth / (float)VRMenu::CanvasHeight;
	float windowAspect = (float)width / (float)height;
	float sx = std::min(canvasAspect / windowAspect, 1.0f);
	float sy = std::min(windowAspect / canvasAspect, 1.0f);
	const vec3 corners[4] = { vec3(-sx, -sy, 0.5f), vec3(sx, -sy, 0.5f), vec3(sx, sy, 0.5f), vec3(-sx, sy, 0.5f) };

	RenderDevice* device = render->Device;
	device->Lock(flashScale, flashFog, vec4(0.0f, 0.0f, 0.0f, 1.0f), nullptr, nullptr);
	device->DrawTexturedQuad3D(&MirrorNode, corners, QuadUVs, 0);
	device->Unlock(true);
}
