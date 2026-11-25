#include "Precomp.h"
#include "VRSettings.h"
#include <cstdlib>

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
	// A missing key reads as 0, which would mean a zero-sized eye swapchain.
	int renderScale = vr["RenderScale"].to_int();
	if (renderScale > 0)
		RenderScale = renderScale;
}

JsonValue VRSettings::Save() const
{
	JsonValue vr = Loaded;
	vr["Enabled"] = JsonValue::boolean(Enabled);
	vr["RenderScale"] = JsonValue::number(RenderScale);
	return vr;
}
