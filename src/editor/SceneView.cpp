#include "editor/SceneView.h"

#if DX11_WITH_IMGUI
#include "imgui.h"
#include "backends/imgui_impl_dx11.h"
#endif

namespace editor
{
    SceneViewFrameData SceneView::Draw(ID3D11ShaderResourceView* sceneTextureSRV)
    {
        SceneViewFrameData out{};
#if DX11_WITH_IMGUI
        // Scene window displays the offscreen render target via ImGui::Image
        ImGuiWindowFlags windowFlags = ImGuiWindowFlags_NoScrollbar
            | ImGuiWindowFlags_NoScrollWithMouse
            | ImGuiWindowFlags_NoCollapse;
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0f, 0.0f));
        ImGui::Begin("Scene", nullptr, windowFlags);

        const ImVec2 size = ImGui::GetContentRegionAvail();
        out.viewportWidth = (size.x > 1.0f) ? size.x : 1.0f;
        out.viewportHeight = (size.y > 1.0f) ? size.y : 1.0f;

        // Display the offscreen scene texture if available
        if (sceneTextureSRV)
        {
            ImGui::Image(sceneTextureSRV, size, ImVec2(0, 0), ImVec2(1, 1), ImVec4(1, 1, 1, 1), ImVec4(1, 1, 1, 1));
        }
        else
        {
            // Fallback: invisible button if texture not yet created
            ImGui::InvisibleButton("scene_viewport", size);
        }

        out.hovered = ImGui::IsItemHovered();
        out.focused = ImGui::IsItemFocused() || ImGui::IsWindowFocused(ImGuiFocusedFlags_RootAndChildWindows);

        if (out.hovered)
        {
            const ImVec2 mouseDelta = ImGui::GetIO().MouseDelta;
            out.cameraInput.altDown = ImGui::GetIO().KeyAlt;
            out.cameraInput.leftDown = ImGui::IsMouseDown(ImGuiMouseButton_Left);
            out.cameraInput.rightDown = ImGui::IsMouseDown(ImGuiMouseButton_Right);
            out.cameraInput.middleDown = ImGui::IsMouseDown(ImGuiMouseButton_Middle);
            out.cameraInput.mouseDelta = math::Vec2{mouseDelta.x, -mouseDelta.y};
            out.cameraInput.wheelDelta = ImGui::GetIO().MouseWheel;

            const ImVec2 min = ImGui::GetItemRectMin();
            const ImVec2 max = ImGui::GetItemRectMax();
            const ImVec2 mp = ImGui::GetIO().MousePos;
            const float width = (max.x - min.x > 1.0f) ? (max.x - min.x) : 1.0f;
            const float height = (max.y - min.y > 1.0f) ? (max.y - min.y) : 1.0f;
            out.ndcX = ((mp.x - min.x) / width) * 2.0f - 1.0f;
            out.ndcY = 1.0f - ((mp.y - min.y) / height) * 2.0f;
        }

        ImGui::PopStyleVar();
        ImGui::End();
#endif
        return out;
    }
}
