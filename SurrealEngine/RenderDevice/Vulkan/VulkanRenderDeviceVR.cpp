#include "Precomp.h"
#include "VulkanRenderDevice.h"
#include "VR/VRSubsystem.h"
#include <surrealgpu/vulkanbuilders.h>
#include <surrealwidgets/core/widget.h>

// VR eye targets for the Vulkan render device.
//
// Each eye owns a full set of scene textures and framebuffers sized to the runtime's recommended eye
// resolution. BeginEyeFrame swaps an eye's set into Textures/Framebuffers so Lock/draw/Unlock render
// into it unchanged; EndEyeFrame copies the post-processed image into the runtime's swapchain and swaps
// the desktop set back.

int VulkanRenderDevice::GetSceneWidth() const
{
	return CurrentEye >= 0 ? VRSys->GetRecommendedEyeWidth() : Viewport->GetNativePixelWidth();
}

int VulkanRenderDevice::GetSceneHeight() const
{
	return CurrentEye >= 0 ? VRSys->GetRecommendedEyeHeight() : Viewport->GetNativePixelHeight();
}

// Exchanges `resources` with what is installed on the managers. CreateSceneFramebuffer builds all of
// these from Textures->Scene, so they travel together. Being a swap, a second call restores the first.
void VulkanRenderDevice::SwapSceneResources(VREyeResources& resources)
{
	std::swap(resources.Scene, Textures->Scene);
	std::swap(resources.SceneFramebuffer, Framebuffers->SceneFramebuffer);
	for (int i = 0; i < 2; i++)
		std::swap(resources.PPImageFB[i], Framebuffers->PPImageFB[i]);
	for (int level = 0; level < NumBloomLevels; level++)
	{
		std::swap(resources.BloomBlurLevels[level].VTextureFB, Framebuffers->BloomBlurLevels[level].VTextureFB);
		std::swap(resources.BloomBlurLevels[level].HTextureFB, Framebuffers->BloomBlurLevels[level].HTextureFB);
	}
}

bool VulkanRenderDevice::BeginEyeFrame(int eyeIndex)
{
	if (!VRSys || !VRSys->IsActive() || CurrentEye >= 0 || eyeIndex < 0 || eyeIndex > 1)
		return false;

	SwapSceneResources(VREyes[eyeIndex]);
	CurrentEye = eyeIndex;
	return true;
}

void VulkanRenderDevice::EndEyeFrame(int eyeIndex)
{
	if (CurrentEye != eyeIndex)
		return;

	VkImage targetImage = VRSys->AcquireSwapchainImage(eyeIndex);
	if (targetImage && Textures->Scene)
	{
		auto cmdbuffer = Commands->GetDrawCommands();
		int w = Textures->Scene->Width;
		int h = Textures->Scene->Height;

		// Unlock left the post-processed image in PPImage[0], ready for sampling
		PipelineBarrier()
			.AddImage(targetImage, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 0, VK_ACCESS_TRANSFER_WRITE_BIT)
			.AddImage(Textures->Scene->PPImage[0].get(), VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, VK_ACCESS_SHADER_READ_BIT, VK_ACCESS_TRANSFER_READ_BIT)
			.Execute(cmdbuffer, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT | VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT);

		VkImageBlit region = {};
		region.srcSubresource = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1 };
		region.srcOffsets[1] = { w, h, 1 };
		region.dstSubresource = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1 };
		region.dstOffsets[1] = { w, h, 1 };
		cmdbuffer->blitImage(Textures->Scene->PPImage[0]->image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, targetImage, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &region, VK_FILTER_NEAREST);

		PipelineBarrier()
			.AddImage(targetImage, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, VK_ACCESS_TRANSFER_WRITE_BIT, VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT)
			.AddImage(Textures->Scene->PPImage[0].get(), VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_ACCESS_TRANSFER_READ_BIT, VK_ACCESS_SHADER_READ_BIT)
			.Execute(cmdbuffer, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT | VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT);

		// The copy must be complete before the image is released to the compositor
		SubmitAndWait(false, 0, 0, false);
	}
	if (targetImage)
		VRSys->ReleaseSwapchainImage(eyeIndex);

	SwapSceneResources(VREyes[eyeIndex]);
	CurrentEye = -1;
}
