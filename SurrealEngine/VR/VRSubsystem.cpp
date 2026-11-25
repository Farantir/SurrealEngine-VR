#include "Precomp.h"
#include "VRSubsystem.h"

std::unique_ptr<VRSubsystem> VRSubsystem::Create(bool enabled, int renderScalePercent)
{
	(void)enabled;
	(void)renderScalePercent;
	return std::make_unique<NullVRSubsystem>();
}
