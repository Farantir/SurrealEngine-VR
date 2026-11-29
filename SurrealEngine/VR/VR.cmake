# VR support (OpenXR). Included from the top-level CMakeLists.txt, which only adds
# ${SURREAL_VR_SOURCES} to SurrealCommon and calls surreal_vr_configure(SurrealCommon).
#
# ENABLE_OPENXR compiles in OpenXR (requires Python3 at build time). VR stays opt-in at runtime;
# without it every VR hook runs against a NullVRSubsystem.

option(ENABLE_OPENXR "Compile in OpenXR support for VR (still opt-in at runtime). Requires Python3 at build time." ON)

set(SURREAL_VR_SOURCES
	SurrealEngine/RenderDevice/Vulkan/VulkanRenderDeviceVR.cpp
	SurrealEngine/VR/VRRenderer.cpp
	SurrealEngine/VR/VRRenderer.h
	SurrealEngine/VR/VRActorDraw.cpp
	SurrealEngine/VR/VRActorDraw.h
	SurrealEngine/VR/VRAimIndicator.cpp
	SurrealEngine/VR/VRAimIndicator.h
	SurrealEngine/VR/VRHands.cpp
	SurrealEngine/VR/VRHands.h
	SurrealEngine/VR/VRHud.cpp
	SurrealEngine/VR/VRHud.h
	SurrealEngine/VR/VRMenu.cpp
	SurrealEngine/VR/VRMenu.h
	SurrealEngine/VR/VRModule.cpp
	SurrealEngine/VR/VRPlayerInput.cpp
	SurrealEngine/VR/VRPlayerInput.h
	SurrealEngine/VR/VRModule.h
	SurrealEngine/VR/VRWheel.cpp
	SurrealEngine/VR/VRWheel.h
	SurrealEngine/VR/VRWheelRenderer.cpp
	SurrealEngine/VR/VRWheelRenderer.h
	SurrealEngine/VR/VRSettings.cpp
	SurrealEngine/VR/VRSettings.h
	SurrealEngine/VR/VRSubsystem.cpp
	SurrealEngine/VR/VRSubsystem.h
	SurrealEngine/UI/Launcher/VRSettingsPage.cpp
	SurrealEngine/UI/Launcher/VRSettingsPage.h
)

set(SURREAL_OPENXR_SOURCES
	SurrealEngine/VR/OpenXRSubsystem.cpp
	SurrealEngine/VR/OpenXRSubsystem.h
)

if(ENABLE_OPENXR)
	include(FetchContent)

	# Only the loader library: none of the SDK's tests, samples or API layers.
	set(BUILD_LOADER ON CACHE BOOL "" FORCE)
	# Static, so packaged binaries need no loader library next to them
	set(DYNAMIC_LOADER OFF CACHE BOOL "" FORCE)
	set(BUILD_ALL_EXTENSIONS OFF CACHE BOOL "" FORCE)
	set(BUILD_API_LAYERS OFF CACHE BOOL "" FORCE)
	set(BUILD_TESTS OFF CACHE BOOL "" FORCE)
	set(BUILD_CONFORMANCE_TESTS OFF CACHE BOOL "" FORCE)
	set(BUILD_SDK_TESTS OFF CACHE BOOL "" FORCE)

	FetchContent_Declare(
		OpenXR
		GIT_REPOSITORY https://github.com/KhronosGroup/OpenXR-SDK.git
		GIT_TAG release-1.1.61
		GIT_SHALLOW TRUE
	)
	FetchContent_MakeAvailable(OpenXR)

	list(APPEND SURREAL_VR_SOURCES ${SURREAL_OPENXR_SOURCES})
endif()

source_group("SurrealEngine\\VR" REGULAR_EXPRESSION "${CMAKE_CURRENT_SOURCE_DIR}/SurrealEngine/VR/.+")

function(surreal_vr_configure target)
	if(ENABLE_OPENXR)
		target_link_libraries(${target} PUBLIC openxr_loader)
		target_compile_definitions(${target} PUBLIC USE_OPENXR)
	endif()
endfunction()
