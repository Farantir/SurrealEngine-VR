#include "Precomp.h"
#include "VRSettings.h"
#include <algorithm>
#include <cstdlib>

const char* const VRSettings::ButtonNames[VRSubsystem::ButtonCount] =
	{ "Trigger", "Grip", "A", "B", "ThumbstickClick", "Menu", "Trackpad" };

namespace
{
	const char* const HandNames[VRSubsystem::HandCount] = { "Left", "Right" };

	bool Has(const JsonValue& obj, const char* key)
	{
		return obj.properties().find(key) != obj.properties().end();
	}

	// Enums are stored by name. An unknown or missing name keeps the default.
	template<typename T, size_t N>
	void LoadEnum(const JsonValue& vr, const char* key, T& value, const char* const (&names)[N])
	{
		const std::string& name = vr[key].to_string();
		for (size_t i = 0; i < N; i++)
		{
			if (name == names[i])
				value = (T)i;
		}
	}

	template<typename T, size_t N>
	JsonValue SaveEnum(T value, const char* const (&names)[N])
	{
		return JsonValue::string(names[std::min((size_t)value, N - 1)]);
	}

	// A missing key reads as 0, which for these would silently disable the feature.
	void LoadPositive(const JsonValue& vr, const char* key, int& value)
	{
		int v = vr[key].to_int();
		if (v > 0)
			value = v;
	}

	// Where 0 is a meaningful value, only a present key overrides the default.
	void LoadInt(const JsonValue& vr, const char* key, int& value)
	{
		if (Has(vr, key))
			value = vr[key].to_int();
	}

	void LoadBool(const JsonValue& vr, const char* key, bool& value)
	{
		if (Has(vr, key))
			value = vr[key].to_boolean();
	}

	const char* const MovementReferenceNames[] = { "Controller", "Head" };
	const char* const TurnModeNames[] = { "Snap", "Smooth", "Off" };

	std::string ButtonKey(int hand, int button)
	{
		return std::string(HandNames[hand]) + "." + VRSettings::ButtonNames[button];
	}
}

bool VRSettings::Available()
{
#ifdef USE_OPENXR
	return true;
#else
	return false;
#endif
}

bool VRSettings::IsEnabled() const
{
	if (const char* env = std::getenv("SE_VR"))
	{
		if (*env)
			return *env != '0';
	}
	return Enabled;
}

void VRSettings::Load(const JsonValue& vr)
{
	if (!vr.is_object())
		return;
	Loaded = vr;

	Enabled = vr["Enabled"].to_boolean();
	LoadPositive(vr, "RenderScale", RenderScale);

	LoadEnum(vr, "MovementReference", MovementReference, MovementReferenceNames);
	LoadEnum(vr, "MovementHand", MovementHand, HandNames);
	// Follows the stick hand for files written before this key existed
	MovementDirectionHand = MovementHand;
	LoadEnum(vr, "MovementDirectionHand", MovementDirectionHand, HandNames);
	LoadEnum(vr, "TurnMode", TurnMode, TurnModeNames);
	LoadPositive(vr, "SnapTurnDegrees", SnapTurnDegrees);
	LoadPositive(vr, "SmoothTurnDegreesPerSecond", SmoothTurnDegreesPerSecond);
	if (Has(vr, "StickDeadzone"))
	{
		float deadzone = vr["StickDeadzone"].to_float();
		if (deadzone >= 0.0f && deadzone < 1.0f)
			StickDeadzone = deadzone;
	}
	LoadBool(vr, "RoomScaleMovement", RoomScaleMovement);

	LoadEnum(vr, "WeaponHand", WeaponHand, HandNames);
	LoadEnum(vr, "MenuPointerHand", MenuPointerHand, HandNames);
	LoadEnum(vr, "HudHand", HudHand, HandNames);
	LoadPositive(vr, "HandColliderRadius", HandColliderRadius);
	if (Has(vr, "PickupHands"))
		PickupHands = (VRPickupHands)std::clamp(vr["PickupHands"].to_int(), 0, 2);
	LoadInt(vr, "WeaponScalePercent", WeaponScalePercent);
	LoadInt(vr, "WeaponForwardOffsetCm", WeaponForwardOffsetCm);
	LoadInt(vr, "WeaponRightOffsetCm", WeaponRightOffsetCm);
	LoadInt(vr, "WeaponUpOffsetCm", WeaponUpOffsetCm);
	LoadInt(vr, "WeaponPitchOffsetDegrees", WeaponPitchOffsetDegrees);
	LoadInt(vr, "WeaponYawOffsetDegrees", WeaponYawOffsetDegrees);
	LoadInt(vr, "WeaponRollOffsetDegrees", WeaponRollOffsetDegrees);

	LoadInt(vr, "ItemScalePercent", ItemScalePercent);
	LoadInt(vr, "ItemForwardOffsetCm", ItemForwardOffsetCm);
	LoadInt(vr, "ItemRightOffsetCm", ItemRightOffsetCm);
	LoadInt(vr, "ItemUpOffsetCm", ItemUpOffsetCm);
	LoadInt(vr, "ItemPitchOffsetDegrees", ItemPitchOffsetDegrees);
	LoadInt(vr, "ItemYawOffsetDegrees", ItemYawOffsetDegrees);
	LoadInt(vr, "ItemRollOffsetDegrees", ItemRollOffsetDegrees);

	LoadPositive(vr, "WheelRadiusCm", WheelRadiusCm);
	LoadPositive(vr, "WheelSelectDeadzoneCm", WheelSelectDeadzoneCm);
	LoadInt(vr, "WheelEntryScalePercent", WheelEntryScalePercent);
	LoadInt(vr, "WheelItemScalePercent", WheelItemScalePercent);
	LoadInt(vr, "WheelIconScalePercent", WheelIconScalePercent);

	LoadPositive(vr, "HudTabletWidthCm", HudTabletWidthCm);
	LoadInt(vr, "HudTabletForearmOffsetCm", HudTabletForearmOffsetCm);
	LoadInt(vr, "HudTabletWristOffsetCm", HudTabletWristOffsetCm);

	LoadBool(vr, "Crosshair", Crosshair);
	LoadPositive(vr, "CrosshairSizePercent", CrosshairSizePercent);
	LoadBool(vr, "AimLaser", AimLaser);

	// An empty string is a deliberately unbound button, so any present key is taken verbatim.
	if (Has(vr, "ButtonCommands"))
	{
		const JsonValue& buttons = vr["ButtonCommands"];
		for (int hand = 0; hand < VRSubsystem::HandCount; hand++)
		{
			for (int button = 0; button < VRSubsystem::ButtonCount; button++)
			{
				std::string key = ButtonKey(hand, button);
				if (Has(buttons, key.c_str()))
					ButtonCommands[hand][button] = buttons[key].to_string();
			}
		}
	}
}

JsonValue VRSettings::Save() const
{
	JsonValue vr = Loaded;
	vr["Enabled"] = JsonValue::boolean(Enabled);
	vr["RenderScale"] = JsonValue::number(RenderScale);

	vr["MovementReference"] = SaveEnum(MovementReference, MovementReferenceNames);
	vr["MovementHand"] = SaveEnum(MovementHand, HandNames);
	vr["MovementDirectionHand"] = SaveEnum(MovementDirectionHand, HandNames);
	vr["TurnMode"] = SaveEnum(TurnMode, TurnModeNames);
	vr["SnapTurnDegrees"] = JsonValue::number(SnapTurnDegrees);
	vr["SmoothTurnDegreesPerSecond"] = JsonValue::number(SmoothTurnDegreesPerSecond);
	vr["StickDeadzone"] = JsonValue::number(StickDeadzone);
	vr["RoomScaleMovement"] = JsonValue::boolean(RoomScaleMovement);

	vr["WeaponHand"] = SaveEnum(WeaponHand, HandNames);
	vr["MenuPointerHand"] = SaveEnum(MenuPointerHand, HandNames);
	vr["HudHand"] = SaveEnum(HudHand, HandNames);
	vr["HandColliderRadius"] = JsonValue::number(HandColliderRadius);
	vr["PickupHands"] = JsonValue::number((int)PickupHands);
	vr["WeaponScalePercent"] = JsonValue::number(WeaponScalePercent);
	vr["WeaponForwardOffsetCm"] = JsonValue::number(WeaponForwardOffsetCm);
	vr["WeaponRightOffsetCm"] = JsonValue::number(WeaponRightOffsetCm);
	vr["WeaponUpOffsetCm"] = JsonValue::number(WeaponUpOffsetCm);
	vr["WeaponPitchOffsetDegrees"] = JsonValue::number(WeaponPitchOffsetDegrees);
	vr["WeaponYawOffsetDegrees"] = JsonValue::number(WeaponYawOffsetDegrees);
	vr["WeaponRollOffsetDegrees"] = JsonValue::number(WeaponRollOffsetDegrees);

	vr["ItemScalePercent"] = JsonValue::number(ItemScalePercent);
	vr["ItemForwardOffsetCm"] = JsonValue::number(ItemForwardOffsetCm);
	vr["ItemRightOffsetCm"] = JsonValue::number(ItemRightOffsetCm);
	vr["ItemUpOffsetCm"] = JsonValue::number(ItemUpOffsetCm);
	vr["ItemPitchOffsetDegrees"] = JsonValue::number(ItemPitchOffsetDegrees);
	vr["ItemYawOffsetDegrees"] = JsonValue::number(ItemYawOffsetDegrees);
	vr["ItemRollOffsetDegrees"] = JsonValue::number(ItemRollOffsetDegrees);

	vr["WheelRadiusCm"] = JsonValue::number(WheelRadiusCm);
	vr["WheelSelectDeadzoneCm"] = JsonValue::number(WheelSelectDeadzoneCm);
	vr["WheelEntryScalePercent"] = JsonValue::number(WheelEntryScalePercent);
	vr["WheelItemScalePercent"] = JsonValue::number(WheelItemScalePercent);
	vr["WheelIconScalePercent"] = JsonValue::number(WheelIconScalePercent);

	vr["HudTabletWidthCm"] = JsonValue::number(HudTabletWidthCm);
	vr["HudTabletForearmOffsetCm"] = JsonValue::number(HudTabletForearmOffsetCm);
	vr["HudTabletWristOffsetCm"] = JsonValue::number(HudTabletWristOffsetCm);

	vr["Crosshair"] = JsonValue::boolean(Crosshair);
	vr["CrosshairSizePercent"] = JsonValue::number(CrosshairSizePercent);
	vr["AimLaser"] = JsonValue::boolean(AimLaser);

	JsonValue buttons = JsonValue::object();
	for (int hand = 0; hand < VRSubsystem::HandCount; hand++)
	{
		for (int button = 0; button < VRSubsystem::ButtonCount; button++)
			buttons[ButtonKey(hand, button)] = JsonValue::string(ButtonCommands[hand][button]);
	}
	vr["ButtonCommands"] = std::move(buttons);
	return vr;
}
