#include "Precomp.h"
#include "VRSettingsPage.h"
#include "LauncherSettings.h"
#include <surrealwidgets/widgets/textlabel/textlabel.h>
#include <surrealwidgets/widgets/checkboxlabel/checkboxlabel.h>
#include <surrealwidgets/widgets/lineedit/lineedit.h>
#include <surrealwidgets/widgets/pushbutton/pushbutton.h>
#include <surrealwidgets/widgets/layout/vboxlayout.h>
#include <surrealwidgets/widgets/layout/hboxlayout.h>
#include <algorithm>

VRSettingsPage::VRSettingsPage(Widget* parent) : Widget(parent)
{
	SessionLabel = new TextLabel(this);
	EnableVR = new CheckboxLabel(this);
	RenderScaleLabel = new TextLabel(this);
	RenderScale = new LineEdit(this);
	ResetButton = new PushButton(this);

	SessionLabel->SetText("Session:");
	if (VRSettings::Available())
	{
		EnableVR->SetText("Enable VR (experimental, requires Vulkan and a running OpenXR runtime)");
	}
	else
	{
		EnableVR->SetText("Enable VR (not available - this build was compiled without OpenXR support)");
		EnableVR->SetDisabled(true);
	}
	RenderScaleLabel->SetText("Render scale (% of the headset's recommended resolution):");
	RenderScale->SetIntrinsicSize(3);
	ResetButton->SetText("Reset to defaults");
	ResetButton->OnClick = [this]() { OnResetButtonClicked(); };

	const auto& settings = LauncherSettings::Get();
	EnableVR->SetChecked(settings.VR.Enabled);
	RenderScale->SetTextInt(settings.VR.RenderScale);

	auto renderScaleLayout = new HBoxLayout();
	renderScaleLayout->AddWidget(RenderScaleLabel);
	renderScaleLayout->AddWidget(RenderScale);
	renderScaleLayout->AddStretch();

	auto resetButtonLayout = new HBoxLayout();
	resetButtonLayout->AddWidget(ResetButton);
	resetButtonLayout->AddStretch();

	auto mainLayout = new VBoxLayout();
	mainLayout->AddWidget(SessionLabel);
	mainLayout->AddWidget(EnableVR);
	mainLayout->AddLayout(renderScaleLayout);
	mainLayout->AddStretch();
	mainLayout->AddLayout(resetButtonLayout);
	SetLayout(mainLayout);
}

void VRSettingsPage::Save()
{
	auto& settings = LauncherSettings::Get();

	// VR needs the Vulkan device, which the video page owns; it saves first (LauncherWindow::Save).
	settings.VR.Enabled = EnableVR->GetChecked() && settings.RenderDevice.Type == RenderDeviceType::Vulkan;

	int renderScale = RenderScale->GetTextInt();
	if (renderScale > 0)
		settings.VR.RenderScale = std::clamp(renderScale, 10, 200);
}

void VRSettingsPage::OnResetButtonClicked()
{
	EnableVR->SetChecked(false);
	RenderScale->SetTextInt(100);
}
