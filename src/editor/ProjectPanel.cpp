#include "editor/ProjectPanel.h"

#if DX11_WITH_IMGUI
#include "imgui.h"
#endif

namespace editor
{
    void ProjectPanel::Draw(const ProjectPanelCallbacks& callbacks)
    {
#if DX11_WITH_IMGUI
        if (!ImGui::Begin("Project"))
        {
            ImGui::End();
            return;
        }

        // Open Project button.
        if (ImGui::Button("Open Project..."))
        {
            if (callbacks.onOpenProject)
            {
                callbacks.onOpenProject();
            }
        }

        ImGui::Separator();

        // Refresh assets.
        if (ImGui::Button("Refresh"))
        {
            if (callbacks.scanAssets)
            {
                cachedAssetPaths_ = callbacks.scanAssets();
                selectedAssetIndex_ = -1;
            }
        }

        ImGui::Separator();

        // Asset list.
        if (ImGui::BeginListBox("Assets", ImVec2(-FLT_MIN, 0.0f)))
        {
            for (size_t i = 0; i < cachedAssetPaths_.size(); ++i)
            {
                const bool isSelected = (static_cast<int>(i) == selectedAssetIndex_);
                if (ImGui::Selectable(cachedAssetPaths_[i].c_str(), isSelected))
                {
                    selectedAssetIndex_ = static_cast<int>(i);
                    if (callbacks.onAssetSelected)
                    {
                        callbacks.onAssetSelected(cachedAssetPaths_[i]);
                    }
                }
            }
            ImGui::EndListBox();
        }

        ImGui::End();
#else
        // Suppress C4100 (unreferenced formal parameter) when DX11_WITH_IMGUI is not defined.
        (void)callbacks;
#endif
    }
}