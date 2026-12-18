#pragma once

#include <functional>
#include <string>
#include <vector>

namespace editor
{
    struct ProjectPanelCallbacks
    {
        std::function<std::vector<std::string>()> scanAssets;
        std::function<void(const std::string&)> onAssetSelected;
        std::function<void()> onOpenProject;
    };

    class ProjectPanel
    {
    public:
        void Draw(const ProjectPanelCallbacks& callbacks);

    private:
        std::vector<std::string> cachedAssetPaths_;
        int selectedAssetIndex_ = -1;
    };
}