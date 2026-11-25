#pragma once

#include <surrealwidgets/core/widget.h>

class TextLabel;
class CheckboxLabel;
class LineEdit;
class PushButton;

// The launcher's VR tab. Everything here maps onto LauncherSettings::VR (see VR/VRSettings.h) and takes
// effect on the next launch.
class VRSettingsPage : public Widget
{
public:
	VRSettingsPage(Widget* parent);

	void Save();

private:
	void OnResetButtonClicked();

	TextLabel* SessionLabel = nullptr;
	CheckboxLabel* EnableVR = nullptr;
	TextLabel* RenderScaleLabel = nullptr;
	LineEdit* RenderScale = nullptr;

	PushButton* ResetButton = nullptr;
};
