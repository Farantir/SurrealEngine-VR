#pragma once

#include "Math/vec.h"
#include "Math/rotator.h"

class UActor;
class UMesh;
class VisibleFrame;

// A temporary transform for drawing an actor's mesh somewhere the game did not put it (on a hand, on the
// wheel). Every field it touches is restored after the draw, so nothing downstream sees the override.
struct VRActorOverride
{
	vec3 Location = vec3(0.0f);
	Rotator Rotation = Rotator(0, 0, 0);
	// Multiplies the actor's own DrawScale
	float Scale = 1.0f;
	// Null keeps the actor's mesh
	UMesh* Mesh = nullptr;
	// Lit shading uses the lights near Location, and a point floating at the hand is somewhere no level
	// designer lit, so non-unlit meshes there can come out black.
	bool ForceUnlit = false;
};

void DrawActorOverridden(VisibleFrame* frame, UActor* actor, const VRActorOverride& override, bool wireframe = false);
