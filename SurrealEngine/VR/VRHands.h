#pragma once

#include "Math/vec.h"
#include "Math/rotator.h"
#include "Utils/Array.h"
#include "GC/GC.h"
#include "VRSubsystem.h"

class UActor;
class UPlayerPawn;
class UInventory;
class VRPlayerInput;
class VRWheel;

// What a hand is allowed to do to an actor it overlaps.
enum class HandTarget { None, Trigger, Pickup };

// Gives the motion controllers a presence in the world: a ball collider on each hand that sends Triggers,
// Movers and pickups the same Touch/UnTouch/Bump events the player's body would, so proximity triggers fire
// when reached into, bump-buttons work by pushing them by hand and items are collected by touching them.
//
// The events go out with the player pawn as the toucher. Trigger.IsRelevant and Mover's BumpButton states
// only accept a Pawn with bIsPlayer, so a hand actor of its own would be rejected by nearly every trigger
// and mover, and one subclassing PlayerPawn would show up in pawn lists and bot targeting.
//
// Contacts are tracked here rather than in the pawn's Touching[]: the engine untouches anything the body
// is not overlapping on its next move, so a hand contact registered there would be untouched a frame later
// and the trigger would fire again every frame the hand stayed inside.
class VRHands
{
public:
	// Collider radius in Unreal units, from VR.HandColliderRadius.
	static float HandRadius();

	struct HandPose
	{
		// False when the controller is untracked or the hands are not in play (no level, menu open).
		bool Valid = false;
		// The aim pose in world space: the ray the controller points along.
		vec3 Position = vec3(0.0f);
		vec3 Forward = vec3(1.0f, 0.0f, 0.0f);
		vec3 Right = vec3(0.0f, 1.0f, 0.0f);
		vec3 Up = vec3(0.0f, 0.0f, 1.0f);
		// The grip pose (where the fist closes), falling back to the aim pose without one.
		vec3 GripPosition = vec3(0.0f);
		vec3 GripForward = vec3(1.0f, 0.0f, 0.0f);
		vec3 GripRight = vec3(0.0f, 1.0f, 0.0f);
		vec3 GripUp = vec3(0.0f, 0.0f, 1.0f);
	};

	// Where something held in a hand sits relative to the aim pose, in the pose's own frame.
	struct Placement
	{
		int ForwardCm = 0, RightCm = 0, UpCm = 0;
		int PitchDegrees = 0, YawDegrees = 0, RollDegrees = 0;
	};
	static void PlaceOnHand(const HandPose& hand, const Placement& placement, vec3& outLocation, Rotator& outRotation);

	explicit VRHands(VRSubsystem* vr) : vr(vr) {}

	// Runs after PlayerCalcView, so the hands are placed against the camera the frame is drawn from.
	void Tick(const VRPlayerInput& input, const VRWheel& wheel);

	// Forgets every contact without dispatching anything (map change, possession).
	void Reset();

	const HandPose& GetHand(int hand) const { return Hands[hand]; }

private:
	struct Contact
	{
		// Rooted because it is held across frames: a trigger can be destroyed while the hand is inside it.
		GCRoot<UActor> Actor;
		HandTarget Kind = HandTarget::None;
	};

	void UpdatePoses(const VRPlayerInput& input);
	// Overlaps the hand against triggers and pickups where it is now, pairing Touch with UnTouch.
	void UpdateContacts(int hand, UPlayerPawn* pawn, bool pickupsEnabled);
	// Touches a pickup as the pawn, unless a wall stands between them; buzzes the hand if it was taken.
	void TouchPickup(int hand, UPlayerPawn* pawn, UActor* actor);
	// Movers are brushes, which the overlap test refuses, so they are swept along the hand's travel.
	void BumpMovers(int hand, UPlayerPawn* pawn);

	// Deliberately a whitelist: a Teleporter teleports whoever touches it, so brushing one with a
	// fingertip must not count.
	static HandTarget Classify(UActor* actor);
	// The body owns a touch it already has; the hand keeping out stops triggers firing twice.
	static bool IsBodyTouching(UPlayerPawn* pawn, UActor* actor);
	// Whether this hand may collect pickups: the PickupHands setting, and not while it holds a wheel open.
	static bool PickupHandEnabled(int hand, const VRWheel& wheel);

	VRSubsystem* vr = nullptr;
	HandPose Hands[VRSubsystem::HandCount];
	Array<Contact> Contacts[VRSubsystem::HandCount];

	// Where each hand was last frame, i.e. where this frame's mover sweep starts.
	vec3 PreviousPosition[VRSubsystem::HandCount] = {};
	bool HasPreviousPosition[VRSubsystem::HandCount] = {};
};
