#pragma once

#include "Utils/JsonValue.h"

// The "VR" object in Settings.json, edited from the launcher's VR tab. LauncherSettings owns one of
// these and hands it its JSON object; the keys are unchanged from the original VR fork, so existing
// settings files keep working.
struct VRSettings
{
	// Session
	bool Enabled = false;
	// Percentage of the OpenXR runtime's recommended per-eye resolution to render at.
	int RenderScale = 100;

	// Whether this build was compiled with OpenXR at all.
	static bool Available();

	// Enabled, unless the SE_VR environment variable overrides it (1 = on, 0 = off) for this run only.
	bool IsEnabled() const;

	void Load(const JsonValue& vr);
	JsonValue Save() const;

private:
	// What was loaded, so keys this build does not know about survive a save.
	JsonValue Loaded = JsonValue::object();
};
