#include "Precomp.h"
#include "VRHands.h"
#include "VRPlayerInput.h"
#include "VRWheel.h"
#include "Engine.h"
#include "LauncherSettings.h"
#include "Packages/Engine/UViewport.h"
#include "Packages/Engine/Actors/Pawn/UPlayerPawn.h"
#include "Packages/Engine/Actors/Inventory/UInventory.h"
#include "Packages/Engine/Actors/Info/ULevelInfo.h"
#include "Packages/Engine/Resources/Level/ULevel.h"
#include "VM/ScriptCall.h"
#include "Math/coords.h"
#include <algorithm>
#include <cmath>

namespace
{
	bool Contains(const Array<UActor*>& actors, UActor* actor)
	{
		return std::find(actors.begin(), actors.end(), actor) != actors.end();
	}

	// A cheap fingerprint of the pawn's inventory chain, capped so a cyclic chain cannot hang the frame
	struct InventorySnapshot
	{
		UInventory* Head = nullptr;
		int Count = 0;
		bool operator!=(const InventorySnapshot& other) const { return Head != other.Head || Count != other.Count; }
	};

	InventorySnapshot SnapshotInventory(UPlayerPawn* pawn)
	{
		InventorySnapshot snapshot;
		snapshot.Head = pawn->Inventory();
		for (UInventory* inv = snapshot.Head; inv && snapshot.Count < 256; inv = inv->Inventory())
			snapshot.Count++;
		return snapshot;
	}
}

float VRHands::HandRadius()
{
	return (float)std::max(LauncherSettings::Get().VR.HandColliderRadius, 1);
}

void VRHands::PlaceOnHand(const HandPose& hand, const Placement& placement, vec3& outLocation, Rotator& outRotation)
{
	const float degToRot = 65536.0f / 360.0f;
	const float cmToUU = 0.01f * MetersToUnrealUnits;

	// The tuning rotation is applied in the aim pose's own frame, whatever the wrist is doing
	Rotator offset(
		(int)std::lround(placement.PitchDegrees * degToRot),
		(int)std::lround(placement.YawDegrees * degToRot),
		(int)std::lround(placement.RollDegrees * degToRot));
	Coords offsetCoords = Coords::Rotation(offset);
	auto handLocalToWorld = [&](const vec3& v) { return hand.Forward * v.x + hand.Right * v.y + hand.Up * v.z; };

	outLocation = hand.Position
		+ hand.Forward * (placement.ForwardCm * cmToUU)
		+ hand.Right * (placement.RightCm * cmToUU)
		+ hand.Up * (placement.UpCm * cmToUU);
	outRotation = RotatorFromForwardUp(handLocalToWorld(offsetCoords.XAxis), handLocalToWorld(offsetCoords.ZAxis));
}

void VRHands::Reset()
{
	for (int hand = 0; hand < VRSubsystem::HandCount; hand++)
	{
		Contacts[hand].clear();
		Hands[hand] = HandPose();
		HasPreviousPosition[hand] = false;
	}
}

HandTarget VRHands::Classify(UActor* actor)
{
	// The base class of Trigger and its variants
	if (actor->IsA("Triggers"))
		return HandTarget::Trigger;
	// Lying in the world rather than carried by someone. A hidden respawning pickup sleeps in a state that
	// ignores Touch, so it needs no filter here.
	if (actor->IsA("Inventory") && actor->Owner() == nullptr)
		return HandTarget::Pickup;
	return HandTarget::None;
}

bool VRHands::PickupHandEnabled(int hand, const VRWheel& wheel)
{
	// Reaching across the wheel to an entry must not also grab whatever the hand rests in
	if (wheel.IsOpen() && wheel.GetHand() == hand)
		return false;

	switch (LauncherSettings::Get().VR.PickupHands)
	{
	case VRPickupHands::Off: return false;
	case VRPickupHands::OffHand: return hand != VRPlayerInput::WeaponHandIndex();
	default: return true;
	}
}

bool VRHands::IsBodyTouching(UPlayerPawn* pawn, UActor* actor)
{
	for (UActor* touching : pawn->Touching())
	{
		if (touching == actor)
			return true;
	}
	return false;
}

void VRHands::Tick(const VRPlayerInput& input, const VRWheel& wheel)
{
	for (int hand = 0; hand < VRSubsystem::HandCount; hand++)
		Hands[hand] = HandPose();

	// While the menu is up the world is frozen and drawn from a captured camera, so hands placed against
	// the live one would be somewhere the player cannot see.
	UPlayerPawn* pawn = engine->viewport ? UObject::TryCast<UPlayerPawn>(engine->viewport->Actor()) : nullptr;
	if (!vr->IsActive() || VRPlayerInput::IsMenuOpen() || !pawn || !pawn->XLevel() || !pawn->Level()->bBegunPlay() || pawn->bDeleteMe())
	{
		Reset();
		return;
	}

	UpdatePoses(input);

	// The events run script, which can destroy the pawn; root it while they are dispatched
	GCRoot<UPlayerPawn> pawnRoot(pawn);

	for (int hand = 0; hand < VRSubsystem::HandCount; hand++)
	{
		if (pawn->bDeleteMe() || !pawn->XLevel())
			break;

		UpdateContacts(hand, pawn, PickupHandEnabled(hand, wheel));
		BumpMovers(hand, pawn);

		HasPreviousPosition[hand] = Hands[hand].Valid;
		if (Hands[hand].Valid)
			PreviousPosition[hand] = Hands[hand].Position;
	}
}

void VRHands::UpdatePoses(const VRPlayerInput& input)
{
	// Controller poses are relative to the play space anchor, the camera, exactly like the eyes
	Coords cameraRotation = Coords::Rotation(engine->CameraRotation);
	auto toWorld = [&](const vec3& v) { return cameraRotation.XAxis * v.x + cameraRotation.YAxis * v.y + cameraRotation.ZAxis * v.z; };

	for (int hand = 0; hand < VRSubsystem::HandCount; hand++)
	{
		const VRSubsystem::ControllerState& controller = vr->GetController(hand);
		if (!controller.PoseValid)
			continue;

		HandPose& pose = Hands[hand];
		pose.Valid = true;
		pose.Position = engine->CameraLocation + toWorld(input.RemoveRoomScaleOffset(controller.Position));
		pose.Forward = toWorld(controller.Forward);
		pose.Right = toWorld(controller.Right);
		pose.Up = toWorld(controller.Up);

		const VRSubsystem::TrackedPose& grip = controller.Grip;
		if (grip.Valid)
		{
			pose.GripPosition = engine->CameraLocation + toWorld(input.RemoveRoomScaleOffset(grip.Position));
			pose.GripForward = toWorld(grip.Forward);
			pose.GripRight = toWorld(grip.Right);
			pose.GripUp = toWorld(grip.Up);
		}
		else
		{
			pose.GripPosition = pose.Position;
			pose.GripForward = pose.Forward;
			pose.GripRight = pose.Right;
			pose.GripUp = pose.Up;
		}
	}
}

void VRHands::UpdateContacts(int hand, UPlayerPawn* pawn, bool pickupsEnabled)
{
	Array<Contact>& contacts = Contacts[hand];

	// Anything that died while the hand was inside is let go without an UnTouch
	for (size_t i = contacts.size(); i > 0; i--)
	{
		UActor* actor = contacts[i - 1].Actor.get();
		if (!actor || actor->bDeleteMe())
			contacts.erase(contacts.begin() + (i - 1));
	}

	// A ball, as the cylinder query the collision system offers: equal height and radius
	struct Overlap { UActor* Actor; HandTarget Kind; };
	Array<Overlap> overlapping;
	const HandPose& pose = Hands[hand];
	if (pose.Valid)
	{
		for (UActor* actor : pawn->XLevel()->Collision.CollidingActors(pose.Position, HandRadius(), HandRadius()))
		{
			if (actor == pawn || actor->bDeleteMe() || !actor->bCollideActors())
				continue;
			HandTarget kind = Classify(actor);
			if (kind == HandTarget::None || (kind == HandTarget::Pickup && !pickupsEnabled))
				continue;
			overlapping.push_back({ actor, kind });
		}
	}

	auto isOverlapping = [&](UActor* actor)
	{
		return std::any_of(overlapping.begin(), overlapping.end(), [=](const Overlap& o) { return o.Actor == actor; });
	};

	// Leaving. Unless the body has since walked into it, which then owns the touch and its UnTouch.
	for (size_t i = contacts.size(); i > 0; i--)
	{
		UActor* actor = contacts[i - 1].Actor.get();
		if (isOverlapping(actor))
			continue;
		// Dispatched before the erase, which is what still roots the actor
		if (!pawn->bDeleteMe() && !IsBodyTouching(pawn, actor))
			CallEvent(actor, EventName::UnTouch, { ExpressionValue::ObjectValue(pawn) });
		contacts.erase(contacts.begin() + (i - 1));
	}

	// Entering. Recorded first and dispatched second, so a script reacting to one cannot resize the list.
	size_t firstNew = contacts.size();
	for (const Overlap& o : overlapping)
	{
		bool known = std::any_of(contacts.begin(), contacts.end(), [&](const Contact& c) { return c.Actor.get() == o.Actor; });
		if (known || IsBodyTouching(pawn, o.Actor))
			continue;

		Contact contact;
		contact.Actor.set(o.Actor);
		contact.Kind = o.Kind;
		contacts.push_back(std::move(contact));
	}

	for (size_t i = firstNew; i < contacts.size(); i++)
	{
		if (pawn->bDeleteMe())
			break;
		UActor* actor = contacts[i].Actor.get();
		if (actor->bDeleteMe())
			continue;
		if (contacts[i].Kind == HandTarget::Pickup)
			TouchPickup(hand, pawn, actor);
		else
			CallEvent(actor, EventName::Touch, { ExpressionValue::ObjectValue(pawn) });
	}
}

void VRHands::TouchPickup(int hand, UPlayerPawn* pawn, UActor* actor)
{
	// The hand can reach through a thin wall the body cannot. Pickup.ValidTouch does no trace of its own,
	// so the wall is checked here, from the pawn that gets credited with the touch.
	CollisionHitList hits = pawn->XLevel()->Collision.Trace(pawn->Location(), actor->Location(), 0.0f, 0.0f, false, true, false);
	for (const auto& hit : hits)
	{
		if (hit.Actor == nullptr)
			return;
	}

	// The event returns nothing, so a grab is read off what it changed: the pawn's inventory, or the
	// pickup consuming itself, going to sleep or hiding. The contact is kept either way, so a refused item
	// is not touched again every frame the hand rests in it.
	InventorySnapshot before = SnapshotInventory(pawn);
	bool wasCollidable = actor->bCollideActors();
	bool wasHidden = actor->bHidden();

	CallEvent(actor, EventName::Touch, { ExpressionValue::ObjectValue(pawn) });

	if (pawn->bDeleteMe())
		return;
	bool grabbed = SnapshotInventory(pawn) != before || actor->bDeleteMe()
		|| actor->bCollideActors() != wasCollidable || actor->bHidden() != wasHidden;
	if (grabbed)
		vr->Haptic(hand, 0.7f);
}

void VRHands::BumpMovers(int hand, UPlayerPawn* pawn)
{
	const HandPose& pose = Hands[hand];
	if (!pose.Valid || !HasPreviousPosition[hand])
		return;

	vec3 from = PreviousPosition[hand];
	vec3 to = pose.Position;
	if (from == to)
		return;

	// Only the trace path brush-traces a mover, and it does so under traceWorld. Sweeping also catches a
	// fast swing that crosses a thin button within one frame.
	CollisionHitList hits = pawn->XLevel()->Collision.Trace(from, to, HandRadius(), HandRadius(), false, true, false);

	Array<UActor*> bumped;
	for (auto& hit : hits)
	{
		UActor* actor = hit.Actor;
		if (!actor || actor->bDeleteMe() || !actor->IsA("Mover") || Contains(bumped, actor))
			continue;
		// The test UActor::TryMove applies before the player bumps something
		if (!actor->bBlockPlayers() || !pawn->bBlockPlayers())
			continue;
		bumped.push_back(actor);
	}

	// Re-sent every frame the hand keeps pushing, like walking into a mover does
	for (UActor* actor : bumped)
	{
		if (pawn->bDeleteMe())
			break;
		if (actor->bDeleteMe())
			continue;
		CallEvent(actor, EventName::Bump, { ExpressionValue::ObjectValue(pawn) });
	}
}
