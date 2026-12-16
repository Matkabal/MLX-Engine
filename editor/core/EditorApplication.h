#pragma once

#include <deque>
#include <string>
#include <vector>

#include <windows.h>
#include <commctrl.h>

#include "editor/EditorUI.h"
#include "editor/selection/SelectionService.h"
#include "editor/viewport/ViewportController.h"
#include "engine/core/Application.h"
#include "engine/core/EngineContext.h"
#include "engine/core/ProjectManager.h"
#include "engine/scene/SceneManager.h"
#include "scene/SceneRenderer.h"

namespace editor
{
    class EditorApplication final : public core::Application
    {
    public:
        ~EditorApplication() override = default;

    protected:
        bool OnInitialize() override;
        void OnFrame(float dtSeconds) override;
        void OnShutdown() override;
        void OnWindowResized(uint32_t width, uint32_t height) override;
        void OnMouseMoved(int32_t x, int32_t y) override;
        void OnMouseButtonChanged(bool leftDown) override;
        void OnMouseWheelDelta(float delta) override;
        void OnReturnToProjectBrowser() override;
        void OnWindowCommand(int id, int code) override;
        void OnWindowNotify(const NMHDR* hdr) override;

    private:
        bool SelectProjectAndLoadScene();
        void InstallImGuiInputHook();
        void CreateBackButton();
        void CreateEditorPanels();
        void RepositionBackButton();
        void RepositionEditorPanels();
        void ApplyViewportLayout();
        void LoadCatalogTree();
        void RefreshSceneTree();
        void DeleteSelectedEntity();
        void SaveSceneIfChanged();
        HTREEITEM InsertTreeItem(HWND tree, HTREEITEM parent, const std::wstring& text, LPARAM payload, std::deque<std::wstring>& textPool);

    private:
        core::EngineContext engineContext_{};
        core::ProjectManager projectManager_{};
        scene::SceneManager sceneManager_{};
        scene::SceneRenderer sceneRenderer_{};
        editor::SelectionService selection_{};
        editor::ViewportController viewport_{};
        editor::EditorUI editorUi_{};
        std::vector<std::string> assetFileNames_{};
        std::deque<std::wstring> catalogTextPool_{};
        std::deque<std::wstring> sceneTextPool_{};
        std::string placementAsset_{};
        std::string lastSavedSceneJson_{};
        float sceneSaveElapsed_ = 0.0f;
        HINSTANCE instance_ = nullptr;
        HWND backButton_ = nullptr;
        HWND catalogLabel_ = nullptr;
        HWND sceneLabel_ = nullptr;
        HWND catalogTree_ = nullptr;
        HWND sceneTree_ = nullptr;
        HWND btnDelete_ = nullptr;
    };
}
