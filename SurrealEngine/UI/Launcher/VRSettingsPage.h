#pragma once

#include <surrealwidgets/core/widget.h>
#include "VR/VRSubsystem.h"

class TextLabel;
class CheckboxLabel;
class LineEdit;
class PushButton;
class Dropdown;
class ScrollWidget;
class VBoxLayout;
struct VRSettings;

// The launcher's VR tab. Everything here maps onto LauncherSettings::VR (see VR/VRSettings.h) and takes
// effect on the next launch. The content is taller than the window, so it lives in a scroll area.
class VRSettingsPage : public Widget
{
public:
	VRSettingsPage(Widget* parent);

	void Save();

protected:
	void OnGeometryChanged() override;

private:
	void Load(const VRSettings& settings);
	void OnResetButtonClicked();

	TextLabel* AddHeading(VBoxLayout* layout, const std::string& text);
	LineEdit* AddNumberRow(VBoxLayout* layout, const std::string& label);
	Dropdown* AddDropdownRow(VBoxLayout* layout, const std::string& label, std::initializer_list<const char*> items);
	CheckboxLabel* AddCheckbox(VBoxLayout* layout, const std::string& label);

	ScrollWidget* ScrollArea = nullptr;
	Widget* Container = nullptr;

	// Session
	CheckboxLabel* EnableVR = nullptr;
	LineEdit* RenderScale = nullptr;

	// Locomotion
	Dropdown* MovementReference = nullptr;
	Dropdown* MovementHand = nullptr;
	Dropdown* MovementDirectionHand = nullptr;
	LineEdit* Deadzone = nullptr;
	CheckboxLabel* RoomScaleMovement = nullptr;
	Dropdown* TurnMode = nullptr;
	LineEdit* SnapTurnDegrees = nullptr;
	LineEdit* SmoothTurnSpeed = nullptr;

	// Hands
	Dropdown* WeaponHand = nullptr;
	Dropdown* MenuPointerHand = nullptr;
	Dropdown* HudHand = nullptr;
	LineEdit* HandColliderRadius = nullptr;
	Dropdown* PickupHands = nullptr;

	// Weapon placement, and the same for the active item (Scale, Forward, Right, Up, Pitch, Yaw, Roll)
	struct PlacementRows
	{
		LineEdit* Scale = nullptr;
		LineEdit* Offset[6] = {};
	};
	PlacementRows AddPlacementRows(VBoxLayout* layout, const std::string& heading);
	PlacementRows WeaponPlacement;
	PlacementRows ItemPlacement;

	// Wheel
	LineEdit* WheelRadius = nullptr;
	LineEdit* WheelDeadzone = nullptr;
	LineEdit* WheelWeaponScale = nullptr;
	LineEdit* WheelItemScale = nullptr;
	LineEdit* WheelIconScale = nullptr;

	// HUD tablet
	LineEdit* TabletWidth = nullptr;
	LineEdit* TabletForearmOffset = nullptr;
	LineEdit* TabletWristOffset = nullptr;

	// Aim indicator
	CheckboxLabel* Crosshair = nullptr;
	LineEdit* CrosshairSize = nullptr;
	CheckboxLabel* AimLaser = nullptr;

	// Bindings, [hand][button]. Index into the fixed command list in the .cpp; 0 is "Unbound".
	Dropdown* ButtonCommand[VRSubsystem::HandCount][VRSubsystem::ButtonCount] = {};

	PushButton* ResetButton = nullptr;
};
