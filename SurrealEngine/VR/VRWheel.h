#pragma once

#include "Math/vec.h"
#include "Utils/Array.h"
#include "GC/GC.h"

class UInventory;
class UPlayerPawn;
class VRSubsystem;
class VRHands;

// The weapon/item wheel (Half-Life: Alyx style): holding a hand's wheel button fans the carried weapons
// (weapon hand) or activatable items (off hand) out in a circle centred on that controller. Moving the hand
// towards one highlights it; releasing selects it, or cancels when released centred.
//
// Driven from VRPlayerInput (open/commit on the button, Tick every frame) and drawn by VRWheelRenderer.
class VRWheel
{
public:
	struct Entry
	{
		// Rooted because it is held across frames: a carried item can be destroyed mid-wheel
		GCRoot<UInventory> Item;
		// Unit direction on the wheel plane; the entry sits at Center + SlotForward * radius
		vec3 SlotForward = vec3(1.0f, 0.0f, 0.0f);
	};

	VRWheel(VRSubsystem* vr, const VRHands* hands) : vr(vr), hands(hands) {}

	bool IsOpen() const { return Active; }
	// The controller that opened the wheel. Only its release commits or cancels it.
	int GetHand() const { return Hand; }
	// Weapon wheel (weapon hand) or item wheel (off hand)
	bool IsWeaponWheel() const { return Weapon; }
	const Array<Entry>& GetEntries() const { return Entries; }
	// Index into GetEntries(), or -1 when the hand is centred and a release cancels
	int GetHighlighted() const { return Highlighted; }
	const vec3& GetCenter() const { return Center; }
	const vec3& GetPlaneNormal() const { return PlaneNormal; }
	const vec3& GetPlaneRight() const { return PlaneRight; }
	const vec3& GetPlaneUp() const { return PlaneUp; }

	// Replaces any open wheel without committing it, then opens this one if the hand is tracked and the
	// pawn carries anything of the kind. Otherwise the press does nothing.
	void OpenFor(int hand, UPlayerPawn* pawn, bool weaponWheel);

	// Every frame: rebuilds the entries (a pickup mid-wheel must show) and the highlight from the hand.
	void Tick(UPlayerPawn* pawn);

	// On release of the same hand's button: selects the highlighted entry by object, never by
	// InventoryGroup, so two weapons sharing a group are both reachable. Closes either way.
	void Commit(int hand, UPlayerPawn* pawn);

	// Closes without selecting anything.
	void Close();

private:
	void RebuildEntries(UPlayerPawn* pawn);
	void LayoutSlots();
	void BuildPlaneBasis();
	void UpdateHighlight(const vec3& gripPosition);

	VRSubsystem* vr = nullptr;
	const VRHands* hands = nullptr;

	bool Active = false;
	bool Weapon = false;
	int Hand = 0;

	// Captured once on open: re-deriving it from the head each frame would spin the layout under the hand
	vec3 Center = vec3(0.0f);
	vec3 PlaneNormal = vec3(1.0f, 0.0f, 0.0f);
	vec3 PlaneRight = vec3(0.0f, 1.0f, 0.0f);
	vec3 PlaneUp = vec3(0.0f, 0.0f, 1.0f);

	Array<Entry> Entries;
	int Highlighted = -1;
};
