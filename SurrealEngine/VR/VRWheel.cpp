#include "Precomp.h"
#include "VRWheel.h"
#include "VRHands.h"
#include "VRPlayerInput.h"
#include "VRSubsystem.h"
#include "Engine.h"
#include "LauncherSettings.h"
#include "Packages/Engine/Actors/Pawn/UPlayerPawn.h"
#include "Packages/Engine/Actors/Inventory/UWeapon.h"
#include "VM/ScriptCall.h"
#include <cmath>

void VRWheel::OpenFor(int hand, UPlayerPawn* pawn, bool weaponWheel)
{
	Close();

	if (!pawn || !pawn->XLevel() || pawn->bDeleteMe() || VRPlayerInput::IsMenuOpen())
		return;

	const VRHands::HandPose& pose = hands->GetHand(hand);
	if (!pose.Valid)
		return;

	Weapon = weaponWheel;
	Hand = hand;
	Center = pose.GripPosition;
	BuildPlaneBasis();

	RebuildEntries(pawn);
	if (Entries.empty())
		return;

	Highlighted = -1;
	Active = true;
	vr->Haptic(Hand, 0.5f);
}

void VRWheel::Tick(UPlayerPawn* pawn)
{
	if (!Active)
		return;

	if (!pawn || !pawn->XLevel() || pawn->bDeleteMe() || VRPlayerInput::IsMenuOpen())
	{
		Close();
		return;
	}

	RebuildEntries(pawn);

	// An untracked hand falls back to centred: a stale highlight the player cannot correct is worse
	const VRHands::HandPose& pose = hands->GetHand(Hand);
	if (!pose.Valid)
	{
		Highlighted = -1;
		return;
	}

	UpdateHighlight(pose.GripPosition);
}

void VRWheel::Commit(int hand, UPlayerPawn* pawn)
{
	if (!Active || Hand != hand)
		return;

	bool wasWeapon = Weapon;
	UInventory* selected = (Highlighted >= 0 && Highlighted < (int)Entries.size()) ? Entries[Highlighted].Item.get() : nullptr;

	Close();

	if (!pawn || !selected || selected->bDeleteMe())
		return;

	if (wasWeapon)
	{
		UWeapon* weapon = UObject::TryCast<UWeapon>(selected);
		if (!weapon || weapon == pawn->Weapon())
			return;

		// The tail of PlayerPawn.SwitchWeapon, with the exact object instead of its by-group lookup
		pawn->PendingWeapon() = weapon;
		if (pawn->Weapon() == nullptr)
		{
			CallEvent(pawn, "ChangedWeapon");
		}
		else if (!CallEvent(pawn->Weapon(), "PutDown").ToBool())
		{
			// Nothing would ever pick a pending weapon up if PutDown declined (mid-animation)
			pawn->PendingWeapon() = nullptr;
		}
		// Otherwise the DownWeapon state calls ChangedWeapon itself once holstered
	}
	else
	{
		// PlayerPawn.PrevItem/ActivateItem assign it the same way
		pawn->SelectedItem() = selected;
	}
}

void VRWheel::Close()
{
	Active = false;
	Entries.clear();
	Highlighted = -1;
}

void VRWheel::BuildPlaneBasis()
{
	// Facing the camera; Center is world space, like CameraLocation
	vec3 toHead = engine->CameraLocation - Center;
	float lengthSquared = dot(toHead, toHead);
	PlaneNormal = (lengthSquared > 0.01f) ? toHead / std::sqrt(lengthSquared) : vec3(-1.0f, 0.0f, 0.0f);

	// Referenced off world up, so the entries lay out level however the hand was rolled
	vec3 worldUp(0.0f, 0.0f, 1.0f);
	if (std::fabs(dot(PlaneNormal, worldUp)) > 0.99f)
		worldUp = vec3(1.0f, 0.0f, 0.0f);
	PlaneRight = normalize(cross(worldUp, PlaneNormal));
	PlaneUp = cross(PlaneNormal, PlaneRight);
}

void VRWheel::RebuildEntries(UPlayerPawn* pawn)
{
	Entries.clear();

	const size_t MaxEntries = 16;
	for (UInventory* item = pawn->Inventory(); item && Entries.size() < MaxEntries; item = item->Inventory())
	{
		if (item->bDeleteMe())
			continue;

		// Items: bActivatable is the predicate Inventory.SelectNext and Activate use themselves
		bool isWeapon = UObject::TryCast<UWeapon>(item) != nullptr;
		bool keep = Weapon ? isWeapon : (!isWeapon && item->bActivatable());
		if (!keep)
			continue;

		Entry entry;
		entry.Item.set(item);
		Entries.push_back(std::move(entry));
	}

	LayoutSlots();
}

void VRWheel::LayoutSlots()
{
	// The first entry at the top, then clockwise
	size_t count = Entries.size();
	for (size_t i = 0; i < count; i++)
	{
		float angle = radians(360.0f * (float)i / (float)count);
		Entries[i].SlotForward = PlaneUp * std::cos(angle) + PlaneRight * std::sin(angle);
	}
}

void VRWheel::UpdateHighlight(const vec3& gripPosition)
{
	vec3 delta3 = gripPosition - Center;
	vec3 delta = delta3 - PlaneNormal * dot(delta3, PlaneNormal);

	const float deadzone = LauncherSettings::Get().VR.WheelSelectDeadzoneCm * 0.01f * MetersToUnrealUnits;

	int newHighlighted = -1;
	if (!Entries.empty() && dot(delta, delta) >= deadzone * deadzone)
	{
		vec3 dir = normalize(delta);
		float bestDot = -2.0f;
		for (size_t i = 0; i < Entries.size(); i++)
		{
			float d = dot(dir, Entries[i].SlotForward);
			if (d > bestDot)
			{
				bestDot = d;
				newHighlighted = (int)i;
			}
		}
	}

	if (newHighlighted != Highlighted)
	{
		if (newHighlighted >= 0)
			vr->Haptic(Hand, 0.5f);
		Highlighted = newHighlighted;
	}
}
