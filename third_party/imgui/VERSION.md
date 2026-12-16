# Dear ImGui version pin (ED-01)

- Source: https://github.com/ocornut/imgui (official repository)
- Branch: `docking`
- Commit: `5dbebdbcd6202dc985b9456678e84f762c850d9a` (short: `5dbebdb`)
- Version: 1.93.2 WIP (IMGUI_VERSION_NUM 19312)
- Retrieved: 2026-12-15 via clone at /tmp/opencode/imgui-src/imgui-docking
- License: MIT — LICENSE.txt copied verbatim from the pinned commit.

## Why replaced
The previous vendored copy was a stripped 1.92.8 WIP snapshot with NO docking support
(0 matches for `DockingEnable`). ED-01 requires functional docking
(`ImGuiConfigFlags_DockingEnable`), which the task explicitly permits via this upgrade.

## Files used by the build (CMake target `third_party_imgui`)
- imgui.cpp, imgui_draw.cpp, imgui_tables.cpp, imgui_widgets.cpp
- backends/imgui_impl_win32.cpp, backends/imgui_impl_dx11.cpp

Headers used: imgui.h, imgui_internal.h, imconfig.h, imstb_rectpack.h, imstb_textedit.h,
imstb_truetype.h. imgui_demo.cpp is NOT part of the build.

## Compatibility notes
- third_party/ImGuizmo remains vendored v1.92.5 WIP (guards: IMGUI_VERSION_NUM >= 18723).
  Compatibility with 1.93.2 is proven by the MinGW build of all targets (ED-01-T1).
- Do not upgrade either library without a new build-proven compatibility check.