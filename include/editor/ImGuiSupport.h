#pragma once

// Build-time feature toggle:
// If Dear ImGui headers are available in include path, editor panels are enabled.
#if __has_include("imgui.h")
#define DX11_WITH_IMGUI 1
#include "imgui.h"
#else
#define DX11_WITH_IMGUI 0
#endif

#if __has_include("ImGuizmo.h")
#define DX11_WITH_IMGUIZMO 1
#include "ImGuizmo.h"
#else
#define DX11_WITH_IMGUIZMO 0
#endif
