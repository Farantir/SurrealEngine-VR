#include "Precomp.h"
#include "VRRenderer.h"
#include "VRSubsystem.h"
#include "VRPlayerInput.h"
#include "Engine.h"
#include "Render/RenderSubsystem.h"
#include "Render/VisibleFrame.h"
#include "RenderDevice/RenderDevice.h"
#include "Packages/Engine/UConsole.h"
#include <cmath>

namespace
{
	// The eye's view: the head pose is relative to the camera (the play space anchor, still driven by
	// PlayerCalcView as usual), not a replacement for it.
	//
	// The head's orientation and its position go in as two separate terms. Coords::ToMatrix() emits the
	// origin as a plain negated translation without rotating it into the axes, which only agrees with
	// Coords' own operator* when the axes are identity; folding both into one Coords would place the eye
	// at -Position, i.e. head movement would come out inverted.
	VisibleFrame::ViewSetup EyeViewSetup(const VRSubsystem::EyeView& eye, const vec3& headPosition, int width, int height)
	{
		VisibleFrame::ViewSetup view;
		view.Location = engine->CameraLocation;
		view.ViewRotation = Coords::Rotation(engine->CameraRotation);
		view.ViewportWidth = width;
		view.ViewportHeight = height;

		view.HeadCoords.Origin = vec3(0.0f);
		view.HeadCoords.XAxis = eye.Forward;
		view.HeadCoords.YAxis = eye.Right;
		view.HeadCoords.ZAxis = eye.Up;
		view.HeadPosition = headPosition;

		view.WorldToView =
			Coords::ViewToRenderDev().ToMatrix() *
			view.HeadCoords.Inverse().ToMatrix() *
			Coords::Location(view.HeadPosition).ToMatrix() *
			Coords::Rotation(engine->CameraRotation).Inverse().ToMatrix() *
			Coords::Location(engine->CameraLocation).ToMatrix();

		// Render device eye space is y-down (Coords::ViewToRenderDev) while mat4::frustum's bottom/top
		// follow the GL convention, so bottom/top are -AngleUp/-AngleDown. Passing them straight only
		// looks right on headsets with symmetric vertical FOV.
		const float n = 1.0f; // same near plane as every other projection in the renderer
		view.UseProvidedProjection = true;
		view.ProvidedProjection = mat4::frustum(
			std::tan(eye.AngleLeft) * n, std::tan(eye.AngleRight) * n,
			-std::tan(eye.AngleUp) * n, -std::tan(eye.AngleDown) * n,
			n, 32768.0f, handedness::left, clipzrange::zero_positive_w);
		return view;
	}
}

bool VRRenderer::DrawFrame(RenderSubsystem* render, const vec4& flashScale, const vec4& flashFog)
{
	if (!vr || !vr->IsActive() || !vr->WaitFrame())
		return false;

	RenderDevice* device = render->Device;

	// Every BeginFrame must be matched by an EndFrame, whatever happens in between
	vr->BeginFrame();
	VRSubsystem::EyeView eyes[VRSubsystem::EyeCount];
	if (engine->Level && vr->LocateViews(eyes))
	{
		bool drawWorld = engine->LaunchInfo.ue1Version <= 219 || engine->console->bNoDrawWorld() == false;
		int width = vr->GetRecommendedEyeWidth();
		int height = vr->GetRecommendedEyeHeight();

		render->BeginSceneFrame();
		for (int i = 0; i < VRSubsystem::EyeCount; i++)
		{
			if (!device->BeginEyeFrame(i))
				break;

			device->Lock(flashScale, flashFog, vec4(0.0f), nullptr, nullptr);
			render->ResetCanvas(width, height);
			if (drawWorld)
			{
				render->DrawScene(EyeViewSetup(eyes[i], input->RemoveRoomScaleOffset(eyes[i].Position), width, height));
				render->RenderOverlays();
				if (engine->LaunchInfo.IsDeusEx())
					render->PostRenderFlash();
				device->EndFlash();
			}
			device->Unlock(false);

			device->EndEyeFrame(i);
		}
	}
	vr->EndFrame();

	// The 2D layer (HUD, console, menus) goes to the desktop window over a black world
	device->Lock(flashScale, flashFog, vec4(0.0f), nullptr, nullptr);
	render->ResetCanvas();
	render->PreRender();
	render->PostRender();
	device->Unlock(true);
	return true;
}
