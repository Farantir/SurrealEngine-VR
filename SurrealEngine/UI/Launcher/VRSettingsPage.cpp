#include "Precomp.h"
#include "VRSettingsPage.h"
#include "LauncherSettings.h"
#include <surrealwidgets/widgets/textlabel/textlabel.h>
#include <surrealwidgets/widgets/checkboxlabel/checkboxlabel.h>
#include <surrealwidgets/widgets/lineedit/lineedit.h>
#include <surrealwidgets/widgets/dropdown/dropdown.h>
#include <surrealwidgets/widgets/pushbutton/pushbutton.h>
#include <surrealwidgets/widgets/scrollwidget/scrollwidget.h>
#include <surrealwidgets/widgets/layout/vboxlayout.h>
#include <surrealwidgets/widgets/layout/hboxlayout.h>
#include <algorithm>
#include <cmath>

namespace
{
	const char* const ButtonDisplayNames[VRSubsystem::ButtonCount] =
	{
		"Trigger", "Grip", "A / X", "B / Y", "Thumbstick click", "Menu", "Trackpad"
	};

	// The commands offered for each button. "Unbound" must stay first: it is also what a stored command
	// not in this list shows as.
	struct ButtonCommandOption { const char* Label; const char* Value; };
	const ButtonCommandOption ButtonCommandOptions[] =
	{
		{ "Unbound", "" },
		{ "Fire", "Fire" },
		{ "Alt fire", "AltFire" },
		{ "Use / activate item", "ActivateItem" },
		{ "Next weapon", "NextWeapon" },
		{ "Previous weapon", "PrevWeapon" },
		{ "Jump", "Jump" },
		{ "Crouch", "Duck" },
		{ "Open menu", "OpenMenu" },
		{ "Open weapon wheel", "OpenWeaponWheel" },
		{ "Open item wheel", "OpenItemWheel" },
		{ "Recalibrate height", "RecalibrateHeight" },
	};
	const int ButtonCommandOptionCount = (int)(sizeof(ButtonCommandOptions) / sizeof(ButtonCommandOptions[0]));

	int ButtonCommandIndex(const std::string& command)
	{
		for (int i = 0; i < ButtonCommandOptionCount; i++)
		{
			if (command == ButtonCommandOptions[i].Value)
				return i;
		}
		return 0;
	}
}

VRSettingsPage::VRSettingsPage(Widget* parent) : Widget(parent)
{
	ScrollArea = new ScrollWidget(this);
	Container = ScrollArea->GetContainer();
	auto layout = new VBoxLayout();

	AddHeading(layout, "Session:");
	EnableVR = AddCheckbox(layout, VRSettings::Available() ?
		"Enable VR (experimental, requires Vulkan and a running OpenXR runtime)" :
		"Enable VR (not available - this build was compiled without OpenXR support)");
	EnableVR->SetDisabled(!VRSettings::Available());
	RenderScale = AddNumberRow(layout, "Render scale (% of the headset's recommended resolution):");

	AddHeading(layout, "Locomotion:");
	MovementReference = AddDropdownRow(layout, "Thumbstick forward follows:", { "Controller", "Head" });
	MovementHand = AddDropdownRow(layout, "Movement stick hand (the other stick turns, jumps and crouches):", { "Left", "Right" });
	MovementDirectionHand = AddDropdownRow(layout, "Controller that points the way:", { "Left", "Right" });
	Deadzone = AddNumberRow(layout, "Stick deadzone (%):");
	RoomScaleMovement = AddCheckbox(layout, "Move the player along when walking around the room");
	TurnMode = AddDropdownRow(layout, "Turning:", { "Snap", "Smooth", "Off (mouse only)" });
	SnapTurnDegrees = AddNumberRow(layout, "Snap turn angle (degrees):");
	SmoothTurnSpeed = AddNumberRow(layout, "Smooth turn speed (degrees per second):");

	AddHeading(layout, "Hands:");
	WeaponHand = AddDropdownRow(layout, "Weapon hand (aims and fires):", { "Left", "Right" });
	MenuPointerHand = AddDropdownRow(layout, "Menu pointer hand (its trigger clicks):", { "Left", "Right" });
	HudHand = AddDropdownRow(layout, "HUD tablet wrist:", { "Left", "Right" });
	HandColliderRadius = AddNumberRow(layout, "Hand reach for triggers, buttons and pickups (Unreal units):");
	PickupHands = AddDropdownRow(layout, "Hands that pick up items by touch:", { "Off", "Off hand only", "Both hands" });

	WeaponPlacement = AddPlacementRows(layout, "Weapon placement on the hand:");
	ItemPlacement = AddPlacementRows(layout, "Active item placement on the other hand:");

	AddHeading(layout, "Weapon and item wheel:");
	WheelRadius = AddNumberRow(layout, "Radius (cm):");
	WheelDeadzone = AddNumberRow(layout, "Centre distance that cancels (cm):");
	WheelWeaponScale = AddNumberRow(layout, "Weapon model scale (%):");
	WheelItemScale = AddNumberRow(layout, "Item model scale (%):");
	WheelIconScale = AddNumberRow(layout, "Icon scale, for items without a model (%):");

	AddHeading(layout, "HUD tablet:");
	TabletWidth = AddNumberRow(layout, "Width (cm):");
	TabletForearmOffset = AddNumberRow(layout, "Distance back along the forearm (cm):");
	TabletWristOffset = AddNumberRow(layout, "Height above the wrist (cm):");

	AddHeading(layout, "Aim indicator:");
	Crosshair = AddCheckbox(layout, "Show a crosshair where the weapon will hit");
	CrosshairSize = AddNumberRow(layout, "Crosshair size (%):");
	AimLaser = AddCheckbox(layout, "Show an aiming laser from the weapon");

	AddHeading(layout, "Controller buttons (left hand, right hand):");
	for (int button = 0; button < VRSubsystem::ButtonCount; button++)
	{
		auto row = new HBoxLayout();
		auto label = new TextLabel(Container);
		label->SetText(ButtonDisplayNames[button]);
		label->SetFixedWidth(120.0);
		row->AddWidget(label);
		for (int hand = 0; hand < VRSubsystem::HandCount; hand++)
		{
			Dropdown* dropdown = new Dropdown(Container);
			for (int i = 0; i < ButtonCommandOptionCount; i++)
				dropdown->AddItem(ButtonCommandOptions[i].Label);
			dropdown->SetMaxDisplayItems(ButtonCommandOptionCount);
			dropdown->SetFixedWidth(170.0);
			ButtonCommand[hand][button] = dropdown;
			row->AddWidget(dropdown);
		}
		row->AddStretch();
		layout->AddLayout(row);
	}

	ResetButton = new PushButton(Container);
	ResetButton->SetText("Reset to defaults");
	ResetButton->OnClick = [this]() { OnResetButtonClicked(); };
	auto resetRow = new HBoxLayout();
	resetRow->AddWidget(ResetButton);
	resetRow->AddStretch();
	layout->AddLayout(resetRow);
	layout->AddStretch();
	Container->SetLayout(layout);

	Load(LauncherSettings::Get().VR);
}

TextLabel* VRSettingsPage::AddHeading(VBoxLayout* layout, const std::string& text)
{
	auto label = new TextLabel(Container);
	label->SetText(text);
	layout->AddWidget(label);
	return label;
}

LineEdit* VRSettingsPage::AddNumberRow(VBoxLayout* layout, const std::string& text)
{
	auto label = new TextLabel(Container);
	label->SetText(text);
	auto edit = new LineEdit(Container);
	edit->SetIntrinsicSize(3);
	auto row = new HBoxLayout();
	row->AddWidget(label);
	row->AddWidget(edit);
	row->AddStretch();
	layout->AddLayout(row);
	return edit;
}

Dropdown* VRSettingsPage::AddDropdownRow(VBoxLayout* layout, const std::string& text, std::initializer_list<const char*> items)
{
	auto label = new TextLabel(Container);
	label->SetText(text);
	auto dropdown = new Dropdown(Container);
	for (const char* item : items)
		dropdown->AddItem(item);
	dropdown->SetMaxDisplayItems((int)items.size());
	dropdown->SetFixedWidth(170.0);
	auto row = new HBoxLayout();
	row->AddWidget(label);
	row->AddWidget(dropdown);
	row->AddStretch();
	layout->AddLayout(row);
	return dropdown;
}

VRSettingsPage::PlacementRows VRSettingsPage::AddPlacementRows(VBoxLayout* layout, const std::string& heading)
{
	PlacementRows rows;
	AddHeading(layout, heading);
	rows.Scale = AddNumberRow(layout, "Scale (%):");
	const char* const labels[6] = { "Forward (cm):", "Right (cm):", "Up (cm):", "Pitch (degrees):", "Yaw (degrees):", "Roll (degrees):" };
	for (int i = 0; i < 6; i++)
		rows.Offset[i] = AddNumberRow(layout, labels[i]);
	return rows;
}

CheckboxLabel* VRSettingsPage::AddCheckbox(VBoxLayout* layout, const std::string& text)
{
	auto checkbox = new CheckboxLabel(Container);
	checkbox->SetText(text);
	layout->AddWidget(checkbox);
	return checkbox;
}

void VRSettingsPage::OnGeometryChanged()
{
	ScrollArea->SetFrameGeometry(Rect::xywh(0.0, 0.0, GetWidth(), GetHeight()));
}

void VRSettingsPage::Load(const VRSettings& settings)
{
	EnableVR->SetChecked(settings.Enabled);
	RenderScale->SetTextInt(settings.RenderScale);

	MovementReference->SetSelectedItem((int)settings.MovementReference);
	MovementHand->SetSelectedItem((int)settings.MovementHand);
	MovementDirectionHand->SetSelectedItem((int)settings.MovementDirectionHand);
	Deadzone->SetTextInt((int)std::lround(settings.StickDeadzone * 100.0f));
	RoomScaleMovement->SetChecked(settings.RoomScaleMovement);
	TurnMode->SetSelectedItem((int)settings.TurnMode);
	SnapTurnDegrees->SetTextInt(settings.SnapTurnDegrees);
	SmoothTurnSpeed->SetTextInt(settings.SmoothTurnDegreesPerSecond);

	WeaponHand->SetSelectedItem((int)settings.WeaponHand);
	MenuPointerHand->SetSelectedItem((int)settings.MenuPointerHand);
	HudHand->SetSelectedItem((int)settings.HudHand);
	HandColliderRadius->SetTextInt(settings.HandColliderRadius);
	PickupHands->SetSelectedItem((int)settings.PickupHands);
	WeaponPlacement.Scale->SetTextInt(settings.WeaponScalePercent);
	WeaponPlacement.Offset[0]->SetTextInt(settings.WeaponForwardOffsetCm);
	WeaponPlacement.Offset[1]->SetTextInt(settings.WeaponRightOffsetCm);
	WeaponPlacement.Offset[2]->SetTextInt(settings.WeaponUpOffsetCm);
	WeaponPlacement.Offset[3]->SetTextInt(settings.WeaponPitchOffsetDegrees);
	WeaponPlacement.Offset[4]->SetTextInt(settings.WeaponYawOffsetDegrees);
	WeaponPlacement.Offset[5]->SetTextInt(settings.WeaponRollOffsetDegrees);

	ItemPlacement.Scale->SetTextInt(settings.ItemScalePercent);
	ItemPlacement.Offset[0]->SetTextInt(settings.ItemForwardOffsetCm);
	ItemPlacement.Offset[1]->SetTextInt(settings.ItemRightOffsetCm);
	ItemPlacement.Offset[2]->SetTextInt(settings.ItemUpOffsetCm);
	ItemPlacement.Offset[3]->SetTextInt(settings.ItemPitchOffsetDegrees);
	ItemPlacement.Offset[4]->SetTextInt(settings.ItemYawOffsetDegrees);
	ItemPlacement.Offset[5]->SetTextInt(settings.ItemRollOffsetDegrees);

	WheelRadius->SetTextInt(settings.WheelRadiusCm);
	WheelDeadzone->SetTextInt(settings.WheelSelectDeadzoneCm);
	WheelWeaponScale->SetTextInt(settings.WheelEntryScalePercent);
	WheelItemScale->SetTextInt(settings.WheelItemScalePercent);
	WheelIconScale->SetTextInt(settings.WheelIconScalePercent);

	TabletWidth->SetTextInt(settings.HudTabletWidthCm);
	TabletForearmOffset->SetTextInt(settings.HudTabletForearmOffsetCm);
	TabletWristOffset->SetTextInt(settings.HudTabletWristOffsetCm);

	Crosshair->SetChecked(settings.Crosshair);
	CrosshairSize->SetTextInt(settings.CrosshairSizePercent);
	AimLaser->SetChecked(settings.AimLaser);

	for (int hand = 0; hand < VRSubsystem::HandCount; hand++)
	{
		for (int button = 0; button < VRSubsystem::ButtonCount; button++)
			ButtonCommand[hand][button]->SetSelectedItem(ButtonCommandIndex(settings.ButtonCommands[hand][button]));
	}
}

void VRSettingsPage::Save()
{
	auto& settings = LauncherSettings::Get();
	VRSettings& vr = settings.VR;

	// VR needs the Vulkan device, which the video page owns; it saves first (LauncherWindow::Save).
	vr.Enabled = EnableVR->GetChecked() && settings.RenderDevice.Type == RenderDeviceType::Vulkan;

	int renderScale = RenderScale->GetTextInt();
	if (renderScale > 0)
		vr.RenderScale = std::clamp(renderScale, 10, 200);

	vr.MovementReference = (VRMovementReference)std::max(MovementReference->GetSelectedItem(), 0);
	vr.MovementHand = (VRHand)std::max(MovementHand->GetSelectedItem(), 0);
	vr.MovementDirectionHand = (VRHand)std::max(MovementDirectionHand->GetSelectedItem(), 0);
	vr.StickDeadzone = std::clamp(Deadzone->GetTextInt(), 0, 95) / 100.0f;
	vr.RoomScaleMovement = RoomScaleMovement->GetChecked();
	vr.TurnMode = (VRTurnMode)std::max(TurnMode->GetSelectedItem(), 0);
	if (SnapTurnDegrees->GetTextInt() > 0)
		vr.SnapTurnDegrees = std::clamp(SnapTurnDegrees->GetTextInt(), 1, 180);
	if (SmoothTurnSpeed->GetTextInt() > 0)
		vr.SmoothTurnDegreesPerSecond = std::clamp(SmoothTurnSpeed->GetTextInt(), 1, 720);

	vr.WeaponHand = (VRHand)std::max(WeaponHand->GetSelectedItem(), 0);
	vr.MenuPointerHand = (VRHand)std::max(MenuPointerHand->GetSelectedItem(), 0);
	vr.HudHand = (VRHand)std::max(HudHand->GetSelectedItem(), 0);
	if (HandColliderRadius->GetTextInt() > 0)
		vr.HandColliderRadius = std::clamp(HandColliderRadius->GetTextInt(), 1, 100);
	vr.PickupHands = (VRPickupHands)std::clamp(PickupHands->GetSelectedItem(), 0, 2);
	if (WeaponPlacement.Scale->GetTextInt() > 0)
		vr.WeaponScalePercent = std::clamp(WeaponPlacement.Scale->GetTextInt(), 1, 5000);
	vr.WeaponForwardOffsetCm = std::clamp(WeaponPlacement.Offset[0]->GetTextInt(), -100, 100);
	vr.WeaponRightOffsetCm = std::clamp(WeaponPlacement.Offset[1]->GetTextInt(), -100, 100);
	vr.WeaponUpOffsetCm = std::clamp(WeaponPlacement.Offset[2]->GetTextInt(), -100, 100);
	vr.WeaponPitchOffsetDegrees = std::clamp(WeaponPlacement.Offset[3]->GetTextInt(), -180, 180);
	vr.WeaponYawOffsetDegrees = std::clamp(WeaponPlacement.Offset[4]->GetTextInt(), -180, 180);
	vr.WeaponRollOffsetDegrees = std::clamp(WeaponPlacement.Offset[5]->GetTextInt(), -180, 180);

	if (ItemPlacement.Scale->GetTextInt() > 0)
		vr.ItemScalePercent = std::clamp(ItemPlacement.Scale->GetTextInt(), 1, 5000);
	vr.ItemForwardOffsetCm = std::clamp(ItemPlacement.Offset[0]->GetTextInt(), -100, 100);
	vr.ItemRightOffsetCm = std::clamp(ItemPlacement.Offset[1]->GetTextInt(), -100, 100);
	vr.ItemUpOffsetCm = std::clamp(ItemPlacement.Offset[2]->GetTextInt(), -100, 100);
	vr.ItemPitchOffsetDegrees = std::clamp(ItemPlacement.Offset[3]->GetTextInt(), -180, 180);
	vr.ItemYawOffsetDegrees = std::clamp(ItemPlacement.Offset[4]->GetTextInt(), -180, 180);
	vr.ItemRollOffsetDegrees = std::clamp(ItemPlacement.Offset[5]->GetTextInt(), -180, 180);

	if (WheelRadius->GetTextInt() > 0)
		vr.WheelRadiusCm = std::clamp(WheelRadius->GetTextInt(), 1, 100);
	if (WheelDeadzone->GetTextInt() > 0)
		vr.WheelSelectDeadzoneCm = std::clamp(WheelDeadzone->GetTextInt(), 1, 100);
	vr.WheelEntryScalePercent = std::clamp(WheelWeaponScale->GetTextInt(), 0, 5000);
	vr.WheelItemScalePercent = std::clamp(WheelItemScale->GetTextInt(), 0, 5000);
	vr.WheelIconScalePercent = std::clamp(WheelIconScale->GetTextInt(), 0, 5000);

	if (TabletWidth->GetTextInt() > 0)
		vr.HudTabletWidthCm = std::clamp(TabletWidth->GetTextInt(), 5, 100);
	vr.HudTabletForearmOffsetCm = std::clamp(TabletForearmOffset->GetTextInt(), -100, 100);
	vr.HudTabletWristOffsetCm = std::clamp(TabletWristOffset->GetTextInt(), -100, 100);

	vr.Crosshair = Crosshair->GetChecked();
	if (CrosshairSize->GetTextInt() > 0)
		vr.CrosshairSizePercent = std::clamp(CrosshairSize->GetTextInt(), 1, 1000);
	vr.AimLaser = AimLaser->GetChecked();

	// A command the list does not offer (hand-edited Settings.json) shows and saves as unbound
	for (int hand = 0; hand < VRSubsystem::HandCount; hand++)
	{
		for (int button = 0; button < VRSubsystem::ButtonCount; button++)
		{
			int index = ButtonCommand[hand][button]->GetSelectedItem();
			if (index >= 0 && index < ButtonCommandOptionCount)
				vr.ButtonCommands[hand][button] = ButtonCommandOptions[index].Value;
		}
	}
}

void VRSettingsPage::OnResetButtonClicked()
{
	Load(VRSettings());
}
