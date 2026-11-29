#include "Precomp.h"
#include "VulkanRenderDevice.h"
#include "CachedTexture.h"
#include "Packages/Engine/Resources/Level/UModel.h"
#include "VR/VRSubsystem.h"
#include <surrealgpu/vulkanbuilders.h>
#include <surrealwidgets/core/widget.h>

// VR eye targets for the Vulkan render device.
//
// Each eye owns a full set of scene textures and framebuffers sized to the runtime's recommended eye
// resolution. BeginEyeFrame swaps an eye's set into Textures/Framebuffers so Lock/draw/Unlock render
// into it unchanged; EndEyeFrame copies the post-processed image into the runtime's swapchain and swaps
// the desktop set back. The UI canvas works the same way: a third set, rendered to offscreen and then
// sampled by DrawTexturedQuad3D while an eye is drawn.
//
// Nothing is submitted per target: the canvas and both eyes go to the GPU in one submit in
// EndStereoFrame, so the CPU records the next eye instead of waiting for the GPU after each one.

int VulkanRenderDevice::GetSceneWidth() const
{
	if (CurrentEye == UICanvasTarget)
		return UICanvasWidth;
	return CurrentEye >= 0 ? VRSys->GetRecommendedEyeWidth() : Viewport->GetNativePixelWidth();
}

int VulkanRenderDevice::GetSceneHeight() const
{
	if (CurrentEye == UICanvasTarget)
		return UICanvasHeight;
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
	}
	EyeImageAcquired[eyeIndex] = targetImage != nullptr;

	SwapSceneResources(VREyes[eyeIndex]);
	CurrentEye = -1;
}

void VulkanRenderDevice::EndStereoFrame()
{
	if (CurrentEye >= 0)
		return;

	// One submit and wait for the canvas and both eyes. OpenXR only needs the copies submitted, not
	// finished, before an image is released.
	SubmitAndWait(false, 0, 0, false);
	for (int eye = 0; eye < 2; eye++)
	{
		if (EyeImageAcquired[eye])
			VRSys->ReleaseSwapchainImage(eye);
		EyeImageAcquired[eye] = false;
	}
}

bool VulkanRenderDevice::BeginUICanvasFrame(int width, int height)
{
	if (!VRSys || !VRSys->IsActive() || CurrentEye >= 0 || width <= 0 || height <= 0)
		return false;

	// Lock is about to recreate the canvas, which destroys the view DrawTexturedQuad3D has bound
	if (UICanvas.Scene && (UICanvas.Scene->Width != width || UICanvas.Scene->Height != height || UICanvas.Scene->Multisample != GetSettingsMultisample()))
	{
		DescriptorSets->ClearCache();
		Textures->ClearAllBindlessIndexes();
	}

	UICanvasWidth = width;
	UICanvasHeight = height;
	SwapSceneResources(UICanvas);
	CurrentEye = UICanvasTarget;
	return true;
}

void VulkanRenderDevice::EndUICanvasFrame()
{
	if (CurrentEye != UICanvasTarget)
		return;

	// Unlock already left the post-processed canvas in PPImage[0], ready for sampling
	SwapSceneResources(UICanvas);
	CurrentEye = -1;
}

void VulkanRenderDevice::DrawTexturedQuad3D(SceneNode* Frame, const vec3 Corners[4], const vec2 UVs[4], uint32_t InPolyFlags)
{
	if (!UICanvas.Scene || CurrentEye == UICanvasTarget)
		return;

	SetSceneNode(Frame);

	uint32_t PolyFlags = ApplyPrecedenceRules(InPolyFlags);
	SetPipeline(RenderPasses->GetPipeline(PolyFlags, false));
	ivec4 textureBinds(DescriptorSets->GetViewArrayIndex(UICanvas.Scene->PPImageView[0].get(), Samplers->PPLinearClamp.get()), 0, 0, 0);

	auto alloc = ReserveVertices(4, 6);
	if (alloc.vptr)
	{
		for (int i = 0; i < 4; i++)
			alloc.vptr[i] = { 0, Corners[i], UVs[i], vec2(0.0f), vec2(0.0f), vec2(0.0f), vec4(1.0f), textureBinds };

		uint32_t vpos = alloc.vpos;
		uint32_t* iptr = alloc.iptr;
		iptr[0] = vpos;
		iptr[1] = vpos + 1;
		iptr[2] = vpos + 2;
		iptr[3] = vpos;
		iptr[4] = vpos + 2;
		iptr[5] = vpos + 3;

		UseVertices(4, 6);
	}
}
