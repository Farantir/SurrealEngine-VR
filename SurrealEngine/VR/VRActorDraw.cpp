#include "Precomp.h"
#include "VRActorDraw.h"
#include "Render/VisibleFrame.h"
#include "Render/VisibleMesh.h"
#include "Packages/Engine/Actors/UActor.h"

void DrawActorOverridden(VisibleFrame* frame, UActor* actor, const VRActorOverride& override, bool wireframe)
{
	vec3 savedLocation = actor->Location();
	Rotator savedRotation = actor->Rotation();
	float savedDrawScale = actor->DrawScale();
	UMesh* savedMesh = actor->Mesh();
	bool savedHidden = actor->bHidden();
	bool savedUnlit = actor->bUnlit();

	if (override.Mesh)
		actor->Mesh() = override.Mesh;
	actor->Location() = override.Location;
	actor->Rotation() = override.Rotation;
	actor->DrawScale() = savedDrawScale * override.Scale;
	if (override.ForceUnlit)
		actor->bUnlit() = true;
	actor->bHidden() = false;

	VisibleMesh vismesh;
	if (vismesh.DrawMesh(frame, actor, wireframe, false))
		vismesh.DrawMesh(frame, actor, wireframe, true);

	actor->Mesh() = savedMesh;
	actor->Location() = savedLocation;
	actor->Rotation() = savedRotation;
	actor->DrawScale() = savedDrawScale;
	actor->bHidden() = savedHidden;
	actor->bUnlit() = savedUnlit;
}
