#pragma once

#include "Engine.h"
#include "VisibleNode.h"
#include "VisibleTranslucent.h"
#include "VisibleCorona.h"
#include "VisibleActor.h"
#include "VisiblePortal.h"
#include "BspClipper.h"
#include "RenderDevice/RenderDevice.h"

class VisibleFrame
{
public:
	// Everything needed to build one view of the level. Sky, warp zone and mirror frames fill one in
	// from the frame they are nested inside (see DrawPortals).
	struct ViewSetup
	{
		vec3 Location = vec3(0.0f);
		mat4 WorldToView = mat4::identity();
		Coords ViewRotation = {};
		bool MirrorFlag = false;
		int PortalDepth = 0;
		// Spans of the portal this frame is seen through, or null for a top-level view. Borrowed: it only
		// has to outlive the Process call.
		const Array<PortalSpan>* PortalSpans = nullptr;
		vec4 PortalPlane = vec4(0.0f, 0.0f, 0.0f, 1.0f);

		// Optional render target size and projection, replacing the viewport rect and the FovAngle frustum.
		// Zero size means use the engine viewport.
		int ViewportWidth = 0;
		int ViewportHeight = 0;
		bool UseProvidedProjection = false;
		mat4 ProvidedProjection = mat4::identity();

		// Head orientation (no origin) and the eye's offset from the camera in camera-local axes, both
		// relative to ViewRotation. Identity/zero unless the view comes from a head-mounted display.
		// Kept apart from ViewRotation so nested sky/warp frames combine them exactly once.
		Coords HeadCoords = Coords::Identity();
		vec3 HeadPosition = vec3(0.0f);
	};

	void Process(const ViewSetup& setup);
	void Draw();
	void DrawCoronas();

	RenderDevice* Device = nullptr;

	SceneNode Frame;
	BspClipper Clipper;
	vec4 ViewLocation = vec4(0.0f);
	Coords ViewRotation = {};
	Coords HeadCoords = Coords::Identity();
	vec3 HeadPosition = vec3(0.0f);

	// Maps a vector in the head's local axes (e.g. HeadCoords.YAxis for the eye's right) to world space.
	// Anything billboarded to the viewer must use this rather than ViewRotation alone, which does not
	// include the head pose. Identical to ViewRotation's axes when HeadCoords is identity.
	vec3 HeadLocalToWorld(const vec3& v) const
	{
		return ViewRotation.XAxis * v.x + ViewRotation.YAxis * v.y + ViewRotation.ZAxis * v.z;
	}

	int ViewZone = 0;
	//uint64_t ViewZoneMask = 0;
	int FrameCounter = 0;
	bool MirrorFlag = false;
	int PortalDepth = 0;
	int ViewportWidth = 0;
	int ViewportHeight = 0;

	Array<VisibleNode> OpaqueNodes;
	Array<VisibleActor> Actors;
	Array<VisibleTranslucent> Translucents;
	Array<VisibleCorona> Coronas;
	Array<VisiblePortal> Portals;

private:
	ViewSetup NestedViewSetup(const VisiblePortal& portal) const;
	void SetupSceneFrame(const ViewSetup& setup);
	void SetupViewportRect();
	void ProcessNode(BspNode* node);
	void ProcessNodeSurface(BspNode* node, bool front);
	void SortTranslucent();

	void DrawOpaqueNodes();
	void DrawOpaqueActors();
	void DrawTranslucent();
	void DrawPortals();
	void DrawPortalClipSpans();

	int FindZoneAt(const vec3& location);
	int FindZoneAt(const vec4& location, BspNode* node, BspNode* nodes);

	vec3 WarpLocationToOtherSide(UWarpZoneInfo* warpZone, vec3 p);
	vec3 WarpNormalToOtherSide(UWarpZoneInfo* warpZone, vec3 n);
	Coords WarpRotationToOtherSide(UWarpZoneInfo* warpZone, Coords rotation);
};
